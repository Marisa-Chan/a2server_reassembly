(() => {
  const MAX_LOG_LINES = 2000;
  const MAX_MERGED_LOG_LINES = 10000;
  let lastState = null;
  let activeTab = null; // 'hat' or numeric tenant index
  let activeLogCat = 'chat'; // 'chat' (default), 'servers' (hat only), or 'all'
  let selectedItemKey = {}; // tabKey -> player_id or hat server_id
  let logStore = {}; // tabKey -> { after: 0, serversAfter: 0, chatAfter: 0, all: [], servers: [], chat: [] }
  let cmdHistory = [];
  let cmdHistIdx = -1;
  let stateInFlight = false;
  let logInFlight = false;

  const $ = id => document.getElementById(id);

  function getMaxLines(tab, cat) {
    return (tab === 'hat' && (cat === 'chat' || cat === 'servers')) ? MAX_MERGED_LOG_LINES : MAX_LOG_LINES;
  }

  function getTabStore(key) {
    if (!logStore[key]) {
      logStore[key] = { after: 0, serversAfter: 0, chatAfter: 0, all: [], servers: [], chat: [] };
    }
    return logStore[key];
  }

  function isNearBottom(el) {
    return (el.scrollHeight - el.scrollTop - el.clientHeight) < 36;
  }

  function appendLogDom(text, isChat, maxLines) {
    const box = $('logBox');
    const stick = isNearBottom(box);
    const div = document.createElement('div');
    div.className = isChat ? 'log-line chat' : 'log-line';
    div.textContent = text;
    box.appendChild(div);
    while (box.childNodes.length > maxLines) {
      box.removeChild(box.firstChild);
    }
    if (stick) {
      box.scrollTop = box.scrollHeight;
    }
  }

  function renderLogBox() {
    const box = $('logBox');
    box.textContent = '';
    if (activeTab === null) {
      return;
    }
    const store = getTabStore(String(activeTab));
    const lines = activeLogCat === 'chat'
      ? store.chat
      : (activeLogCat === 'servers' ? store.servers : store.all);
    const frag = document.createDocumentFragment();
    for (const line of lines) {
      const div = document.createElement('div');
      div.className = activeLogCat === 'chat' ? 'log-line chat' : 'log-line';
      div.textContent = line;
      frag.appendChild(div);
    }
    box.appendChild(frag);
    box.scrollTop = box.scrollHeight;
  }

  async function postAction(payload) {
    try {
      const res = await fetch('/api/action', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload)
      });
      if (res.ok) {
        pollState();
        pollLogs();
      }
    } catch (_) {
    }
  }

  function syncLogTabs() {
    const isHat = activeTab === 'hat';
    $('tabAll').textContent = isHat ? 'Hat log' : 'All messages';
    $('tabServers').classList.toggle('hidden', !isHat);
    if (!isHat && activeLogCat === 'servers') {
      activeLogCat = 'all';
    }
    $('tabAll').classList.toggle('active', activeLogCat === 'all');
    $('tabServers').classList.toggle('active', activeLogCat === 'servers');
    $('tabChat').classList.toggle('active', activeLogCat === 'chat');
  }

  function selectTab(tab) {
    if (activeTab === tab) {
      return;
    }
    activeTab = tab;
    syncLogTabs();
    renderState();
    renderLogBox();
    pollLogs();
  }

  function getActiveTenant() {
    if (!lastState || activeTab === 'hat' || activeTab === null) {
      return null;
    }
    return lastState.tenants.find(t => t.index === activeTab) || null;
  }

  function renderTabs() {
    const el = $('tenantTabs');
    if (!lastState) {
      return;
    }
    const showTabs = lastState.has_hat || lastState.tenants.length > 1;
    el.classList.toggle('hidden', !showTabs);
    if (!showTabs) {
      return;
    }

    const tabs = [];
    if (lastState.has_hat) {
      tabs.push({ key: 'hat', label: 'HAT', hasPlayers: false });
    }
    for (const t of lastState.tenants) {
      const lbl = t.server_id
        ? `s${t.server_id} [${t.players.length}]`
        : `s#${t.index + 1} [${t.players.length}]`;
      tabs.push({ key: t.index, label: lbl, hasPlayers: t.players.length > 0 });
    }

    el.textContent = '';
    for (const tb of tabs) {
      const btn = document.createElement('div');
      btn.className = 'tab' + (tb.hasPlayers ? ' has-players' : '') + (activeTab === tb.key ? ' active' : '');
      btn.textContent = tb.label;
      btn.onclick = () => selectTab(tb.key);
      el.appendChild(btn);
    }
  }

  function renderState() {
    if (!lastState) {
      return;
    }

    $('buildVer').textContent = lastState.build_version || '';
    const ctxt = $('connText');
    if (lastState.stopping) {
      ctxt.textContent = '[Shutting down...]';
    } else {
      ctxt.textContent = '[Connected]';
    }
    $('btnStopAll').disabled = !!lastState.stopping;

    if (activeTab === null) {
      activeTab = lastState.has_hat ? 'hat' : (lastState.tenants.length > 0 ? lastState.tenants[0].index : null);
    }

    syncLogTabs();
    renderTabs();

    const isHat = activeTab === 'hat';

    if (isHat && lastState.hat) {
      const h = lastState.hat;
      const online = h.servers.filter(s => s.active).length;
      const title = `Allods2 Hat - ${h.listen_address}:${h.client_port} (srv :${h.server_port}) [${h.db_type}]`;
      $('winTitle').textContent = title;
      document.title = title;
      $('statusBar').textContent =
        `HAT ${h.listen_address}:${h.client_port} (servers :${h.server_port}) | DB: ${h.db_type} | Servers: ${online}/${h.servers.length} online | Players: ${h.total_players}`;
      $('listTitle').textContent = `Servers (${h.servers.length})`;
      $('detailsTitle').textContent = 'Server Details';

      const listEl = $('itemList');
      listEl.textContent = '';
      if (h.servers.length === 0) {
        const em = document.createElement('div');
        em.className = 'empty';
        em.textContent = 'No servers configured';
        listEl.appendChild(em);
        $('detailsBox').textContent = '';
      } else {
        let selId = selectedItemKey['hat'];
        if (!h.servers.some(s => s.server_id === selId)) {
          selId = h.servers[0].server_id;
          selectedItemKey['hat'] = selId;
        }
        let selSrv = h.servers[0];
        for (const srv of h.servers) {
          const st = srv.active ? 'ON' : (srv.connected ? 'INIT' : 'OFF');
          const row = document.createElement('div');
          row.className = 'list-item' + (srv.server_id === selId ? ' selected' : '');
          row.textContent = `[${st}] s${srv.server_id} (${srv.player_count}) ${srv.name}`;
          row.onclick = () => {
            selectedItemKey['hat'] = srv.server_id;
            renderState();
          };
          listEl.appendChild(row);
          if (srv.server_id === selId) {
            selSrv = srv;
          }
        }
        let det = `Server ID: ${selSrv.server_id}\nName: ${selSrv.name}\nAddress: ${selSrv.address}\nStatus: ${selSrv.active ? 'Online' : (selSrv.connected ? 'Connected' : 'Offline')}`;
        if (selSrv.active) {
          det += `\nMap: ${selSrv.map_name}\nPlayers (${selSrv.player_count}):`;
          for (const p of selSrv.player_names) {
            det += `\n  ${p}`;
          }
        }
        $('detailsBox').textContent = det;
      }

      const hasTenants = lastState.tenants.length > 0;
      $('btnKick').disabled = true;
      $('btnSpeedDown').disabled = true;
      $('btnSpeedUp').disabled = true;
      $('speedVal').textContent = '-';
      $('btnDisconnectHat').disabled = true;
      $('btnRestartWarning').disabled = !hasTenants || lastState.stopping;
      $('shutdownGroup').style.display = 'none';
      $('btnNextMap').textContent = 'Next map (all)';
      $('btnNextMap').disabled = !hasTenants || lastState.stopping;
      $('cmdInput').disabled = !hasTenants || lastState.stopping;
      $('btnSend').disabled = !hasTenants || lastState.stopping;
      $('cmdInput').placeholder = 'Broadcast announcement or #command to all servers...';
      return;
    }

    const t = getActiveTenant();
    if (!t) {
      $('statusBar').textContent = 'No server instance active';
      return;
    }

    const title = t.title || `Server ID ${t.server_id} (map not loaded)`;
    $('winTitle').textContent = title;
    document.title = title;
    $('statusBar').textContent = t.status.has_world ? t.status.formatted_text : 'Map not loaded';
    $('listTitle').textContent = `Players (${t.players.length})`;
    $('detailsTitle').textContent = 'Player Details';

    const tKey = String(t.index);
    const listEl = $('itemList');
    listEl.textContent = '';
    let selPlayer = null;
    if (t.players.length === 0) {
      const em = document.createElement('div');
      em.className = 'empty';
      em.textContent = 'No players online';
      listEl.appendChild(em);
      $('detailsBox').textContent = '';
    } else {
      let selPid = selectedItemKey[tKey];
      if (!t.players.some(p => p.player_id === selPid)) {
        selPid = t.players[0].player_id;
        selectedItemKey[tKey] = selPid;
      }
      for (const p of t.players) {
        const row = document.createElement('div');
        row.className = 'list-item' + (p.player_id === selPid ? ' selected' : '');
        row.textContent = p.display_name || p.name;
        row.onclick = () => {
          selectedItemKey[tKey] = p.player_id;
          renderState();
        };
        listEl.appendChild(row);
        if (p.player_id === selPid) {
          selPlayer = p;
        }
      }
      $('detailsBox').textContent = (selPlayer && selPlayer.details && selPlayer.details.valid)
        ? selPlayer.details.formatted_text
        : '';
    }

    const c = t.controls;
    $('btnKick').disabled = !c.server_active || !selPlayer;
    $('btnSpeedDown').disabled = !c.can_change_speed;
    $('btnSpeedUp').disabled = !c.can_change_speed;
    $('speedVal').textContent = t.status.has_world ? `${t.status.game_speed} (${t.status.speed_name})` : `${c.game_speed}`;
    $('btnDisconnectHat').disabled = !c.can_disconnect_hat;
    $('btnRestartWarning').disabled = !c.server_active || lastState.stopping;

    $('shutdownGroup').style.display = lastState.has_hat ? 'none' : '';
    if (!lastState.has_hat) {
      $('btnShutdownNow').disabled = !c.can_shutdown_now;
      const minsInput = $('shutdownMins');
      minsInput.disabled = !c.can_edit_shutdown_delay;
      if (document.activeElement !== minsInput && !minsInput.dataset.touched) {
        minsInput.value = String(t.default_shutdown_delay || 5);
      }
      const mins = parseInt(minsInput.value, 10);
      $('btnShutdownIn').disabled = !c.can_edit_shutdown_delay || !(mins >= 1 && mins <= 99);
      $('btnShutdownCancel').disabled = !c.can_cancel_shutdown;
      $('shutdownCountdown').textContent = c.shutdown_scheduled ? (c.shutdown_countdown_text || 'Scheduled') : '';
    }

    $('btnNextMap').textContent = 'Next map';
    $('btnNextMap').disabled = !c.server_active || lastState.stopping;
    $('cmdInput').disabled = lastState.stopping;
    $('btnSend').disabled = lastState.stopping;
    $('cmdInput').placeholder = 'Send announcement or #command...';
  }

  async function pollState() {
    if (stateInFlight) {
      return;
    }
    stateInFlight = true;
    try {
      const res = await fetch('/api/state', { cache: 'no-store' });
      if (!res.ok) {
        throw new Error('HTTP ' + res.status);
      }
      lastState = await res.json();
      renderState();
    } catch (_) {
      $('connText').textContent = '[Disconnected]';
    } finally {
      stateInFlight = false;
    }
  }

  async function pollLogs() {
    if (logInFlight || activeTab === null) {
      return;
    }
    logInFlight = true;
    const tab = activeTab;
    const key = String(tab);
    const store = getTabStore(key);
    try {
      const url = `/api/logs?tab=${encodeURIComponent(key)}&after=${store.after}&servers_after=${store.serversAfter}&chat_after=${store.chatAfter}`;
      const res = await fetch(url, { cache: 'no-store' });
      if (!res.ok) {
        return;
      }
      const data = await res.json();
      if (typeof data.next_after === 'number' && data.next_after > store.after) {
        store.after = data.next_after;
      }
      if (typeof data.next_servers_after === 'number' && data.next_servers_after > store.serversAfter) {
        store.serversAfter = data.next_servers_after;
      }
      if (typeof data.next_chat_after === 'number' && data.next_chat_after > store.chatAfter) {
        store.chatAfter = data.next_chat_after;
      }
      if (Array.isArray(data.logs)) {
        const maxAll = getMaxLines(tab, 'all');
        for (const e of data.logs) {
          store.all.push(e.text);
          if (store.all.length > maxAll) {
            store.all.shift();
          }
          if (activeTab === tab && activeLogCat === 'all') {
            appendLogDom(e.text, false, maxAll);
          }
        }
      }
      if (Array.isArray(data.servers)) {
        const maxServers = getMaxLines(tab, 'servers');
        for (const e of data.servers) {
          const line = (e.server_id !== undefined) ? `<s${e.server_id}> ${e.text}` : e.text;
          store.servers.push(line);
          if (store.servers.length > maxServers) {
            store.servers.shift();
          }
          if (activeTab === tab && activeLogCat === 'servers') {
            appendLogDom(line, false, maxServers);
          }
        }
      }
      if (Array.isArray(data.chat)) {
        const maxChat = getMaxLines(tab, 'chat');
        for (const e of data.chat) {
          const line = (tab === 'hat' && e.server_id !== undefined) ? `<s${e.server_id}> ${e.text}` : e.text;
          store.chat.push(line);
          if (store.chat.length > maxChat) {
            store.chat.shift();
          }
          if (activeTab === tab && activeLogCat === 'chat') {
            appendLogDom(line, true, maxChat);
          }
        }
      }
    } catch (_) {
    } finally {
      logInFlight = false;
    }
  }

  function setLogCat(cat) {
    if (activeTab !== 'hat' && cat === 'servers') {
      cat = 'all';
    }
    activeLogCat = cat;
    syncLogTabs();
    renderLogBox();
  }

  $('tabAll').onclick = () => setLogCat('all');
  $('tabServers').onclick = () => setLogCat('servers');
  $('tabChat').onclick = () => setLogCat('chat');
  $('btnClearLog').onclick = () => {
    if (activeTab === null) {
      return;
    }
    const store = getTabStore(String(activeTab));
    if (activeLogCat === 'chat') {
      store.chat = [];
    } else if (activeLogCat === 'servers') {
      store.servers = [];
    } else {
      store.all = [];
    }
    renderLogBox();
  };
  $('btnNextMap').onclick = () => postAction({ tab: activeTab, action: 'next_map' });
  $('btnSpeedDown').onclick = () => postAction({ tab: activeTab, action: 'speed_down' });
  $('btnSpeedUp').onclick = () => postAction({ tab: activeTab, action: 'speed_up' });
  $('btnDisconnectHat').onclick = () => postAction({ tab: activeTab, action: 'disconnect_hat' });
  $('btnRestartWarning').onclick = () => postAction({ tab: activeTab, action: 'restart_warning' });
  $('btnKick').onclick = () => {
    const pid = selectedItemKey[String(activeTab)];
    if (pid !== undefined) {
      postAction({ tab: activeTab, action: 'kick', player_id: pid });
    }
  };
  $('shutdownMins').oninput = () => {
    $('shutdownMins').dataset.touched = '1';
    renderState();
  };
  $('btnShutdownNow').onclick = () => {
    if (confirm('Shut down this server immediately?')) {
      postAction({ tab: activeTab, action: 'shutdown_now' });
    }
  };
  $('btnShutdownIn').onclick = () => {
    const mins = parseInt($('shutdownMins').value, 10);
    if (mins >= 1 && mins <= 99) {
      postAction({ tab: activeTab, action: 'shutdown_in', minutes: mins });
    }
  };
  $('btnShutdownCancel').onclick = () => postAction({ tab: activeTab, action: 'shutdown_cancel' });
  $('btnStopAll').onclick = () => {
    if (confirm('Gracefully save all players and stop the server process?')) {
      postAction({ action: 'stop_process' });
    }
  };

  $('cmdForm').onsubmit = e => {
    e.preventDefault();
    const input = $('cmdInput');
    const text = input.value;
    if (!text.trim() || activeTab === null) {
      return;
    }
    if (cmdHistory.length === 0 || cmdHistory[cmdHistory.length - 1] !== text) {
      cmdHistory.push(text);
      if (cmdHistory.length > 100) {
        cmdHistory.shift();
      }
    }
    cmdHistIdx = cmdHistory.length;
    postAction({ tab: activeTab, action: 'command', text });
    input.value = '';
  };

  $('cmdInput').addEventListener('keydown', e => {
    if (e.key === 'ArrowUp' && cmdHistory.length > 0) {
      e.preventDefault();
      cmdHistIdx = Math.max(0, cmdHistIdx - 1);
      $('cmdInput').value = cmdHistory[cmdHistIdx];
    } else if (e.key === 'ArrowDown' && cmdHistory.length > 0) {
      e.preventDefault();
      cmdHistIdx = Math.min(cmdHistory.length, cmdHistIdx + 1);
      $('cmdInput').value = cmdHistIdx < cmdHistory.length ? cmdHistory[cmdHistIdx] : '';
    }
  });

  function applyTheme(dark) {
    document.body.classList.toggle('dark', dark);
    $('btnTheme').textContent = dark ? 'Light' : 'Dark';
  }

  let isDark = false;
  try {
    isDark = localStorage.getItem('a2_theme') === 'dark';
  } catch (_) {
  }
  applyTheme(isDark);
  $('btnTheme').onclick = () => {
    isDark = !isDark;
    applyTheme(isDark);
    try {
      localStorage.setItem('a2_theme', isDark ? 'dark' : 'light');
    } catch (_) {
    }
  };

  pollState().then(() => pollLogs());
  setInterval(pollState, 500);
  setInterval(pollLogs, 350);
})();
