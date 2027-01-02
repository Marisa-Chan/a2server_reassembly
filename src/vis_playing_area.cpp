#include "core/win_ui_compat.h"
#include "director.h"
#include <ctime>
#include "patch/netlog.h"
#include "patch/client_config.h"
#include "patch/hotkeys.h"
#include "patch/key_bindings.h"
#include <cmath>
#include <filesystem>
#include <typeinfo>
#include "core/fs_util.h"
#include "core/math.h"
#include "core/time_util.h"

#include "core/text_file.h"
#include "server.h"
#include "main_window.h"
#include "gfx.h"
#include "gfx_terrain_gl3.h"
#include "gfx_render_pipeline.h"
#include "gfx_sprite_gl3.h"
#include "mouse.h"
#include "file.h"
#include "game_app.h"
#include "quest_map.h"
#include "quest.h"
#include "ingame.h"
#include "util.h"
#include "resource.h"
#include "spell.h"
#include "players_list.h"
#include "player.h"
#include "unit.h"
#include "unit_list.h"
#include "buildings_list.h"
#include "packet.h"
#include "item.h"
#include "player_file.h"
#include "world.h"
#include "gameplay.h"
#include "vis_playing_area.h"
#include "visibility.h"
#include "take_damage.h"
#include "vis_inventory.h"
#include "vis_shop.h"
#include "vis_tavern.h"
#include "vis_hat.h"
#include "vis_char.h"
#include "vis_menu.h"
#include "vis_net.h"

int g_ActionDirDx[16] = { 0, 0, 1, 0,   1, 0, 1, 0,   0, 0, -1, 0,   -1, 0, -1, 0 };
int g_ActionDirDy[16] = { -1, 0, -1, 0,   0, 0, 1, 0,   1, 0, 1, 0,   0, 0, -1, 0 };

// 62f908 - is the spell offensive, based on the spellbook position.
int32_t g_SpellOffensive[24] = {1, 1, 1, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1};

CUnit g_CUnitStatic; //642a48

// 4216b0 (client: 423270)
void __cdecl ReadKillStats(uint8_t* data, int32_t datasz, uint8_t** out, int32_t* outsz) {
    if (data == nullptr || datasz < 4) {
        *out = nullptr;
        *outsz = 0;
        return;
    }
    int32_t sz = *(int32_t*)data;
    data += 4;
    if (sz <= 0 || sz > 0x10000) {
        *out = nullptr;
        *outsz = 0;
        return;
    }

    *outsz = sz;

    uint8_t* buf = new uint8_t[sz]();

    *out = buf;

    uint8_t* dst = buf;
    uint8_t* dst_end = buf + sz;

    int32_t readcount = 4;
    while (readcount < datasz && dst < dst_end) {
        if ((*data & 0x80) == 0) {
            int32_t num = *data;
            data++;
            readcount++;
            if (num > datasz - readcount) {
                num = datasz - readcount;
            }
            int32_t copy_num = (num > (int32_t)(dst_end - dst)) ? (int32_t)(dst_end - dst) : num;
            if (copy_num > 0) {
                memcpy(dst, data, copy_num);
                dst += copy_num;
            }
            data += num;
            readcount += num;
        } else {
            if (readcount + 2 > datasz) {
                break;
            }
            int32_t num = data[0] & 0x7f;
            int32_t val = data[1];
            int32_t fill_num = (num > (int32_t)(dst_end - dst)) ? (int32_t)(dst_end - dst) : num;
            if (fill_num > 0) {
                memset(dst, val, fill_num);
                dst += fill_num;
            }
            data += 2;
            readcount += 2;
        }
    }
}

// client: 41748d-4175da (packet 0x5c) / 417902-417a1b (packet 0xc3) — close shop/tavern/
// popup/dialog-1200 overlays before showing a hat DM window
// split from server: none (client: 40dac9) - client-only helper wrapping Allods2.exe + 417902: closes shop/tavern/popup/1200 overlays
void VisPlayingArea::CloseHatOverlays() {
    MainWindow* wnd = GetMainWindow();
    if ((wnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
        CVisualObject* shop = wnd->vis_root->FindChild(1000);
        if (shop != nullptr) {
            ((VisShop*)shop)->CloseShopDialog();
            wnd->vis_root->RemoveChild(shop);
        }
    }
    if ((wnd->dialogsMask & DIALOG_MASK_TAVERN) != 0) {
        CVisualObject* tav = wnd->vis_root->FindChild(1100);
        if (tav != nullptr) {
            ((VisTav*)tav)->CloseDialog();
            wnd->vis_root->RemoveChild(tav);
        }
    }
    if ((wnd->dialogsMask & DIALOG_MASK_POPUP) != 0) {
        CVisualObject* child = wnd->vis_root->FindChild(1);
        if (child != nullptr) {
            if (wnd->vis_root->cursor_over_obj_last == child) {
                wnd->vis_root->cursor_over_obj_last = nullptr;
            }
            if (child == wnd->vis_msgbox) {
                wnd->vis_msgbox = nullptr;
            } else if (child == wnd->vis_savegame) {
                wnd->vis_savegame = nullptr;
            } else if (child == wnd->vis_loadgame) {
                wnd->vis_loadgame = nullptr;
            } else if (child == wnd->vis_2action) {
                wnd->vis_2action = nullptr;
            } else if (child == wnd->gap_0x12c) {
                wnd->gap_0x12c = nullptr;
            } else if (child == wnd->vis_missionfailed) {
                wnd->vis_missionfailed = nullptr;
            } else if (child == wnd->net_dialog) {
                wnd->net_dialog = nullptr;
            } else if (child == wnd->vis_connectiondlg) {
                wnd->vis_connectiondlg = nullptr;
            } else if (child == wnd->vis_netmapsel) {
                wnd->vis_netmapsel = nullptr;
            } else if (child == wnd->vis_hatbrowser) {
                wnd->vis_hatbrowser = nullptr;
            } else if (child == wnd->vis_serverscreen) {
                wnd->vis_serverscreen = nullptr;
            }
            auto popup_it = std::find(wnd->owned_popups.begin(), wnd->owned_popups.end(), child);
            if (popup_it != wnd->owned_popups.end()) {
                wnd->owned_popups.erase(popup_it);
            }
            wnd->dialogsMask &= ~DIALOG_MASK_POPUP;

            // Drop any already-queued MAIN_MSG_CHILD_CLOSED for `child` so OnChildScreenClosed
            // cannot double-delete it or clear DIALOG_MASK_POPUP for the next overlay.
            DropQueuedMainWindowMessage(MAIN_MSG_CHILD_CLOSED, reinterpret_cast<uintptr_t>(child));
            wnd->vis_root->RemoveChild(child);
            delete child;
        }
    }
    CVisualObject* child1200 = this->FindChild(MAP_CHILD_CHAT_LINE);
    if (child1200 != nullptr) {
        ((VisScreen*)child1200)->DoClose(VIS_MSG_HIDE_SCREEN);
        this->RemoveChild(child1200);
    }
}

// Tangar get_map_name (map_location.cpp): downloaded maps live in maps\
// instead of the game root. Idempotent when the name already carries the
// prefix — servers that keep maps in maps\ announce them as "maps\..." in
// MAP_INFO, and the checksum path uses that name unchanged.
static std::string TangarMapsPath(const std::string& name) {
    if (_strnicmp(name.c_str(), "maps\\", 5) == 0 || _strnicmp(name.c_str(), "maps/", 5) == 0) {
        return name;
    }
    return std::string("maps\\") + name;
}

// Local maps\ path where FILE_CHUNK stores a downloaded copy of a server-announced
// map path ("Scenario\<id>.alm" -> "maps\campaign_a2_<id>.alm"; any other path -> "maps\<basename>").
static std::string DownloadedMapLocalPath(const std::string& map_name) {
    if (_strnicmp(map_name.c_str(), "scenario\\", 9) == 0 || _strnicmp(map_name.c_str(), "scenario/", 9) == 0) {
        std::string tail = FsFilename(map_name.substr(9));
        if (tail.empty()) {
            return "";
        }
        return std::string("maps\\campaign_a2_") + tail;
    }
    std::string tail = FsFilename(map_name);
    if (tail.empty()) {
        return "";
    }
    return std::string("maps\\") + tail;
}

// 40da14 (client: 40dac9)
int32_t VisPlayingArea::ProcessPackets(uint8_t breakid) {
    char buf[256];
    MainWindow* wnd = GetMainWindow();

    auto erase_object = [&](uint16_t id, CGameObject* obj) {
        this->objects.erase(id);
        TakeDamage::RemoveDamagesFor(&this->damage_labels, static_cast<CUnit*>(obj));
        if (this->hovered_unit == obj) {
            this->hovered_unit = nullptr;
            this->hovered_unit_id = 0;
        }
        if (this->my_unit == obj) {
            this->my_unit = nullptr;
        }
        bool was_selected = (obj->IsSelected() != 0 || this->primary_selected_object == obj);
        if (was_selected) {
            obj->SetSelected(0);
            this->order_mode = ORDER_MODE_NONE;
            if (wnd->vis_spellbook != nullptr) {
                wnd->vis_spellbook->ClearSpellSelection();
            }
            if (wnd->vis_ordertoolbar != nullptr) {
                wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
            }
        }
        delete obj;
        if (was_selected) {
            this->UpdateSelectionState();
        }
    };

    bool loop = true;
    while (loop) {
        Packet* pkt = g_Director->net_local.ReceiveAnyPacket();

        PacketEnterGame* packet_enter_game = reinterpret_cast<PacketEnterGame*>(pkt);
        PacketJoin* packet_join = reinterpret_cast<PacketJoin*>(pkt);
        PacketItemTransfer* packet_transfer = reinterpret_cast<PacketItemTransfer*>(pkt);
        Packet2Dwords* packet_2dwords = reinterpret_cast<Packet2Dwords*>(pkt);
        PacketDword* packet_dword = reinterpret_cast<PacketDword*>(pkt);
        PacketData* packet_data = reinterpret_cast<PacketData*>(pkt);
        PacketWord* packet_word = reinterpret_cast<PacketWord*>(pkt);
        PacketUnitAction* packet_action = reinterpret_cast<PacketUnitAction*>(pkt);
        PacketUnitUpdate* packet_unit = reinterpret_cast<PacketUnitUpdate*>(pkt);
        PacketRangedAttack* packet_ranged_attack = reinterpret_cast<PacketRangedAttack*>(pkt);
        PacketUnitHp* packet_unit_hp = reinterpret_cast<PacketUnitHp*>(pkt);
        PacketUnitStateVec* packet_state = reinterpret_cast<PacketUnitStateVec*>(pkt);
        PacketSack* packet_sack = reinterpret_cast<PacketSack*>(pkt);
        PacketBuildingHp* packet_building_hp = reinterpret_cast<PacketBuildingHp*>(pkt);
        PacketMoveBroadcast* packet_move = reinterpret_cast<PacketMoveBroadcast*>(pkt);
        PacketAoeZone* packet_aoe = reinterpret_cast<PacketAoeZone*>(pkt);
        PacketEffect* packet_effect = reinterpret_cast<PacketEffect*>(pkt);
        PacketTerrain* packet_terrain = reinterpret_cast<PacketTerrain*>(pkt);
        PacketUnitEquipment* packet_equip = reinterpret_cast<PacketUnitEquipment*>(pkt);
        PacketFileChunk* packet_file = reinterpret_cast<PacketFileChunk*>(pkt);

        if (!pkt) {
            if (breakid != 0 || (wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                continue;
            }
            return 0;
        }

        //printf("Client receive packet 0x%x\n", pkt->id);

        switch (pkt->id) {
        case MISSION_ENTERED:
            break;

        case START_GAME:
            g_ConnectedServerID = packet_join->__as_dword;
            if (!this->scenario) {
                const char* load_name = (!this->verified_map_path.empty())
                    ? this->verified_map_path.c_str()
                    : packet_join->name;
                this->LoadScenario(load_name);
            }

            if (!this->scenario) {
                g_GameStatusCode = SESSION_ERROR_NO_MAP_FILE;
                return 0;
            }
            g_JoinState = 0;
            break;

        case JOIN_ERROR: {
            g_GameStatusCode = (SessionError)(packet_2dwords->param1 | SESSION_ERROR_FLAG);

            if ((wnd->dialogsMask & DIALOG_MASK_INGAME) == 0) {
                while( g_Director->net_local.ReceiveAnyPacket() != nullptr)
                {}
                g_Director->ll_driver.Close();
                return 0;
            }

            wnd->PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
            g_Director->ll_driver.Close();
            break;
        }

        case JOIN_DONE: {
            while (g_Director->net_local.ReceiveAnyPacket() != nullptr)
            {
            }
            return 1;
        } break;

        case GAME_SPEED:
            // client: 417b81 — server-driven game speed change
            if (wnd->SetSpeed(packet_dword->value) != 0) {
                this->msglog.AddWithCheck(txt_patch.GetLine(wnd->game_speed + 0x6c), clr_log_sblack, 5000);
            }
            g_Director->server_config.game_speed = wnd->game_speed;
            break;

        case HAT_SCORE_CLEAR:
            // client: 4177e6 — clear the hat DM name/score lists
            this->hat_name_list.clear();
            this->hat_score_list.clear();
            break;

        case HAT_SCORE_UPDATE: {
            // client: 4176c7 — update one hat DM name/score pair
            std::string name(packet_join->name);
            int i = 0;
            for (; i < IntSize(this->hat_name_list); i++) {
                if (this->hat_name_list[i] == name) {
                    this->hat_score_list[i] = packet_join->__as_dword;
                    break;
                }
            }
            if (i == IntSize(this->hat_name_list)) {
                this->hat_name_list.push_back(name);
                this->hat_score_list.push_back(packet_join->__as_dword);
            }
            // client: 41ffe6 — stable bubble sort descending by signed score
            for (int32_t j = 0; j < IntSize(this->hat_score_list); j++) {
                for (int32_t k = 0; k < IntSize(this->hat_score_list) - 1; k++) {
                    if (this->hat_score_list[k] < this->hat_score_list[k + 1]) {
                        int32_t tmp_score = this->hat_score_list[k];
                        this->hat_score_list[k] = this->hat_score_list[k + 1];
                        this->hat_score_list[k + 1] = tmp_score;
                        std::string tmp_name = this->hat_name_list[k];
                        this->hat_name_list[k] = this->hat_name_list[k + 1];
                        this->hat_name_list[k + 1] = tmp_name;
                    }
                }
            }
        } break;

        case HAT_SCORE_LIST:
            // client: 41745c — show the hat DM player list / close overlays
            this->hat_player_count = packet_2dwords->param1;
            if (packet_2dwords->param2 != 0) {
                this->CloseHatOverlays();
                // client: 417624-4176a9
                HatPlayerListWindow* dlg = new HatPlayerListWindow(1, 0x14, 0, 0x26c, 0x1f4, &this->hat_name_list, packet_2dwords->param2);
                wnd->PopUpScreen(dlg);
            }
            this->hat_item_slot12 = 1;
            break;

        case SERVER_TICK:
            wnd->serverLoopCounter = packet_dword->value;
            break;

        case MONEY_UPDATE: {
            if (this->my_main_unit == nullptr) {
                break;
            }
            if (wnd->dialogsMask == DIALOG_MASK_INGAME && this->my_main_unit->gold < packet_2dwords->param1 && packet_2dwords->param2 == 0) {
                sprintf(buf, "%s %d %s", TxtFile::AllLines[0x58], packet_2dwords->param1 - this->my_main_unit->gold, TxtFile::AllLines[0x59]);
                this->msglog.Add(buf, clr_log_tblack, 3000);
            }
            this->my_main_unit->gold = packet_2dwords->param1;

            CUnit* u = this->GetMyUnit();
            if (u) {
                wnd->m_GameSession.AutosaveCharacter();
                if (IntSize(u->tokenEntries)) {
                    TokenEntry* gitem = u->tokenEntries.back();
                    if (gitem->IsEmpty()) {
                        gitem->count = this->my_main_unit->gold;
                    }
                }
            }
        }
            break;

        case UNIT_SHOWN:
        case UNIT_HIDDEN: {
            CUnit* unit;
            if (MapLookup(this->objects, packet_word->value, *(CGameObject**)&unit)) {
                if (pkt->id == UNIT_HIDDEN) {
                    unit->unitFlags |= UNIT_FLAG_HIDDEN;
                } else {
                    unit->unitFlags &= ~UNIT_FLAG_HIDDEN;
                }
            }
        }
            break;
            

        case TOKEN_REMOVE: {
            CGameObject* obj = nullptr;
            if (MapLookup(this->objects, packet_word->value, obj)) {
                erase_object(packet_word->value, obj);
            }
        }
        break;

        case UNIT_MOVE: {
            CUnit* unit;
            if (!MapLookup(this->objects, packet_action->unit_id, *(CGameObject**)&unit)) {
                sprintf(buf, "Invalid unit #%d. Command Move.", packet_action->unit_id);
                if (g_EnableTrace) {
                    this->msglog.Add(buf, clrsh_TechBlack, 5000);
                }
            } else {
                if (unit->action_segments) {
                    switch (unit->action) {
                    case ACTION_MOVE:
                        sprintf(buf, "Overriding \'Move\' by \'Move\'. %d segments lost.", unit->action_segments);
                        break;

                    case ACTION_ATTACK:
                        sprintf(buf, "Overriding \'Attack\' by \'Move\'. %d segments lost.", unit->action_segments);
                        break;

                    case ACTION_TURN:
                        buf[0] = 0;
                        break;

                    case ACTION_SHOOT:
                        sprintf(buf, "Overriding \'Shoot\' by \'Move\'. %d segments lost.", unit->action_segments);
                        break;

                    case ACTION_CAST:
                        sprintf(buf, "Overriding \'Cast\' by \'Move\'. %d segments lost.", unit->action_segments);
                        break;

                    default:
                        sprintf(buf, "Overriding <Command %d> by \'Move\'. %d segments lost.", unit->action, unit->action_segments);
                        break;
                    }

                    if (g_EnableTrace) {
                        this->msglog.Add(buf, clrsh_TechBlack, 5000);
                    }
                }

                if (unit->hp > 0) {
                    if (unit->action_segments > 0 && unit->action == ACTION_MOVE) {
                        unit->x_pos += unit->action_x;
                        unit->y_pos += unit->action_y;
                        unit->render_x = unit->x_pos;
                        unit->render_y = unit->y_pos;
                    }
                    unit->action_segments = packet_action->segments;
                    unit->action = ACTION_MOVE;
                    unit->action_dir = packet_action->angle & 0x0F;
                    unit->action_x = g_ActionDirDx[unit->action_dir] << 8;
                    unit->action_y = g_ActionDirDy[unit->action_dir] << 8;
                }
            }
        }
            break;

        case UNIT_CHANGE_4:
        case UNIT_CHANGE_1:
        case UNIT_CHANGE_2:
        case UNIT_CHANGE_3: {

            if (packet_unit->unit_id == 0) {
                if (g_EnableTrace) {
                    sprintf(buf, "Invalid index id=%d", packet_unit->unit_id);
                    this->msglog.Add(buf, clrsh_TechBlack, 30000);
                }
            } else {
                uint8_t* pdata = packet_unit->data;
                if ((packet_unit->flags_mask & UNIT_UPD_HP) != 0) {
                    g_CUnitStatic.hp = *(uint16_t*)pdata;
                    pdata += 2;
                }
                if ((packet_unit->flags_mask & UNIT_UPD_MP) != 0) {
                    g_CUnitStatic.mp = *(uint16_t*)pdata;
                    pdata += 2;
                }
                if ((packet_unit->flags_mask & UNIT_UPD_SKILL_LEVELS) != 0) {
                    g_CUnitStatic.skill_levels[0] = pdata[0];
                    g_CUnitStatic.skill_levels[1] = pdata[1];
                    g_CUnitStatic.skill_levels[2] = pdata[2];
                    g_CUnitStatic.skill_levels[3] = pdata[3];
                    g_CUnitStatic.skill_levels[4] = pdata[4];
                    pdata += 5;
                }
                if ((packet_unit->flags_mask & UNIT_UPD_HP_MP_MAX) != 0) {
                    g_CUnitStatic.hp_max = *(int16_t*)pdata;
                    pdata += 2;
                    g_CUnitStatic.mp_max = *(int16_t*)pdata;
                    pdata += 2;
                }
                if ((packet_unit->flags_mask & UNIT_UPD_DIR_POS) != 0) {
                    g_CUnitStatic.last_action = *pdata;
                    pdata ++;
                    g_CUnitStatic.x_pos = *pdata;
                    pdata ++;
                    g_CUnitStatic.y_pos = *pdata;
                    pdata ++;
                }
                if ((packet_unit->flags_mask & UNIT_UPD_TYPE_FACE) != 0) {
                    g_CUnitStatic.typeId = *pdata;
                    pdata ++;
                    g_CUnitStatic.face = *pdata;
                    pdata ++;
                }

                uint8_t ownerid = 0;
                if ((packet_unit->flags_mask & UNIT_UPD_OWNER) != 0) {
                    ownerid = *pdata;
                    pdata ++;
                }

                if ((packet_unit->flags_mask & UNIT_UPD_SERVER_ID) != 0) {
                    g_CUnitStatic.serverId = *(uint16_t*)pdata;
                    pdata += 2;
                }

                if (ownerid >= IntSize(this->map_players)) {
                    if (g_EnableTrace != 0) {
                        sprintf(buf, "Invalid owner. Unit(ext) id=%d", packet_unit->unit_id);
                        this->msglog.Add(buf, clrsh_TechBlack, 30000);
                    }
                } else {
                    MapPlayerData* mpl = this->map_players[ownerid];
                    if (!mpl) {
                        if (g_EnableTrace != 0) {
                            sprintf(buf, "Invalid owner. Unit(ext) id=%d", packet_unit->unit_id);
                            this->msglog.Add(buf, clrsh_TechBlack, 30000);
                        }
                    } else {
                        bool groundunit = false;
                        Unit* uni = nullptr;

                        if (packet_unit->flags_mask & UNIT_UPD_TYPE_FACE) {
                            if (g_CUnitStatic.typeId >= unit_type::hero_sprite_base && g_CUnitStatic.typeId < unit_type::monster_first) {
                                groundunit = true;
                            }
                        } else if (packet_unit->flags_mask & UNIT_UPD_SERVER_ID) {
                            uni = new Unit();
                            uni->itemDataID = GetGameDataRes().FindMonsterByServerId(g_CUnitStatic.serverId);
                            uni->monster_info = &GetGameDataRes().monsters[uni->itemDataID];
                            uni->ApplyMonsterInfo(uni->monster_info->Values());
                            uni->server_id = g_CUnitStatic.serverId;

                            if (wnd->sessionMode == SESSION_LOCAL_BATTLE && g_Director->server && g_Director->server->difficulty != DIFFICULTY_NORMAL) {
                                if (g_Director->server->difficulty == DIFFICULTY_EASY) {
                                    uni->hp_max = uni->hp_max / 2.0;
                                } else {
                                    uni->hit_values.attack += 50;
                                    uni->protections.defense += 50;
                                    uni->hp_max = uni->hp_max * 1.5;
                                }
                                uni->hp = uni->hp_max;
                            }

                            int16_t tmp_hp = g_CUnitStatic.hp;
                            int16_t tmp_mp = g_CUnitStatic.mp;
                            int16_t tmp_hpmax = g_CUnitStatic.hp_max;
                            int16_t tmp_mpmax = g_CUnitStatic.mp_max;
                            g_CUnitStatic.CopyFromUnit(*uni);
                            if (packet_unit->flags_mask & UNIT_UPD_HP) {
                                g_CUnitStatic.hp = tmp_hp;
                            }
                            if (packet_unit->flags_mask & UNIT_UPD_MP) {
                                g_CUnitStatic.mp = tmp_mp;
                            }
                            if (packet_unit->flags_mask & UNIT_UPD_HP_MP_MAX) {
                                g_CUnitStatic.hp_max = tmp_hpmax;
                                g_CUnitStatic.mp_max = tmp_mpmax;
                            }
                        }

                        CGameObject* existing_obj = nullptr;
                        if (MapLookup(this->objects, packet_unit->unit_id, existing_obj) != 0 && dynamic_cast<CUnit*>(existing_obj) == nullptr) {
                            erase_object(packet_unit->unit_id, existing_obj);
                            existing_obj = nullptr;
                        }

                        CUnit* ct = static_cast<CUnit*>(existing_obj);
                        bool ct_exist = (ct != nullptr);

                        if (!ct_exist) {
                            if ((packet_unit->flags_mask & (UNIT_UPD_SERVER_ID | UNIT_UPD_TYPE_FACE)) == 0) {
                                delete uni;
                                break;
                            }

                            if (!groundunit && (g_CUnitStatic.typeId < 0 || g_CUnitStatic.typeId >= IntSize(g_VFX_info) || g_VFX_info[g_CUnitStatic.typeId] == nullptr)) {
                                delete uni;
                                break;
                            }

                            if (groundunit || g_VFX_info[g_CUnitStatic.typeId]->z == 0) {
                                ct = new CUnit();
                            } else {
                                ct = new CAirUnit();
                            }

                            if (uni) {
                                ct->CopyFromUnit(*uni);
                            } else {
                                ct->typeId = g_CUnitStatic.typeId;
                                ct->ApplyFace(g_CUnitStatic.face);
                                ct->ReloadSprite();
                            }

                            this->objects[packet_unit->unit_id] = ct;
                            ct->unit_id = packet_unit->unit_id;
                        }
                        delete uni;

                        if (packet_unit->flags_mask & UNIT_UPD_OWNER) {
                            ct->map_player = mpl;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_HP) {
                            ct->hp = g_CUnitStatic.hp;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_MP) {
                            ct->mp = g_CUnitStatic.mp;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_SKILL_LEVELS) {
                            ct->skill_levels[0] = g_CUnitStatic.skill_levels[0];
                            ct->skill_levels[1] = g_CUnitStatic.skill_levels[1];
                            ct->skill_levels[2] = g_CUnitStatic.skill_levels[2];
                            ct->skill_levels[3] = g_CUnitStatic.skill_levels[3];
                            ct->skill_levels[4] = g_CUnitStatic.skill_levels[4];
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_HP_MP_MAX) {
                            ct->hp_max = g_CUnitStatic.hp_max;
                            ct->mp_max = g_CUnitStatic.mp_max;
                        }

                        uint8_t sval = ct->death_state;

                        if (packet_unit->flags_mask & UNIT_UPD_DIR_POS) {
                            ct->dir = g_CUnitStatic.last_action;
                            ct->x_pos = g_CUnitStatic.x_pos;
                            ct->y_pos = g_CUnitStatic.y_pos;
                            ct->x_pos = ct->x_pos * 0x100 + 0x80;
                            ct->y_pos = ct->y_pos * 0x100 + 0x80;
                            ct->render_x = ct->x_pos;
                            ct->render_y = ct->y_pos;
                            ct->z_pos = 0;
                            if (ct->action_segments > 0 && ct->action == ACTION_MOVE) {
                                ct->action_segments = 0;
                                ct->action_x = 0;
                                ct->action_y = 0;
                            }
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_SERVER_ID) {
                            ct->serverId = g_CUnitStatic.serverId;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_ATTACK) {
                            ct->attack = *(uint16_t*)pdata;
                            pdata += 2;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_DAMAGE) {
                            ct->damage_min = pdata[0];
                            ct->damage_spread = pdata[1];
                            pdata += 2;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_DEFENSE) {
                            ct->defence = *(uint16_t*)pdata;
                            pdata += 2;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_ABSORB) {
                            ct->absorb = *pdata;
                            pdata++;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_SCAN_RANGE) {
                            ct->scan_range = *(uint16_t*)pdata;
                            pdata += 2;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_CARRIED_WEIGHT) {
                            ct->carrying_weight_100g = *(uint16_t*)pdata;
                            pdata += 2;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_MAGIC_PROTECT) {
                            ct->magic_protect[0] = pdata[0];
                            ct->magic_protect[1] = pdata[1];
                            ct->magic_protect[2] = pdata[2];
                            ct->magic_protect[3] = pdata[3];
                            ct->magic_protect[4] = pdata[4];
                            pdata += 5;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_KILL_STATS) {
                            wnd->m_GameSession.monster_killed = *(uint32_t*)(pdata);
                            wnd->m_GameSession.player_killed = *(uint32_t*)(pdata + 4);
                            wnd->m_GameSession.death_count = *(uint32_t*)(pdata + 8);
                            wnd->m_GameSession.fragCount = *(uint32_t*)(pdata + 12);

                            pdata += 16;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_SPEED) {
                            ct->speed = *pdata;
                            pdata++;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_SPELLS) {
                            ct->spells = *(int32_t*)pdata;
                            pdata += 4;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_SPELLS) {
                            ct->active_spell = *pdata;
                            pdata++;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_EXP_SPHERE0) {
                            ct->experience_per_sphere[0] = *(int32_t*)pdata;
                            pdata += 4;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_EXP_SPHERE1) {
                            ct->experience_per_sphere[1] = *(int32_t*)pdata;
                            pdata += 4;
                        }
                        if (packet_unit->flags_mask & UNIT_UPD_EXP_SPHERE2) {
                            ct->experience_per_sphere[2] = *(int32_t*)pdata;
                            pdata += 4;
                        }
                        if (packet_unit->flags_mask & UNIT_UPD_EXP_SPHERE3) {
                            ct->experience_per_sphere[3] = *(int32_t*)pdata;
                            pdata += 4;
                        }
                        if (packet_unit->flags_mask & UNIT_UPD_EXP_SPHERE4) {
                            ct->experience_per_sphere[4] = *(int32_t*)pdata;
                            pdata += 4;
                        }
                        if (packet_unit->flags_mask & UNIT_UPD_BASE_STATS) {
                            ct->body = pdata[0];
                            ct->reaction = pdata[1];
                            ct->mind = pdata[2];
                            ct->spirit = pdata[3];

                            ct->stat_body = pdata[4];
                            ct->stat_reaction = pdata[5];
                            ct->stat_mind = pdata[6];
                            ct->stat_spirit = pdata[7];

                            pdata += 8;
                        }

                        ct->exp_summary = ct->experience_per_sphere[0] + ct->experience_per_sphere[1] + ct->experience_per_sphere[2] + ct->experience_per_sphere[3] + ct->experience_per_sphere[4];

                        if ((packet_unit->flags_mask & UNIT_UPD_DIR_POS) != 0 && ct->unit_id > 0x5fff) {
                            ct->unitFlags &= ~UNIT_FLAG_HIDDEN;
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_NAME) {
                            char name_buf[25];
                            memcpy(name_buf, pdata, 24);
                            name_buf[24] = '\0';
                            memset(ct->unit_name, 0, sizeof(ct->unit_name));
                            memset(ct->clan_name, 0, sizeof(ct->clan_name));
                            char* dpos = strchr(name_buf, '|');
                            if (!dpos) {
                                strncpy(ct->unit_name, name_buf, sizeof(ct->unit_name) - 1);
                            } else {
                                size_t nlen = (size_t)(dpos - name_buf);
                                if (nlen >= sizeof(ct->unit_name)) {
                                    nlen = sizeof(ct->unit_name) - 1;
                                }
                                memcpy(ct->unit_name, name_buf, nlen);
                                strncpy(ct->clan_name, dpos + 1, sizeof(ct->clan_name) - 1);
                            }
                            pdata += 12 + 12;
                        }

                        if (wnd->sessionMode == SESSION_LOCAL_BATTLE) {
                            if (ct->serverId == 0x15) {
                                this->my_unit = ct;
                                this->my_unit->unitFlags |= UNIT_FLAG_TOKEN_GOLD_ENTRY;
                            }
                        } else if (this->my_main_unit != nullptr && ct->map_player == this->my_main_unit && (ct->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
                            this->my_unit = ct;
                            this->my_unit->unitFlags |= UNIT_FLAG_TOKEN_GOLD_ENTRY;
                        }

                        if (ct->unit_name[0] == 0 && ct->serverId != 0) {
                            strncpy(ct->unit_name, txt_npcnames.GetLine(ct->serverId - 1), sizeof(ct->unit_name) - 1);
                            ct->unit_name[sizeof(ct->unit_name) - 1] = '\0';
                        }

                        if (packet_unit->flags_mask & UNIT_UPD_EFFECTS) {
                            ct->effect_timers.clear();
                        }

                        if (ct_exist && (wnd->dialogsMask & DIALOG_MASK_CHARGEN) != 0) {
                            if ((packet_unit->flags_mask & UNIT_UPD_TYPE_FACE) != 0) {
                                ct->face = g_CUnitStatic.face;
                            }

                            this->my_unit->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
                        }

                        if ((packet_unit->flags_mask & UNIT_UPD_SPELLS) != 0) {
                            ct->availableSpellMask = 0;
                            if (this->my_main_unit != nullptr && ct->map_player == this->my_main_unit && ct->spells != 0) {
                                for (int i = 0; i < 32; i++) {
                                    if ((ct->spells & (1 << i)) != 0) {
                                        ct->availableSpellMask |= SPELL_ID_TO_BOOK_MASK[i];
                                    }
                                }
                            }
                        }

                        if (ct->hp < -600) {
                            ct->death_state = 5;
                        } else if (ct->hp < -40) {
                            ct->death_state = 4;
                        } else if (ct->hp < -20) {
                            ct->death_state = 3;
                        } else if (ct->hp < -10) {
                            ct->death_state = 2;
                        } else if (ct->hp < 1) {
                            ct->death_state = 1;
                        } else {
                            ct->death_state = 0;
                        }

                        g_CUnitStatic.death_state = ct->death_state;

                        if (ct->serverId != 0 && ct->serverId < 21 && ct->death_state > 1) {
                            ScenarioSetVar(ct->serverId + 0x213, 0);
                        }

                        if (wnd->sessionMode != SESSION_LOCAL_BATTLE && (ct->unitFlags & UNIT_FLAG_TOKEN_GOLD_ENTRY) != 0) {
                            if ((packet_unit->flags_mask & (UNIT_UPD_BASE_STATS | UNIT_UPD_KILL_STATS | UNIT_UPD_SPELLS)) == 0) {
                                if ((packet_unit->flags_mask & (UNIT_UPD_EXP_SPHERE0 | UNIT_UPD_EXP_SPHERE1 | UNIT_UPD_EXP_SPHERE2 | UNIT_UPD_EXP_SPHERE3 | UNIT_UPD_EXP_SPHERE4)) != 0) {
                                    wnd->m_GameSession.AutosaveTick();
                                }
                            } else {
                                wnd->m_GameSession.AutosaveCharacter();
                            }
                        }

                        switch (ct->death_state) {
                        case 0:
                            if (sval != 0) {
                                ct->action = ACTION_NONE;
                                if (ct->unitFlags & UNIT_FLAG_PLAYER_CLASS) {
                                    ct->ReloadSprite();
                                }
                            }
                            break;

                        case 1:
                            if (sval == 0) {
                                UnitVFXInfo* dying = g_VFX_info[ g_VFX_info[ct->typeId]->dying ];
                                ct->action_segments = dying->dying_phases * 2;
                                ct->action = ACTION_DIE;
                                ct->action_dir = ct->dir;
                                ct->action_phase = 0;
                                ct->move_accum_y = 0;
                                ct->move_accum_x = 0;
                                ct->action_x = ct->x_pos;
                                ct->action_y = ct->y_pos;
                                ct->PlayHitSound(3);
                                ct->ReloadSprite();
                            } else if (sval == 1) {
                                UnitVFXInfo* dying = g_VFX_info[g_VFX_info[ct->typeId]->dying];
                                ct->action_segments = 4;
                                ct->action = ACTION_DIE;
                                ct->action_dir = ct->dir;
                                ct->action_phase = dying->dying_phases * 2 - 4;
                                ct->move_accum_y = 0;
                                ct->move_accum_x = 0;
                                ct->action_x = ct->x_pos;
                                ct->action_y = ct->y_pos;
                                ct->PlayHitSound(2);
                                ct->ReloadSprite();
                            }
                            break;

                        case 2:
                        case 3:
                        case 4:
                            if (wnd->sessionMode != SESSION_LOCAL_BATTLE && ct == this->my_unit && ct->death_state == 4 && sval < 4) {
                                if (wnd->net_session.internet_game == 0 || wnd->hat_settings.ishat == 0 || wnd->hat_settings.deathmatch == 0) {
                                    this->msglog.Add(txt_patch.GetLine(0x44), clr_log_sblack, 10000);
                                }
                                this->msglog.Add(txt_patch.GetLine(0x45), clr_log_sblack, 10000);
                            }

                            if (sval < 2 && this->my_main_unit != nullptr && ct->map_player != nullptr && this->my_main_unit->IsHostile(ct->map_player->index) != 0) {
                                wnd->m_FameHall.AddDifficultyPoint();
                            }

                            ct->controlGroupMask = 0;
                            ct->effect_timers.clear();
                            ct->transientVisualElements.clear();
                            if (ct->IsSelected() != 0) {
                                ct->SetSelected(0);
                                this->UpdateSelectionState();
                            }

                            break;

                        case 5:
                            ct->controlGroupMask = 0;
                            ct->effect_timers.clear();
                            ct->transientVisualElements.clear();
                            if (ct->IsSelected() != 0) {
                                ct->SetSelected(0);
                                this->UpdateSelectionState();
                            }

                            if (ct->unit_id < 0x6000) {
                                erase_object(packet_unit->unit_id, ct);
                            }
                            break;
                        }
                        if (g_CUnitStatic.death_state < 5) {
                            if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0 && this->scenario) {
                                ct->UpdateMapPosition();
                            }

                            if (this->primary_selected_object == ct) {
                                wnd->vis_charinfo->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
                                wnd->vis_sidestatus->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
                            }

                            if (ct->IsSelected() != 0 && ((ct->unitFlags & UNIT_FLAG_MAGE) != 0 || (packet_unit->flags_mask & UNIT_UPD_SPELLS) != 0)) {
                                this->UpdateSelectionState();
                            }

                            ct->m_bSelectionDirty = 1;
                        }
                    }
                }
            }
        }
            break;

        case UNIT_TURN: {
            CUnit* ct = nullptr;
            if (MapLookup(this->objects, packet_action->unit_id, *(CGameObject**)&ct) == 0) {
                if (g_EnableTrace != 0) {
                    sprintf(buf, "Invalid unit #%d. Command Turn.", packet_action->unit_id);
                    this->msglog.Add(buf, clrsh_TechBlack, 5000);
                }
            } else {
                if (ct->action_segments != 0) {
                    if (g_EnableTrace) {
                        switch (ct->action) {
                        case 1:
                            sprintf(buf, "Overriding \'Move\' by \'Turn\'. %d segments lost.", ct->action_segments);
                            break;
                        case 3:
                            sprintf(buf, "Overriding \'Attack\' by \'Turn\'. %d segments lost.", ct->action_segments);
                            break;
                        case 5:
                            buf[0] = 0;
                            break;
                        case 7:
                            sprintf(buf, "Overriding \'Shoot\' by \'Turn\'. %d segments lost.", ct->action_segments);
                            break;
                        case 8:
                            sprintf(buf, "Overriding \'Cast\' by \'Turn\'. %d segments lost.", ct->action_segments);
                            break;

                        default:
                            sprintf(buf, "Overriding <Command %d> by \'Turn\'. %d segments lost.", ct->action, ct->action_segments);
                            break;
                        }
                        this->msglog.Add(buf, clrsh_TechBlack, 5000);
                    }
                }
                if (ct->hp > 0) {
                    if (ct->action_segments > 0 && ct->action == ACTION_MOVE) {
                        ct->x_pos += ct->action_x;
                        ct->y_pos += ct->action_y;
                        ct->render_x = ct->x_pos;
                        ct->render_y = ct->y_pos;
                        ct->action_x = 0;
                        ct->action_y = 0;
                    }
                    ct->action_segments = packet_action->segments;
                    ct->action = ACTION_TURN;
                    ct->action_dir = packet_action->angle;
                    ct->turn_angle = ct->dir * 16;
                    ct->action_phase = 0;
                    ct->move_accum_y = 0;
                    ct->move_accum_x = 0;
                }
            }
        }
            break;

        case UNIT_ATTACK: {
            CUnit* ct = nullptr;
            if (MapLookup(this->objects, packet_action->unit_id, *(CGameObject**)&ct) == 0) {
                if (g_EnableTrace != 0) {
                    sprintf(buf, "Invalid unit #%d. Command Attack.", packet_action->unit_id);
                    this->msglog.Add(buf, clrsh_TechBlack, 5000);
                }
            } else {
                // Retail drops incoming UNIT_ATTACK whenever action_segments != 0, leaving
                // 14-tick 2H swings (swordsman2h/axeman2h/clubman2h) idle for an entire attack
                // cycle when the server's 12-14 tick melee cadence overlaps the trailing
                // recovery frames. Restart the swing when the current action is Attack or Turn.
                const bool can_start = ct->action_segments == 0 || ct->action == ACTION_ATTACK || ct->action == ACTION_TURN;
                if (can_start) {
                    UnitVFXInfo* vfx = g_VFX_info[ct->typeId];
                    if (vfx->attack_phases != 0 && ct->hp > 0) {
                        ct->action_segments = vfx->attack_anim_frame_cnt;
                        ct->action = ACTION_ATTACK;
                        ct->action_dir = packet_action->angle;
                        ct->action_phase = 0;
                        ct->move_accum_y = 0;
                        ct->move_accum_x = 0;
                        break;
                    }
                }
                
                if (ct->action_segments != 0) {
                    if (g_EnableTrace) {
                        switch (ct->action) {
                        case 1:
                            sprintf(buf, "Overriding \'Move\' by \'Attack\'. %d segments lost.", ct->action_segments);
                            break;
                        case 3:
                            sprintf(buf, "Overriding \'Attack\' by \'Attack\'. %d segments lost.", ct->action_segments);
                            break;
                        case 5:
                            buf[0] = 0;
                            break;
                        case 7:
                            sprintf(buf, "Overriding \'Shoot\' by \'Attack\'. %d segments lost.", ct->action_segments);
                            break;
                        case 8:
                            sprintf(buf, "Overriding \'Cast\' by \'Attack\'. %d segments lost.", ct->action_segments);
                            break;
                        default:
                            sprintf(buf, "Overriding <Command %d> by \'Attack\'. %d segments lost.", ct->action, ct->action_segments);
                            break;
                        }

                        this->msglog.Add(buf, clrsh_TechBlack, 5000);
                    }
                }
            }
        }
            break;

        case RANGED_ATTACK: {
            CUnit* ct = nullptr;
            if (MapLookup(this->objects, packet_ranged_attack->unit_id, *(CGameObject**)&ct) == 0) {
                if (g_EnableTrace) {
                    sprintf(buf, "Invalid unit #%d. Command Ranged Attack.", packet_ranged_attack->unit_id);
                    this->msglog.Add(buf, clrsh_TechBlack, 5000);
                }
            } else if (ct->action_segments == 0 && ct->hp > 0) {
                ct->action_segments = g_VFX_info[ct->typeId]->attack_anim_frame_cnt;
                ct->action = ACTION_SHOOT;
                ct->action_phase = 0;
                ct->move_accum_y = 0;
                ct->move_accum_x = 0;
                ct->action_target = packet_ranged_attack->target_id;
                ct->action_dir = ct->dir;
            } else if (ct->action_segments != 0) {
                if (g_EnableTrace) {
                    switch (ct->action) {
                    case 1:
                        sprintf(buf, "Overriding \'Move\' by \'Shoot\'. %d segments lost.", ct->action_segments);
                        break;
                    case 3:
                        sprintf(buf, "Overriding \'Attack\' by \'Shoot\'. %d segments lost.", ct->action_segments);
                        break;
                    case 5:
                        buf[0] = 0;
                        break;
                    case 7:
                        sprintf(buf, "Overriding \'Shoot\' by \'Shoot\'. %d segments lost.", ct->action_segments);
                        break;
                    case 8:
                        sprintf(buf, "Overriding \'Cast\' by \'Shoot\'. %d segments lost.", ct->action_segments);
                        break;
                    default:
                        sprintf(buf, "Overriding <Command %d> by \'Shoot\'. %d segments lost.", ct->action, ct->action_segments);
                        break;
                    }

                    this->msglog.Add(buf, clrsh_TechBlack, 5000);
                }
            }
        }
            break;

        case UNIT_DAMAGED: {
            CUnit* ct = nullptr;
            if (MapLookup(this->objects, packet_unit_hp->unit_id, *(CGameObject**)&ct) == 0) {
                if (g_EnableTrace) {
                    sprintf(buf, "Invalid unit #%d. Command Take damage.", packet_unit_hp->unit_id);
                    this->msglog.Add(buf, clrsh_TechBlack, 5000);
                }
            } else {
                if (this->flying_hp && packet_unit_hp->hp < ct->hp) {
                    bool not_me = ct->map_player != this->my_main_unit;

                    int32_t a = ct->GetTileWidth();
                    int32_t dx = a * 16;

                    if (not_me) {
                        dx = -dx;
                    }

                    TakeDamage::AddDamage(&this->damage_labels, TakeDamage(ct->hp - packet_unit_hp->hp, nullptr, not_me, dx, a * -48, ct) );
                }
                if (ct->hp == packet_unit_hp->hp) {
                    ct->PlayHitSound(0);
                } else if (ct->hp > -10) {
                    if (ct->hp < ct->hp_max / 2) {
                        ct->PlayHitSound(2);
                    } else {
                        ct->PlayHitSound(1);
                    }
                }

                ct->hp = packet_unit_hp->hp;
                if (this->primary_selected_object == ct) {
                    wnd->vis_charinfo->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
                    wnd->vis_sidestatus->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
                }
                ct->m_bSelectionDirty = 1;
            }
        }
            break;
        

        case ITEM_LIST: {
            const uint8_t list_mode = packet_state->mode & 0x7f;
            bool restored_bag_drag = false;
            if (wnd->drag_entry != nullptr && list_mode == wnd->drag_src_tab) {
                if (list_mode == ITEM_LIST_EQUIPMENT) {
                    CUnit* drag_unit = nullptr;
                    if (MapLookup(this->objects, packet_state->building_id, *(CGameObject**)&drag_unit) != 0 &&
                        drag_unit == this->primary_selected_object) {
                        g_Cursors[CURSOR_DEFAULT]->Use();
                        int32_t slot = wnd->drag_src_slot;
                        if (slot >= 0 && slot < 12 &&
                            (packet_state->start_index & (1 << slot)) == 0 &&
                            drag_unit->equipmentTokens[slot] == nullptr) {
                            // Partial equipment update does not cover the dragged slot:
                            // put the item back instead of deleting it.
                            drag_unit->equipmentTokens[slot] = wnd->drag_entry;
                        } else {
                            delete wnd->drag_entry;
                        }
                        wnd->ResetItemCursor();
                    }
                } else if (list_mode == ITEM_LIST_INVENTORY) {
                    CUnit* drag_unit = nullptr;
                    if (MapLookup(this->objects, packet_state->building_id, *(CGameObject**)&drag_unit) != 0 &&
                        drag_unit == this->primary_selected_object) {
                        g_Cursors[CURSOR_DEFAULT]->Use();
                        if (wnd->drag_entry->IsEmpty() != 0 && this->my_main_unit != nullptr) {
                            this->my_main_unit->gold += wnd->drag_entry->count;
                        }
                        if ((packet_state->mode & ITEM_LIST_PARTIAL_UPDATE) != 0) {
                            // Partial inventory update only replaces a slice of tokenEntries:
                            // restore the dragged item locally before applying the slice so
                            // indices and count stay in sync with the server.
                            // Deviation from vanilla: the item goes back to where it was taken
                            // from (RestoreTakenEntry). Retail stacked it onto the first entry
                            // with the same key, which is another stack when an item has several.
                            wnd->drag_entry->slot_code = 2;
                            RestoreTakenEntry(drag_unit->tokenEntries, wnd->drag_entry, wnd->drag_src_slot);
                            restored_bag_drag = true;
                        } else {
                            delete wnd->drag_entry;
                        }
                        wnd->ResetItemCursor();
                    }
                } else {
                    g_Cursors[CURSOR_DEFAULT]->Use();
                    delete wnd->drag_entry;
                    wnd->ResetItemCursor();
                }
            }
            CUnit* ct = nullptr;
            switch (list_mode) {
            case ITEM_LIST_EQUIPMENT:
                if (MapLookup(this->objects, packet_state->building_id, *(CGameObject**)&ct) != 0) {
                    uint8_t *pdata = packet_state->data;
                    for (int i = 0; i < 12; i++) {
                        if ((packet_state->start_index & (1 << i)) != 0) {
                            if (ct->equipmentTokens[i]) {
                                delete ct->equipmentTokens[i];
                            }

                            TokenEntry* itm = new TokenEntry(&pdata, 0);
                            if (itm->item_id == 0) {
                                delete itm;
                                ct->equipmentTokens[i] = nullptr;
                            } else {
                                itm->slot_code = 1;
                                ct->equipmentTokens[i] = itm;

                                if (g_EnableTrace) {
                                    std::string logstr = "Invalid item weared " + ct->equipmentTokens[i]->GetSpriteName();

                                    if (ct->equipmentTokens[i]->HasKnownName() == 0 && g_EnableTrace != 0) {
                                        TextFile f;
                                        if (f.Open("error.log", TextFile::kAppend)) {
                                            f.WriteString(DateTime::Now().Format("%d.%m.%y %H:%M:%S ") + logstr + "\n");
                                            f.Close();
                                        }
                                        wnd->vis_map_context->msglog.Add(logstr.c_str(), clrsh_TechBlack, 30000);
                                    }
                                }
                            }
                        }
                    }

                    ct->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;

                    if ((wnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
                        CVisualObject* shop = wnd->vis_root->FindChild(1000);
                        if (shop != nullptr) {
                            shop->MsgProc(VIS_MSG_REFRESH_ITEM_GRIDS, packet_state->mode & 0x7f, 0);
                        }
                    }

                    ct->ReloadSprite();

                    ct->m_bSelectionDirty = 1;

                    if ((ct->unitFlags & UNIT_FLAG_TOKEN_GOLD_ENTRY) != 0 && wnd->sessionMode != SESSION_LOCAL_BATTLE) {
                        uint8_t* pdata = packet_state->data;
                        for (int i = 0; i < 12; i++) {
                            if ((packet_state->start_index & (1 << i)) != 0) {
                                if (this->hero_equipment[i]) {
                                    delete this->hero_equipment[i];
                                }

                                this->hero_equipment[i] = ReadItem(&pdata);
                            }
                        }

                        packet_state->data_size = 0;

                        for (int i = 0; i < 12; i++) {
                            if (!this->hero_equipment[i]) {
                                Item item;
                                item.StoreToPacket(packet_state, 0);
                            } else {
                                this->hero_equipment[i]->StoreToPacket(packet_state, 0);
                            }
                        }

                        if (wnd->net_session.internet_game == 0 || wnd->hat_settings.ishat == 0 || wnd->hat_settings.deathmatch == 0)
                        {
                            std::string fname = wnd->m_GameSession.GetSelectedRosterPath();
                            if (!fname.empty()) {
                                WritePlayerFile(fname.c_str(), nullptr, nullptr, nullptr, packet_state, nullptr, nullptr, 0);
                            }
                        }
                    }
                }
                break;

            case ITEM_LIST_INVENTORY: {
                if (MapLookup(this->objects, packet_state->building_id, *(CGameObject**)&ct) != 0) {
                    if ((packet_state->mode & ITEM_LIST_PARTIAL_UPDATE) == 0) {
                        for (TokenEntry* entry : ct->tokenEntries) {
                            delete entry;
                        }
                        ct->tokenEntries.clear();
                    } else {
                        int num = IntSize(ct->tokenEntries);

                        if ((ct->unitFlags & UNIT_FLAG_TOKEN_GOLD_ENTRY) != 0) {
                            num--;
                        }

                        if (num <= packet_state->start_index) {
                            if (g_EnableTrace) {
                                std::string logstr = "Invalid inventory update! all items ignored.";

                                TextFile f;
                                if (f.Open("error.log", TextFile::kAppend)) {
                                    f.WriteString(DateTime::Now().Format("%d.%m.%y %H:%M:%S ") + logstr + "\n");
                                    f.Close();
                                }
                                wnd->vis_map_context->msglog.Add(logstr.c_str(), clrsh_TechBlack, 30000);
                            }
                            if (restored_bag_drag) {
                                if ((wnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
                                    CVisualObject* shop = wnd->vis_root->FindChild(1000);
                                    if (shop != nullptr) {
                                        shop->MsgProc(VIS_MSG_REFRESH_ITEM_GRIDS, list_mode, 0);
                                    }
                                } else if (this->selected_object_count == 1 && this->primary_selected_object == ct) {
                                    wnd->vis_invtype1->BindUnitInventory(ct);
                                }
                            }
                            break;
                        }

                        if (num < (packet_state->start_index + packet_state->entry_count)) {
                            if (g_EnableTrace) {
                                std::string logstr = "Invalid inventory update! some items ignored.";

                                TextFile f;
                                if (f.Open("error.log", TextFile::kAppend)) {
                                    f.WriteString(DateTime::Now().Format("%d.%m.%y %H:%M:%S ") + logstr + "\n");
                                    f.Close();
                                }
                                wnd->vis_map_context->msglog.Add(logstr.c_str(), clrsh_TechBlack, 30000);
                            }
                            packet_state->entry_count = num - packet_state->start_index;
                        }

                        for (int i = 0; i < packet_state->entry_count; i++) {
                            if ((i + packet_state->start_index) < IntSize(ct->tokenEntries)) {
                                TokenEntry* o = ct->tokenEntries[i + packet_state->start_index];
                                if (o) {
                                    delete o;
                                    ct->tokenEntries[i + packet_state->start_index] = nullptr;
                                }
                            }
                        }

                        VecRemoveAt(ct->tokenEntries, packet_state->start_index, packet_state->entry_count);

                        if ((ct->unitFlags & UNIT_FLAG_TOKEN_GOLD_ENTRY) != 0 && !ct->tokenEntries.empty()) {
                            delete ct->tokenEntries.back();
                            ct->tokenEntries.pop_back();
                        }
                    }

                    uint8_t* pdata = packet_state->data;
                    for (int i = 0; i < packet_state->entry_count; i++) {
                        TokenEntry* obj = new TokenEntry(&pdata, 0);
                        obj->slot_code = 2;

                        if (obj->HasKnownName()) {
                            VecInsertAt(ct->tokenEntries, i + packet_state->start_index, obj);
                        } else {
                            if (g_EnableTrace) {
                                // client 40dac9: only items without a known name are
                                // reported as invalid (mode 1 does the same).
                                std::string logstr = "Invalid item in inventory " + obj->GetSpriteName();

                                TextFile f;
                                if (f.Open("error.log", TextFile::kAppend)) {
                                    f.WriteString(DateTime::Now().Format("%d.%m.%y %H:%M:%S ") + logstr + "\n");
                                    f.Close();
                                }
                                wnd->vis_map_context->msglog.Add(logstr.c_str(), clrsh_TechBlack, 30000);
                            }
                            delete obj;
                            continue;
                        }
                        
                        if ((obj->flg & ItemWireFlags::FLAG_NEWLY_PICKED) != 0) {
                            obj->flg &= ~ItemWireFlags::FLAG_NEWLY_PICKED;

                            char* itmname = nullptr;
                            MapLookup(g_ItemNameMap, obj->item_id, *(void **)&itmname);

                            if (obj->count < 2) {
                                sprintf(buf, "%s %s", TxtFile::AllLines[85], itmname);
                            } else {
                                sprintf(buf, "%s %s (%s %d %s)", TxtFile::AllLines[85], itmname, TxtFile::AllLines[86], obj->count, TxtFile::AllLines[87]);
                            }
                            this->msglog.Add(buf, clr_log_tblack, 3000);
                        }
                    }

                    if ((ct->unitFlags & UNIT_FLAG_TOKEN_GOLD_ENTRY) != 0) {
                        if (wnd->sessionMode != SESSION_LOCAL_BATTLE) {
                            uint8_t *pdata = packet_state->data;
                            for (int i = 0; i < packet_state->entry_count; i++) {
                                if (i + packet_state->start_index < IntSize(this->hero_inventory)) {
                                    Item* itm = this->hero_inventory[i + packet_state->start_index];
                                    if (itm) {
                                        delete itm;
                                    }
                                }

                                Item * itm = ReadItem(&pdata);
                                VecSetAtGrow(this->hero_inventory, i + packet_state->start_index, itm);
                            }

                            if ((packet_state->mode & ITEM_LIST_PARTIAL_UPDATE) == 0) {
                                for (int32_t j = packet_state->entry_count; j < IntSize(this->hero_inventory); j++) {
                                    delete this->hero_inventory[j];
                                }
                                this->hero_inventory.resize(packet_state->entry_count);
                            }
                            
                            packet_state->data_size = 0;

                            for (int i = 0; i < IntSize(this->hero_inventory); i++) {
                                this->hero_inventory[i]->StoreToPacket(packet_state, 0);
                            }

                            if (wnd->net_session.internet_game == 0 || wnd->hat_settings.ishat == 0 || wnd->hat_settings.deathmatch == 0)
                            {
                                std::string fname = wnd->m_GameSession.GetSelectedRosterPath();
                                if (!fname.empty()) {
                                    WritePlayerFile(fname.c_str(), nullptr, nullptr, nullptr, nullptr, packet_state, nullptr, 0);
                                }
                            }
                        }

                        TokenEntry* gt = new TokenEntry(0);
                        gt->item_id = ItemId::REWARD_GOLD;
                        gt->count = this->my_main_unit != nullptr ? this->my_main_unit->gold : 0;
                        gt->flg = 0;
                        gt->mods_count = 0;
                        gt->slot_code = 2;
                        ct->tokenEntries.push_back(gt);
                    }

                    this->UpdateSelectionState();

                    if (wnd->dialogsMask & DIALOG_MASK_SHOP) {
                        CVisualObject* shop = wnd->vis_root->FindChild(1000);
                        if (shop != nullptr) {
                            shop->MsgProc(VIS_MSG_REFRESH_ITEM_GRIDS, packet_state->mode & 0x7f, 0);
                        }
                    } else {
                        if (this->selected_object_count == 1 && this->primary_selected_object == ct) {
                            wnd->vis_invtype1->BindUnitInventory(ct);
                        }
                    }
                    
                }
            }
                break;

            case ITEM_LIST_SHOP_TABLE:
            case ITEM_LIST_SHELF_1:
            case ITEM_LIST_SHELF_2:
            case ITEM_LIST_SHELF_3:
            case ITEM_LIST_SHELF_4: {
                std::vector<TokenEntry*> tmp;

                uint8_t* pdata = packet_state->data;

                for (int i = 0; i < packet_state->entry_count; i++) {
                    TokenEntry* d0 = nullptr;
                    if ((packet_state->mode & 0x7f) == ITEM_LIST_SHOP_TABLE) {
                        d0 = new TokenEntry(&pdata, 1);
                    } else {
                        d0 = new TokenEntry(&pdata, 0);
                    }
                    
                    if (d0->HasKnownName()) {
                        tmp.push_back(d0);
                    } else {
                        if (g_EnableTrace) {
                            std::string logstr = "Invalid item in shop " + d0->GetSpriteName();

                            TextFile f;
                            if (f.Open("error.log", TextFile::kAppend)) {
                                f.WriteString(DateTime::Now().Format("%d.%m.%y %H:%M:%S ") + logstr + "\n");
                                f.Close();
                            }
                            wnd->vis_map_context->msglog.Add(logstr.c_str(), clrsh_TechBlack, 30000);
                        }
                        delete d0;
                    }
                }

                CVisualObject* shop = nullptr;
                if ((wnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
                    shop = wnd->vis_root->FindChild(1000);
                }
                if (shop != nullptr) {
                    shop->MsgProc(VIS_MSG_REFRESH_ITEM_GRIDS, packet_state->mode & 0x7f, reinterpret_cast<uintptr_t>(&tmp));
                } else {
                    for (auto* item : tmp) {
                        delete item;
                    }
                    tmp.clear();
                }
            }
                break;

            case ITEM_LIST_INN_REWARDS: {
                if ((wnd->dialogsMask & DIALOG_MASK_TAVERN) != 0) {
                    VisTav* tavern = (VisTav*) wnd->vis_root->FindChild(0x44c);
                    if (tavern == nullptr) {
                        break;
                    }
                    uint8_t* pdata = packet_state->data;
                    for (int i = 0; i < packet_state->entry_count; i++) {
                        TokenEntry* d0 = new TokenEntry(&pdata, 0);
                        if (d0->HasKnownName() || d0->item_id > ItemId::GOLD_PSEUDO_MIN) {
                            tavern->rewards.push_back(d0);
                        } else {
                            delete d0;
                        }
                    }
                }
            }
                break;
            }
        }
            break;

        case SACK_STATE: {
            CGameObject* ct = nullptr;
            if (MapLookup(this->objects, packet_sack->unit_id, ct) && dynamic_cast<CBackPack*>(ct) == nullptr) {
                erase_object(packet_sack->unit_id, ct);
                ct = nullptr;
            }
            if (ct != nullptr) {
                if (this->my_main_unit != nullptr) {
                    ct->map_player = this->my_main_unit;
                }
                ct->typeId = packet_sack->type_id & 0x3f;
                if (ct->typeId > 5) {
                    ct->typeId = 5;
                }
                if ((packet_sack->type_id & 0x40) != 0) {
                    ct->typeId = 6;
                }
                if ((packet_sack->type_id & 0x80) != 0) {
                    ct->typeId = 7;
                }
                if ((packet_sack->type_id & 0xc0) == 0xc0) {
                    ct->typeId = 8;
                }
            } else {
                CBackPack* pak = new CBackPack();
                this->objects[packet_sack->unit_id] = pak;

                pak->SetVals(packet_sack->unit_id, 1, packet_sack->xpos, packet_sack->ypos, 0, 0, 0, 0, 1);

                pak->map_player = this->my_main_unit != nullptr ? this->my_main_unit : (!this->map_players.empty() ? this->map_players[0] : nullptr);
                pak->typeId = packet_sack->type_id & 0x3f;
                if (pak->typeId > 5) {
                    pak->typeId = 5;
                }
                if ((packet_sack->type_id & 0x40) != 0) {
                    pak->typeId = 6;
                }
                if ((packet_sack->type_id & 0x80) != 0) {
                    pak->typeId = 7;
                }
                if ((packet_sack->type_id & 0xc0) == 0xc0) {
                    pak->typeId = 8;
                }

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0 && this->scenario != nullptr) {
                    pak->UpdateMapPosition();
                }
            }

        }
            break;

        case BUILDING_HP: {
            CUnit* ct = nullptr;
            if (MapLookup(this->objects, packet_building_hp->building_id, *(CGameObject**)&ct)) {
                ct->hp = packet_building_hp->hp;
                if (this->primary_selected_object == ct) {
                    wnd->vis_charinfo->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
                    wnd->vis_sidestatus->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
                }
            }
        }
            break;

        case OPEN_SHOP:
            wnd->PostMessage(MAIN_MSG_SHOW_SHOP, packet_2dwords->param1, 0);
            break;

        case OPEN_INN:
            wnd->PostMessage(MAIN_MSG_SHOW_INN, packet_2dwords->param1, packet_2dwords->param2);
            break;

        case OPEN_GLOBAL_MAP:
            if (ActiveCampaign().client_synced && ActiveCampaign().client_is_city &&
                (wnd->dialogsMask & DIALOG_MASK_GLOBAL_MAP) == 0) {
                wnd->ShowCampaignGlobalMapDialog(packet_2dwords->param1);
            }
            break;

        case EFFECT_MOVE:
            // client 40dac9: the whole move-broadcast handler is gated on the
            // join being complete (scenario).
            if (this->scenario != 0) {
            if ((packet_move->type_id & 1) == 0 || packet_move->type_id >= IntSize(g_ProjectileInfos) || g_ProjectileInfos[packet_move->type_id] == nullptr) {
                CUnit* ct = nullptr;
                if (MapLookup(this->objects, packet_move->unit_id, *(CGameObject**)&ct) == 0) {
                    if (g_EnableTrace != 0) {
                        sprintf(buf, "Invalid unit #%d. Command Cast spell.", packet_move->unit_id);
                        this->msglog.Add(buf, clrsh_TechBlack, 5000);
                    }
                } else if (ct->action_segments == 0 && g_VFX_info[ct->typeId]->attack_phases != 0) {
                    ct->action_segments = g_VFX_info[ct->typeId]->attack_anim_frame_cnt;
                    ct->action = ACTION_CAST;
                    ct->action_phase = 0;

                    if (packet_move->type_id < IntSize(g_ProjectileInfos) && g_ProjectileInfos[packet_move->type_id] != nullptr) {
                        if (g_ProjectileInfos[packet_move->type_id]->homing == 0) {
                            ct->action_x = packet_move->x * 0x100 + 0x80;
                            ct->action_y = packet_move->y * 0x100 + 0x80;
                            ct->action_target = 0;
                        } else {
                            ct->action_target = packet_move->x | (packet_move->y << 8);
                        }
                    } else {
                        ct->action_x = ct->x_pos;
                        ct->action_y = ct->y_pos;
                        ct->action_target = 0;
                    }
                    ct->action_spell = packet_move->type_id;
                }
            } else {
                CProjectile* pj = new CProjectile();
                pj->typeId = packet_move->type_id;
                pj->x_pos = packet_move->x * 0x100 + 0x80;
                pj->y_pos = packet_move->y * 0x100 + 0x80;
                pj->z_pos = 0;
                pj->render_x = pj->x_pos;
                pj->render_y = pj->y_pos;
                pj->action_x = pj->x_pos;
                pj->action_y = pj->y_pos;
                pj->action_z = pj->z_pos;
                pj->action_target = 0;
                pj->action_phase = -1;
                pj->map_player = this->my_main_unit;
                pj->action_segments = packet_move->segments;
                pj->action = ACTION_MOVE;
                pj->pMapObject = this;

                pj->UpdateMapPosition();

                this->projectiles[this->next_projectile_id] = pj;
                this->next_projectile_id++;

                SfxSample* snd = g_SfxArray[packet_move->type_id + sfx_id::projectile_base];
                if (packet_move->type_id != 23 && snd) {
                    int32_t vol = 0;
                    int32_t pan = 0;
                    this->ComputeSoundVolumePan(pj->x_pos, pj->y_pos, &vol, &pan);

                    int priority = (10000 - ::abs(vol)) / 100;

                snd->Play(vol + g_SoundSettings.sfx_pos, pan, 0, priority, 0);
                }
            }
            }
            break;

        case AOE_ZONE:
            // client 40dac9: gated on scenario.
            if (this->scenario != 0) {
            this->ApplyTileLightMask(packet_aoe->x,
                            packet_aoe->y,
                            packet_aoe->width,
                            packet_aoe->height,
                            (packet_aoe->type_id / 2) - 4,
                            packet_aoe->data,
                            packet_aoe->set_flag);
            if (packet_aoe->set_flag == 0) {
                this->full_redraw_requested = 1;
            }
            }
            break;

        case EFFECT_HANG: {
            CGameObject* ct = nullptr;
            if (MapLookup(this->objects, packet_effect->unit_id, ct) != 0) {
                int32_t idx = ct->FindEffectTimer(packet_effect->effect_type);
                if (idx < 0) {
                    ct->effect_timers.push_back((packet_effect->effect_type << 0x10) | 0xffff);
                } else {
                    ct->effect_timers[idx] = (packet_effect->effect_type << 0x10) | 0xffff;
                }

                ct->m_bSelectionDirty = 1;
            }
        }
            break;

        case EFFECT_GONE: {
            CGameObject* ct = nullptr;
            if (MapLookup(this->objects, packet_effect->unit_id, ct) != 0) {
                int32_t idx = ct->FindEffectTimer(packet_effect->effect_type);
                if (idx > -1) {
                    VecRemoveAt(ct->effect_timers, idx);
                }

                ct->m_bSelectionDirty = 1;
            }
        }
        break;

        case EFFECT_MULTI_TARGET: {
            // client 40dac9: gated on scenario.
            if (this->scenario != 0) {
            CGameObject* ct = nullptr;
            // Retail 415fee omits the Lookup return check; EFFECT_MULTI_TARGET can arrive
            // before UNIT_UPDATE creates the caster (e.g. a joining player casting on spawn).
            if (packet_terrain->count < 2 || MapLookup(this->objects, packet_terrain->buf[0], ct) == 0) {
                break;
            }
            if (ct->action_segments == 0 && g_VFX_info[ct->typeId]->attack_phases != 0) {
                ct->action_segments = g_VFX_info[ct->typeId]->attack_anim_frame_cnt;
                ct->action = ACTION_CAST;
                ct->action_phase = 0;

                ct->actionTargets.clear();
                for (int i = 1; i < packet_terrain->count; i++) {
                    ct->actionTargets.push_back(packet_terrain->buf[i]);
                }

                ct->action_target = packet_terrain->buf[1];
                ct->action_spell = 0x1e;
            }
            }
        }
        break;

        case EFFECT_FROM: {
            // client 40dac9: gated on scenario.
            if (this->scenario != 0) {
            if (packet_move->type_id >= IntSize(g_ProjectileInfos) || g_ProjectileInfos[packet_move->type_id] == nullptr) {
                break;
            }
            CProjectile* pj = new CProjectile();
            pj->typeId = packet_move->type_id;
            pj->x_pos = (packet_move->unit_id & 0xFF) * 0x100 + 0x80;
            pj->y_pos = (packet_move->unit_id >> 8) * 0x100 + 0x80;
            pj->z_pos = 0;
            pj->render_x = pj->x_pos;
            pj->render_y = pj->y_pos;
            
            if (g_ProjectileInfos[packet_move->type_id]->homing == 0) {
                pj->action_x = packet_move->x * 0x100 + 0x80;
                pj->action_y = packet_move->y * 0x100 + 0x80;
                pj->action_target = 0;
            } else {
                pj->action_target = packet_move->x | (packet_move->y << 8);
            }

            pj->action_z = pj->z_pos;
            pj->action_phase = (pj->typeId == 28 || pj->typeId == 30) ? 0 : -1;
            pj->action_segments = (pj->typeId == 28 && packet_move->segments == 0) ? 13 : packet_move->segments;
            pj->map_player = this->my_main_unit;
            pj->action = ACTION_MOVE;
            pj->pMapObject = this;

            pj->UpdateMapPosition();
            
            this->projectiles[this->next_projectile_id] = pj;
            this->next_projectile_id++;

            SfxSample* snd = g_SfxArray[packet_move->type_id + sfx_id::projectile_base];
            if (packet_move->type_id != 23 && snd) {
                int32_t vol = 0;
                int32_t pan = 0;
                this->ComputeSoundVolumePan(pj->x_pos, pj->y_pos, &vol, &pan);

                int priority = (10000 - ::abs(vol)) / 100;

                snd->Play(vol + g_SoundSettings.sfx_pos, pan, 0, priority, 0);
            }
            }
        }
        break;

        case EFFECT_MULTI_FROM: {
            // client 4160fc: gated on scenario.
            if (this->scenario != 0) {
                if (packet_terrain->count < 2) {
                    break;
                }
                CProjectile* pj = new CProjectile();
                pj->typeId = 0x1e;
                pj->x_pos = (packet_terrain->buf[0] & 0xFF) * 0x100 + 0x80;
                pj->y_pos = (packet_terrain->buf[0] & 0xFF00) /* * 0x100*/ + 0x80;
                pj->z_pos = 0;
                pj->render_x = pj->x_pos;
                pj->render_y = pj->y_pos;

                pj->actionTargets.clear();

                for (int i = 1; i < packet_terrain->count; i++) {
                    pj->actionTargets.push_back(packet_terrain->buf[i]);
                }

                pj->action_target = packet_terrain->buf[1];
                pj->action_z = pj->z_pos;
                pj->action_phase = 0;
                pj->map_player = this->my_main_unit;
                pj->action_segments = 13;
                pj->action = ACTION_MOVE;
                pj->pMapObject = this;

                pj->UpdateMapPosition();

                this->projectiles[this->next_projectile_id] = pj;
                this->next_projectile_id++;

                SfxSample* snd = g_SfxArray[pj->typeId + sfx_id::projectile_base];
                if (pj->typeId != 23 && snd) {
                    int32_t vol = 0;
                    int32_t pan = 0;
                    this->ComputeSoundVolumePan(pj->x_pos, pj->y_pos, &vol, &pan);

                    int priority = (10000 - ::abs(vol)) / 100;

                    snd->Play(vol + g_SoundSettings.sfx_pos, pan, 0, priority, 0);
                }
            }
        }
        break;

        case CHAT: {
            if (packet_join->player_id == 0 || packet_join->player_id >= IntSize(this->map_players) || this->map_players[packet_join->player_id] == nullptr) {
                this->msglog.Add(packet_join->name, clr_log_sblack, 10000);
            } else if (this->my_main_unit == nullptr || this->my_main_unit->IsMuted(packet_join->player_id) == 0 || packet_join->token_id == CHAT_TYPE_GLOBAL) {
                MapPlayerData* dat = this->map_players[packet_join->player_id];

                std::string chat_text = std::string(dat->name) + ": " + packet_join->name;
                // Tangar CHAT_prependType (413DF7/413F86) -> chatAddStringCpp: with
                // altchat on, prefix the message with its type from patch.txt lines
                // 223-225 (ally/private/shout). Regular and global chat stay
                // unprefixed.
                if (tangar_cfg::g_altchat) {
                    const char* str_type = nullptr;
                    if (packet_join->token_id == CHAT_TYPE_ALLIES) {
                        str_type = txt_patch.GetLine(223);
                    } else if (packet_join->token_id == CHAT_TYPE_PRIVATE) {
                        str_type = txt_patch.GetLine(224);
                    } else if (packet_join->token_id == CHAT_TYPE_YELL) {
                        str_type = txt_patch.GetLine(225);
                    }
                    if (str_type != nullptr) {
                        chat_text = std::string("[") + str_type + "] " + chat_text;
                    }
                }

                if (g_MessageColors == 0 || (wnd->dialogsMask & DIALOG_MASK_INGAME) == 0) {
                    this->msglog.Add(chat_text.c_str(), g_colors_human_pals[dat->color], 10000);
                } else {
                    uint16_t* clr = nullptr;
                    switch (packet_join->token_id) {
                    case CHAT_TYPE_REGULAR:
                    case CHAT_TYPE_GLOBAL:
                        clr = clr_log_tok0;
                        break;
                    case CHAT_TYPE_ALLIES:
                        clr = clr_log_tok1;
                        break;
                    case CHAT_TYPE_PRIVATE:
                        clr = clr_log_tok2;
                        break;
                    case CHAT_TYPE_YELL:
                        clr = clr_log_tok3;
                        break;
                    }

                    this->msglog.Add(chat_text.c_str(), clr, 10000);
                }

                g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                
            }
            wnd->vis_root->MsgProc(VIS_MSG_NETMAP_CHAT_SYNC, 0, 0);
        }
        break;

        case TEAM_NOTIFY: {
            switch (packet_2dwords->param1) {
            case TEAM_NOTIFY_UNREACHABLE:
                if (g_EnableTrace) {
                    this->msglog.Add(TxtFile::AllLines[0x81], clr_log_sblack, 3000);
                }
                break;

            case TEAM_NOTIFY_SPHERE_LEVELUP: {
                if (this->my_unit == nullptr) {
                    break;
                }
                int32_t texid = packet_2dwords->param2 & 0xffff;
                int32_t serv_id = (packet_2dwords->param2 >> 16) & 0xffff;

                std::string txt;

                if ((this->my_unit->unitFlags & UNIT_FLAG_MAGE) == 0) {
                    txt = TxtFile::AllLines[texid + 0x81];
                } else {
                    txt = TxtFile::AllLines[texid + 0x86];
                }

                if (wnd->sessionMode == SESSION_LOCAL_BATTLE) {
                    CUnit* ct = this->FindUnitByServerId(serv_id);
                    if (ct) {
                        if ((ct->unitFlags & UNIT_FLAG_MAGE) == 0) {
                            txt = TxtFile::AllLines[texid + 0x81] + std::string(" (") + ct->unit_name + ")";
                        } else {
                            txt = TxtFile::AllLines[texid + 0x86] + std::string(" (") + ct->unit_name + ")";
                        }
                    }
                }

                this->msglog.Add(txt.c_str(), clr_log_sblack, 3000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
            }
                break;

            case TEAM_NOTIFY_PLAYER_JOINED_NEW:
                if (this->my_main_unit == nullptr || packet_2dwords->param2 >= IntSize(this->map_players) || this->map_players[packet_2dwords->param2] == nullptr) {
                    break;
                }
                if (packet_2dwords->param2 != this->my_main_unit->index) {
                    sprintf(buf, "%s %s %s", TxtFile::AllLines[0xcc], this->map_players[packet_2dwords->param2]->name, TxtFile::AllLines[0xcd]);
                    this->msglog.Add(buf, clr_log_sblack, 5000);
                }
                break;

            case TEAM_NOTIFY_PLAYER_JOINED:
                if (this->my_main_unit == nullptr || packet_2dwords->param2 >= IntSize(this->map_players) || this->map_players[packet_2dwords->param2] == nullptr) {
                    break;
                }
                if (packet_2dwords->param2 == this->my_main_unit->index) {
                    sprintf(buf, "%s %s %s", TxtFile::AllLines[0xd0], this->map_players[packet_2dwords->param2]->name, TxtFile::AllLines[0xd1]);
                } else {
                    sprintf(buf, "%s %s %s", TxtFile::AllLines[0xce], this->map_players[packet_2dwords->param2]->name, TxtFile::AllLines[0xcf]);
                }
                this->msglog.Add(buf, clr_log_sblack, 5000);
                break;

            case TEAM_NOTIFY_PLAYER_FLAGGED:
                if (packet_2dwords->param2 >= IntSize(this->map_players) || this->map_players[packet_2dwords->param2] == nullptr) {
                    break;
                }
                sprintf(buf, "%s %s %s", TxtFile::AllLines[0xdd], this->map_players[packet_2dwords->param2]->name, TxtFile::AllLines[0xde]);
                this->msglog.Add(buf, clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case TEAM_NOTIFY_CHEAT_FAILED:
                if (packet_2dwords->param2 >= IntSize(this->map_players) || this->map_players[packet_2dwords->param2] == nullptr) {
                    break;
                }
                sprintf(buf, "%s %s %s", TxtFile::AllLines[0xdf], this->map_players[packet_2dwords->param2]->name, TxtFile::AllLines[0xe0]);
                this->msglog.Add(buf, clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case TEAM_NOTIFY_CHEAT_OK:
                if (packet_2dwords->param2 >= IntSize(this->map_players) || this->map_players[packet_2dwords->param2] == nullptr) {
                    break;
                }
                sprintf(buf, "%s %s %s", TxtFile::AllLines[0xe1], this->map_players[packet_2dwords->param2]->name, TxtFile::AllLines[0xe2]);
                this->msglog.Add(buf, clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case TEAM_NOTIFY_SHOUT_COOLDOWN:
                sprintf(buf, "%s %d %s", txt_patch.GetLine(0x53), packet_2dwords->param2, txt_patch.GetLine(0x54));
                this->msglog.Add(buf, clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            // client: 40ec22..40eecc — v1.07 teamplay, countdown, and camping notifications
            case TEAM_NOTIFY_STAT_BOOST:
                sprintf(buf, txt_patch.GetLine(0xb3), packet_2dwords->param2);
                this->msglog.Add(buf, clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case TEAM_NOTIFY_TEAMS_READY:
            case TEAM_NOTIFY_TEAM_READY_PROMPT:
                this->msglog.Add(txt_patch.GetLine(packet_2dwords->param1 + 0xb6), clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case TEAM_NOTIFY_MAP_CHANGE_IN:
            case TEAM_NOTIFY_SHUTDOWN_IN:
                if (packet_2dwords->param2 < 60) {
                    sprintf(buf, txt_patch.GetLine(packet_2dwords->param1 + 0xc0), packet_2dwords->param2);
                } else {
                    sprintf(buf, txt_patch.GetLine(packet_2dwords->param1 + 0xbe), packet_2dwords->param2 / 60);
                }
                this->msglog.Add(buf, clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case TEAM_NOTIFY_CAMPING_IN:
                sprintf(buf, txt_patch.GetLine(0xce), packet_2dwords->param2);
                this->msglog.Add(buf, clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case TEAM_NOTIFY_CAMPING_CANCELLED:
                this->msglog.Add(txt_patch.GetLine(0xcf), clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case QuestMap::FLAG_ACCEPTED:
                this->msglog.Add(txt_patch.GetLine(0x58), clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case QuestMap::FLAG_COMPLETED:
                this->msglog.Add(txt_patch.GetLine(0x59), clr_log_sblack, 5000);
                this->msglog.Add(txt_patch.GetLine(0x5a), clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case QuestMap::FLAG_FAILED:
                this->msglog.Add(txt_patch.GetLine(0x5b), clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case QuestMap::FLAG_KILLED_BY_OTHER:
                this->msglog.Add(txt_patch.GetLine(0x5c), clr_log_sblack, 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            // client: 40f07d..40f1fe — CTF rune status notifications
            case 0x100:
            case 0x101:
                this->msglog.Add(txt_patch.GetLine(packet_2dwords->param1 - 0x3e),
                                 (packet_2dwords->param1 & 1) ? g_colors_human_pals[0] : g_colors_human_pals[2],
                                 5000);

                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                }
                break;

            case 0x102:
            case 0x103:
            case 0x104:
            case 0x105:
            case 0x106:
            case 0x107:
                if (packet_2dwords->param2 < IntSize(this->map_players) &&
                    packet_2dwords->param2 != 0 &&
                    this->map_players[packet_2dwords->param2] != nullptr) {
                    sprintf(buf, txt_patch.GetLine(packet_2dwords->param1 - 0x3e), this->map_players[packet_2dwords->param2]->name);
                    this->msglog.Add(buf,
                                     (packet_2dwords->param1 & 1) ? g_colors_human_pals[0] : g_colors_human_pals[2],
                                     5000);

                    if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
                        g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                    }
                }
                break;
            }
        }
        break;

        case PLAYER_ANNOUNCED: {
            this->msglog.Add((txt_patch.GetLine(0x4e) + std::string(" ") + packet_join->name + std::string(" ") + txt_patch.GetLine(0x4f)).c_str(), clr_log_sblack, 5000);
            g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);

            if (this->my_main_unit != nullptr && packet_join->__as_dword == this->my_main_unit->index) {
                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) == 0) {
                    while (g_Director->net_local.ReceiveAnyPacket() != nullptr)
                    {}
                    g_Director->ll_driver.Close();
                    return 0;
                }

                wnd->PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
                g_Director->ll_driver.Close();
            }
        }
            break;

        case KILL_NOTICE: {
            std::string str;
            int32_t kind = (int32_t)packet_2dwords->param2 >> 16;
            packet_2dwords->param2 &= 0xffff;
            if (wnd->net_session.internet_game != 0 && wnd->hat_settings.ishat != 0 && wnd->hat_settings.deathmatch != 0) {
                if (packet_2dwords->param1 != 0 &&
                    packet_2dwords->param1 < IntSize(this->map_players) && this->map_players[packet_2dwords->param1] != nullptr &&
                    packet_2dwords->param2 < IntSize(this->map_players) && this->map_players[packet_2dwords->param2] != nullptr) {
                    if (packet_2dwords->param2 == 0) {
                        str = StrFormat(txt_patch.GetLine((kind - 1) * 3 + 0x8f + Random0N(2)), (const char*)this->map_players[packet_2dwords->param1]->name);
                    } else {
                        str = StrFormat(txt_patch.GetLine((kind - 1) * 3 + 0x8f + Random0N(2)), (const char*)this->map_players[packet_2dwords->param1]->name, (const char*)this->map_players[packet_2dwords->param2]->name);
                    }
                    g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                    this->msglog.Add(str.c_str(), clr_log_sblack, 5000);
                }
                break;
            }
            if (packet_2dwords->param1 != 0 &&
                packet_2dwords->param1 < IntSize(this->map_players) && this->map_players[packet_2dwords->param1] != nullptr &&
                packet_2dwords->param2 != 0 &&
                packet_2dwords->param2 < IntSize(this->map_players) && this->map_players[packet_2dwords->param2] != nullptr) {
                str = StrFormat("%s %s %s %s %s", txt_patch.GetLine(0x50), this->map_players[packet_2dwords->param1]->name, txt_patch.GetLine(0x51), this->map_players[packet_2dwords->param2]->name, txt_patch.GetLine(0x52));
                this->msglog.Add(str.c_str(), clr_log_sblack, 5000);
            }
        }
            break;

        case PLAYER_INFO: {
            bool isin = packet_join->player_id < IntSize(this->map_players);
            if (isin) {
                if (this->map_players[packet_join->player_id] == nullptr) {
                    isin = false;
                }
            }
            MapPlayerData* mp = nullptr;
            if (!isin) {
                int32_t color = packet_join->color < 16 ? packet_join->color : 0xF;
                mp = new MapPlayerData(packet_join->player_id, color);
                mp->token_id = packet_join->token_id;
            } else {
                mp = this->map_players[packet_join->player_id];
            }

            if ((packet_join->flags & 1) == 0) {
                mp->flags &= ~1;
            } else {
                mp->flags |= 1;
            }

            strncpy(mp->name, packet_join->name, 31);
            mp->name[31] = 0;

            if (IntSize(this->map_players) == 1) {
                wnd->m_GameSession.phased_in = (packet_join->flags & 2) != 0;
                this->my_main_unit = mp;
                VecSetAtGrow(this->my_main_unit->diplomacy, 0, 0);
                VecSetAtGrow(this->my_main_unit->diplomacy, mp->index, 0x3a);
                for (auto it = this->objects.begin(); it != this->objects.end(); ) {
                    uint16_t key;
                    CGameObject* obj;
                    auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
                    if (dynamic_cast<const CBackPack*>(obj) != nullptr) {
                        obj->map_player = mp;
                    }
                }
            } else if ((mp->flags & 1) == 0) {
                if (this->my_main_unit != nullptr && mp != this->my_main_unit && (!isin || mp->index >= IntSize(this->my_main_unit->diplomacy))) {
                    VecSetAtGrow(this->my_main_unit->diplomacy, mp->index, 0);
                }
            } else {
                if (this->my_main_unit != nullptr) {
                    VecSetAtGrow(this->my_main_unit->diplomacy, mp->index, 1);
                }
            }

            VecSetAtGrow(this->map_players, mp->index, mp);

            wnd->SyncDiplomacyRoster();

            wnd->vis_root->MsgProc(VIS_MSG_ROSTER_CHANGED, 0, 0);
        }
            break;

        case PLAYER_LEFT: {
            if (this->my_main_unit == nullptr) {
                break;
            }
            if (packet_2dwords->param1 == this->my_main_unit->index) {
                wnd->PostMessage(MAIN_MSG_LEAVE_TO_NETWORK_MENU, 0, 0);
                g_Director->ll_driver.Close();
                break;
            }

            if (packet_2dwords->param1 >= IntSize(this->map_players) || this->map_players[packet_2dwords->param1] == nullptr) {
                break;
            }

            std::vector<uint16_t> tmp;
            for (auto it = this->objects.begin(); it != this->objects.end(); ) {
                uint16_t key;
                CGameObject* obj;
                auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
                
                if (obj->map_player == this->map_players[packet_2dwords->param1]) {
                    tmp.push_back(key);
                }
            }

            for (int i = 0; i < IntSize(tmp); i++) {
                CGameObject* obj;
                MapLookup(this->objects, tmp[i], obj);
                this->objects.erase(tmp[i]);

                TakeDamage::RemoveDamagesFor(&this->damage_labels, (CUnit*)obj);
                if (obj->IsSelected() != 0) {
                    this->order_mode = ORDER_MODE_NONE;
                    wnd->vis_spellbook->ClearSpellSelection();
                    wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
                }

                if (this->hovered_unit == (CUnit*)obj) {
                    this->hovered_unit = nullptr;
                    this->hovered_unit_id = 0;
                }
                if (this->primary_selected_object == obj) {
                    this->primary_selected_object = nullptr;
                }
                delete obj;
            }

            this->UpdateSelectionState();

            delete this->map_players[packet_2dwords->param1];
            this->map_players[packet_2dwords->param1] = nullptr;
            wnd->vis_root->MsgProc(VIS_MSG_ROSTER_CHANGED, 0, 0);

            wnd->SyncDiplomacyRoster();
        }
        break;

        case TERRAIN_DATA: {
            std::vector<uint16_t> tmp;
            tmp.resize(packet_terrain->count);
            memcpy(tmp.data(), packet_terrain->buf, packet_terrain->count * 2);
            this->ApplyLandscapeFlags(&tmp);
        }
            break;

        case ENEMY_EQUIPMENT: {
            CUnit* ct = nullptr;
            if (packet_equip->unit_id != 0 && MapLookup(this->objects, packet_equip->unit_id, *(CGameObject**)&ct) != 0) {
                int pr = 0;
                for (int i = 0; i < 12; i++) {
                    if ((packet_equip->flags & (1 << i)) != 0) {
                        if (ct->equipmentTokens[i]) {
                            delete ct->equipmentTokens[i];
                        }

                        if (packet_equip->prop[pr] == 0) {
                            ct->equipmentTokens[i] = nullptr;
                        } else {
                            TokenEntry* itm = new TokenEntry(0);
                            itm->item_id = packet_equip->prop[pr];
                            itm->count = 1;
                            itm->flg = 0;
                            itm->mods_count = 0;
                            itm->mods_size = 0;
                            itm->slot_code = 1;

                            ct->equipmentTokens[i] = itm;
                        }
                        pr++;
                    }
                }

                ct->unitFlags |= UNIT_FLAG_EQUIP_CHANGED;
                ct->ReloadSprite();
            }
        }
            break;

        case MAP_REVEAL: {
            switch(packet_2dwords->param1) {
            case 0:
                g_MapRevealed = 0;
                break;

            case 1: {
                g_MapRevealed = 1;
                // Tangar showmap.xck (40F264): the reveal is a flag only — the
                // landscape cells are not stamped 0xc000 (no permanent fog
                // removal) and the full-stats cheats below stay disabled.
            }
                break;
            case 2:
                wnd->PostMessage(MAIN_MSG_FAMEHALL_MISSION_INTRO, 0, 0);
                break;
            }
        }
            break;

        case VIEW_POSITION:
            if (wnd->pending_game_mode == 0) {
                this->MsgProc(VIS_MSG_SCROLL_VIEW, packet_2dwords->param1 - (this->view_tiles_x / 2), packet_2dwords->param2 - (this->view_tiles_y / 2));
                // client: 4164d8 — reselect the local player after the initial position
                if ((wnd->sessionMode == SESSION_SINGLEPLAYER || wnd->sessionMode == SESSION_CLIENT) && this->my_unit != nullptr) {
                    this->my_unit->SetSelected(1);
                    this->UpdateSelectionState();
                }
            }
            break;

        case ANNOUNCEMENT:
            wnd->vis_root->MsgProc(VIS_MSG_NETMAP_FIND_MAP, reinterpret_cast<uintptr_t>(packet_join->name), 0);
            break;

        case SERVER_SHUTDOWN:
            if (wnd->sessionMode == SESSION_SINGLEPLAYER) {
                if ((wnd->dialogsMask & DIALOG_MASK_INGAME) == 0) {
                    while (g_Director->net_local.ReceiveAnyPacket() != nullptr)
                    {}
                    g_Director->ll_driver.Close();
                    return 0;
                } else {
                    g_Director->ll_driver.Close();
                    if (pkt) {
                        delete pkt; // WAT!?
                    }
                    return 1;
                }
            }
            break;

        case KILL_STAT: {
            uint32_t kill_idx = packet_dword->value & 0xffff;
            if (kill_idx < this->kill_stats.size()) {
                this->kill_stats[kill_idx] = (packet_dword->value >> 16) & 0xff;
            }

            if (wnd->sessionMode != SESSION_LOCAL_BATTLE) {
                wnd->m_GameSession.SaveKillStats();
            }
            break;
        }

        case MISSION_RESULT:
            wnd->PostMessage(MAIN_MSG_SHOW_EVENT_DIALOG, 255, packet_2dwords->param1);
            break;

        case MISSION_COMPLETE:
            wnd->PostMessage(MAIN_MSG_FAMEHALL_MISSION_INTRO, 0, 0);
            break;

        case GAME_EVENT:
            wnd->PostMessage(MAIN_MSG_SHOW_EVENT_DIALOG, packet_2dwords->param1, 0);
            break;

        case ENTER_BUILDING:
            if (wnd->sessionMode == SESSION_SINGLEPLAYER) {
                wnd->inside_building = 1;
                wnd->PostMessage(0x45e, 0, 0);
            }
            break;

        case LEAVE_BUILDING:
            if (wnd->sessionMode == SESSION_SINGLEPLAYER) {
                if ((wnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
                    VisShop* shop = (VisShop*)wnd->vis_root->FindChild(1000);
                    if (shop != nullptr) {
                        shop->CloseShopDialog();
                        wnd->vis_root->RemoveChild(shop);
                    }
                }

                if ((wnd->dialogsMask & DIALOG_MASK_TAVERN) != 0) {
                    VisTav* tavern = (VisTav*)wnd->vis_root->FindChild(1100);
                    if (tavern != nullptr) {
                        tavern->CloseDialog();
                        wnd->vis_root->RemoveChild(tavern);
                    }
                }
                wnd->vis_root->MsgProc(VIS_MSG_CLOSE_SCREEN, 0, 0);
                wnd->inside_building = 0;
                wnd->PostMessage(MAIN_MSG_LEAVE_BUILDING, 0, 0);
            }
            break;

        case DIPLOMACY_STATE:
            // CRASH_fix_414994: guard against uninitialized my_main_unit and map_players OOB.
            if (this->my_main_unit == nullptr) {
                break;
            }
            for (int32_t i = 16; i < packet_terrain->count && i < IntSize(this->map_players); i++) {
                MapPlayerData* mp = this->map_players[i];
                if (mp && (mp->flags & 1) == 0 && i < IntSize(this->my_main_unit->diplomacy)) {
                    buf[0] = 0;

                    uint16_t& diplo = this->my_main_unit->diplomacy[i];

                    if ((diplo & DIPLO_SHARED_VISION) != 0 && (packet_terrain->buf[i] & DIPLO_SHARED_VISION) == 0) {
                        sprintf(buf, "%s %s %s", txt_patch.GetLine(0x48), mp->name, txt_patch.GetLine(0x49));
                    } else if ((diplo & DIPLO_SHARED_VISION) == 0 && (packet_terrain->buf[i] & DIPLO_SHARED_VISION) != 0) {
                        sprintf(buf, "%s %s %s", txt_patch.GetLine(0x46), mp->name, txt_patch.GetLine(0x47));
                    }

                    if (buf[0] != 0) {
                        this->msglog.Add(buf, clr_log_sblack, 3000);
                        g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                    }

                    buf[0] = 0;

                    if ((diplo & DIPLO_THEY_WAR) == 0 && (packet_terrain->buf[i] & DIPLO_THEY_WAR) != 0) {
                        sprintf(buf, "%s %s %s", TxtFile::AllLines[0x94], mp->name, TxtFile::AllLines[0x95]);
                    } else if ((diplo & DIPLO_THEY_WAR) != 0 && (packet_terrain->buf[i] & DIPLO_THEY_WAR) == 0) {
                        sprintf(buf, "%s %s %s", TxtFile::AllLines[0x92], mp->name, TxtFile::AllLines[0x93]);
                    }

                    if (buf[0] != 0) {
                        this->msglog.Add(buf, clr_log_sblack, 3000);
                        g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                    }

                    buf[0] = 0;

                    if ((diplo & DIPLO_THEY_ALLIED) == 0 && (packet_terrain->buf[i] & DIPLO_THEY_ALLIED) != 0) {
                        sprintf(buf, "%s %s %s", TxtFile::AllLines[0x8e], mp->name, TxtFile::AllLines[0x8f]);
                    } else if ((diplo & DIPLO_THEY_ALLIED) != 0 && (packet_terrain->buf[i] & DIPLO_THEY_ALLIED) == 0) {
                        sprintf(buf, "%s %s %s", TxtFile::AllLines[0x90], mp->name, TxtFile::AllLines[0x91]);
                    }

                    if (buf[0] != 0) {
                        this->msglog.Add(buf, clr_log_sblack, 3000);
                        g_SfxArray[sfx_id::notify_chime]->Play(g_SoundSettings.sfx_pos, 0, 0, 100, 0);
                    }
                }
            }

            this->my_main_unit->diplomacy.resize(packet_terrain->count);
            memcpy(this->my_main_unit->diplomacy.data(), packet_terrain->buf, packet_terrain->count * 2);
            VecSetAtGrow(this->my_main_unit->diplomacy, this->my_main_unit->index, DIPLO_THEY_ALLIED | DIPLO_VISION_SHARE | DIPLO_SHARED_VISION | DIPLO_ALLIANCE);
            wnd->SyncDiplomacyValues();
            break;

        case CREATURE_KNOWLEDGE: {
            uint8_t* stats = nullptr;
            int32_t stats_sz = 0;

            ReadKillStats(packet_data->data, packet_data->count, &stats, &stats_sz);
            if (stats != nullptr && stats_sz > 0) {
                size_t copy_sz = ((size_t)stats_sz < this->kill_stats.size()) ? (size_t)stats_sz : this->kill_stats.size();
                memcpy(this->kill_stats.data(), stats, copy_sz);
            }

            delete[] stats;

            if (wnd->sessionMode != SESSION_LOCAL_BATTLE) {
                wnd->m_GameSession.SaveKillStats();
            }
        }
            break;

        case PLAYER_QUESTS: {
            bool isnull = this->quest_map->GetQuestCount() == 0;

            this->quest_map->RemovePlayerQuests(0);

            uint32_t max_words = (packet_terrain->count <= 65536) ? packet_terrain->count : 65536;
            uint32_t quest_count = (max_words >= 1) ? packet_terrain->buf[0] : 0;
            uint32_t max_quests = (max_words >= 1) ? ((max_words - 1) / 0xF) : 0;
            if (quest_count > max_quests) {
                quest_count = max_quests;
            }
            uint16_t* dat = packet_terrain->buf + 1;
            bool has_progress = (quest_count > 0 && max_words >= 1 + quest_count * 0xF + quest_count * 2);
            const uint8_t* progress_ptr = reinterpret_cast<const uint8_t*>(packet_terrain->buf + 1 + quest_count * 0xF);

            for (uint32_t i = 0; i < quest_count; i++) {
                Quest* qwa = this->quest_map->CreateQuest(*dat);
                dat++;

                qwa->CopyFields((QuestData*)dat);
                dat = (uint16_t*)(((QuestData*)dat) + 1);

                if (has_progress) {
                    memcpy(&qwa->progress, progress_ptr + i * sizeof(uint32_t), sizeof(uint32_t));
                } else {
                    qwa->progress = Quest::PROGRESS_UNKNOWN;
                }

                this->quest_map->RegisterQuest(qwa);
            }

            if (isnull && this->quest_map->GetQuestCount() != 0) {
                wnd->PostMessage(MAIN_MSG_TOGGLE_QUEST_STATUS, 1, 0);
            } else if (this->FindChild(MAP_CHILD_QUEST_STATUS) != nullptr) {
                this->full_redraw_requested = 1;
            }
        }
            break;

        case INN_QUESTS:
            if ((wnd->dialogsMask & DIALOG_MASK_TAVERN) != 0) {
                VisTav* tavern = (VisTav*)wnd->vis_root->FindChild(1100);
                if (tavern) {
                    tavern->quest_map->RemovePlayerQuests(0);

                    uint32_t max_words = (packet_terrain->count <= 65536) ? packet_terrain->count : 65536;
                    uint32_t inn_quest_count = (max_words >= 1) ? packet_terrain->buf[0] : 0;
                    uint32_t max_inn_quests = (max_words >= 1) ? ((max_words - 1) / 0xF) : 0;
                    if (inn_quest_count > max_inn_quests) {
                        inn_quest_count = max_inn_quests;
                    }
                    uint16_t* dat = packet_terrain->buf + 1;
                    for (uint32_t i = 0; i < inn_quest_count; i++) {
                        Quest* qwa = tavern->quest_map->CreateQuest(*dat);
                        dat++;

                        qwa->CopyFields((QuestData*)dat);
                        dat = (uint16_t*)(((QuestData*)dat) + 1);

                        tavern->quest_map->RegisterQuest(qwa);
                    }
                }
            }
            break;

        case MAP_INFO: {
            const uint32_t expected_crc = packet_join->__as_dword;
            const std::string map_name(packet_join->name);
            const std::string downloaded_path = DownloadedMapLocalPath(map_name);

            // Prefer a downloaded override in maps\ (including maps\campaign_a2_<id>.alm
            // for modified coop-campaign missions that would otherwise be shadowed by
            // scenario.res) before falling back to the announced path as-is.
            std::string matched_path;
            if (!this->last_downloaded_map_path.empty() &&
                FsIsRegularFile(this->last_downloaded_map_path.c_str()) &&
                expected_crc == static_cast<uint32_t>(CalcFileChecksum(this->last_downloaded_map_path))) {
                matched_path = this->last_downloaded_map_path;
            } else if (!downloaded_path.empty() &&
                       FsIsRegularFile(downloaded_path.c_str()) &&
                       expected_crc == static_cast<uint32_t>(CalcFileChecksum(downloaded_path))) {
                matched_path = downloaded_path;
            } else if (expected_crc == static_cast<uint32_t>(CalcFileChecksum(map_name))) {
                matched_path = map_name;
            }

            if (!matched_path.empty()) {
                this->verified_map_path = matched_path;
                this->last_downloaded_map_path.clear();
                wnd->enter_ack_received = 1;
                wnd->input_locked = 0;
            } else {
                if (!this->last_downloaded_map_path.empty()) {
                    LogMessage(StrFormat(
                        "MAP_INFO checksum mismatch after download: map=\"%s\" expected=0x%08x downloaded=\"%s\" (crc=0x%08x) candidate=\"%s\" (crc=0x%08x) orig_crc=0x%08x",
                        map_name.c_str(),
                        expected_crc,
                        this->last_downloaded_map_path.c_str(),
                        static_cast<uint32_t>(CalcFileChecksum(this->last_downloaded_map_path)),
                        downloaded_path.c_str(),
                        static_cast<uint32_t>(CalcFileChecksum(downloaded_path)),
                        static_cast<uint32_t>(CalcFileChecksum(map_name))));
                }
                this->verified_map_path.clear();
                this->SendRequestFileChunk(0);
                wnd->input_locked = 1;
            }
            break;
        }

        case FILE_CHUNK: {
            char preamble_buf[sizeof(packet_file->preamble) + 1];
            memcpy(preamble_buf, packet_file->preamble, sizeof(packet_file->preamble));
            preamble_buf[sizeof(packet_file->preamble)] = '\0';
            std::string preamble_str(preamble_buf);
            std::string fname = preamble_str + ".tmp";
            // Tangar MAP_CFileOpen1/2 (client 40E0E3/40E0C9): both chunk-write
            // opens use the maps\-prefixed path.
            fname = TangarMapsPath(fname);
            DiskFile fl;

            try {
                if (packet_file->offset == 0) {
                    // GPU/CPU-паритет: экран "загрузка файла" через render-пайплайн
                    // (RenderScope(Gui)) — на GPU попадает в GUI-FBO, на CPU — в back surface.
                    {
                        Rect saved_clip;
                        GetClipRect(&saved_clip);
                        Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
                        SetClipRect(full_clip);
                        {
                            RenderScope scope(RenderLayer::Gui);
                            FillRectColorSimple(0, 0, g_ScreenSize.right, g_ScreenSize.bottom, 0);

                            std::string cstr = std::string(TxtFile::AllLines[0x16b]) + " " + preamble_str;
                            g_font1->DrawTxt(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2, cstr.c_str(), CGameFont::ALIGN_CENTER, clrsh_ShockingBlack);
                        }
                        SetClipRect(saved_clip);
                    }

                    if (wnd->has_focus != 0) {
                        FlushScreen();
                    }

                    FsCreateParentDirectories(fname);
                    if (!fl.Open(fname.c_str(), BinaryFile::kCreate | BinaryFile::kWrite)) {
                        LogMessage("FILE_CHUNK: failed to create \"" + fname + "\"");
                    }
                } else {
                    if (!fl.Open(fname.c_str(), BinaryFile::kWrite)) {
                        LogMessage("FILE_CHUNK: failed to open \"" + fname + "\"");
                    }
                }

                fl.Seek(packet_file->offset, 0);
                uint32_t chunk_len = (packet_file->count <= sizeof(packet_file->var_data)) ? packet_file->count : static_cast<uint32_t>(sizeof(packet_file->var_data));
                fl.Write(packet_file->var_data, chunk_len);
                fl.Close();

                // GPU/CPU-паритет: прогресс-бар загрузки через render-пайплайн.
                {
                    Rect saved_clip;
                    GetClipRect(&saved_clip);
                    Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
                    SetClipRect(full_clip);
                    {
                        RenderScope scope(RenderLayer::Gui);
                        FillRectColorSimple(0, g_ScreenSize.bottom / 2 + 20, g_ScreenSize.right, g_ScreenSize.bottom / 2 + 40, 0);

                        std::string progress_str;
                        int32_t pct = (packet_file->total_length > 0) ? (int32_t)(packet_file->offset + chunk_len) * 100 / (int32_t)packet_file->total_length : 100;
                        progress_str = StrFormat(TxtFile::AllLines[0x16c], pct);
                        g_font1->DrawTxt(g_ScreenSize.right / 2, g_ScreenSize.bottom / 2 + 20, progress_str.c_str(), CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack);
                    }
                    SetClipRect(saved_clip);
                }

                if (wnd->has_focus != 0) {
                    gfxFlushRect(Rect(0, g_ScreenSize.bottom / 2 + 20, g_ScreenSize.right, g_ScreenSize.bottom / 2 + 40));
                }

            }
            catch (const std::exception& e) {
                LogMessage(std::string("FILE_CHUNK: error writing \"") + fname + "\": " + e.what());
            }
            catch (...) {
                LogMessage(std::string("FILE_CHUNK: unknown error writing \"") + fname + "\"");
            }

            if (packet_file->offset + packet_file->count < packet_file->total_length) {
                this->SendRequestFileChunk(packet_file->offset + packet_file->count);
            } else {
                // Tangar MAP_loadFromServer (client 40E2BA): the finished
                // download replaces any old copy under maps\ (plain
                // DeleteFile + MoveFile, no exceptions).
                std::string final_name = TangarMapsPath(preamble_str);
                FsCreateParentDirectories(final_name);
                if (!FsReplaceFile(fname.c_str(), final_name.c_str())) {
                    LogMessage("FILE_CHUNK: failed to replace \"" + final_name + "\" from \"" + fname + "\"");
                }
                this->last_downloaded_map_path = final_name;

                this->SendRequestMapInfo();
            }
        }
            break;

        case LATENCY: {
            NetClientPeer* conn = g_Director->net_local.GetFirstClient();
            if (conn) {
                g_Director->ll_driver.SetLatency(conn->GetUid(), packet_dword->value);
            }
        }
            break;

        case TEAM_STATE: {
            // client: 41731d — bulk cursor/focus/hat state
            uint32_t* state = (uint32_t*)packet_data->data;
            this->hat_item_slot12 = *state++;
            this->hat_player_count = *state++;
            this->cursor_over_obj_last_index = *state++;
            this->last_focus_obj_index = *state++;
            this->hat_item_slot13 = *state++;
            this->hat_item_slot14 = *state++;
            for (int i = 0; i < 16; i++) {
                this->hat_cursor_slots[i] = *state++;
            }
        } break;

        case GAME_START:
            // client: 41780d — hat session join. Both exits return 1 (never reach the breakid check).
            if (wnd->net_session.internet_game != 0 && wnd->hat_settings.ishat != 0 && wnd->hat_settings.deathmatch != 0) {
                if (this->FindChild(MAP_CHILD_HAT_SESSION) == nullptr) {
                    AddChild(new VisHatSession(MAP_CHILD_HAT_SESSION, 10, 20, 274, 188));
                    this->full_redraw_requested = 1;
                    this->Redraw();
                }
            }
            this->CloseHatOverlays();
            while (g_Director->net_local.ReceiveAnyPacket() != nullptr)
            {
            }
            if (wnd->net_session.internet_game != 0 && wnd->hat_settings.ishat != 0 && wnd->hat_settings.deathmatch == 3) {
                // client: 417aa7-417b27
                HatPlayerListWindow* dlg = new HatPlayerListWindow(1, 0x14, 0, 0x26c, 0x1f4, &this->hat_name_list, 3);
                wnd->PopUpScreen(dlg);
                g_Director->ll_driver.Close();
                g_Director->net_local.ProcessConnections();
            }
            else {
                wnd->PostMessage(MAIN_MSG_SHOW_MISSION_END, packet_2dwords->param1, packet_2dwords->param2);
                g_Director->ll_driver.Close();
                g_Director->net_local.ProcessConnections();
            }
            return 1;
            break;

        case SERVER_LIST: {
            g_WwwServerList.clear();

            char* chpos = strstr((char*)packet_data->data, "CURRENTCOUNT");
            if (!chpos) {
                return 0;
            }

            chpos = strchr((char*)packet_data->data, '|');
            if (!chpos) {
                return 0;
            }

            chpos++;
            int32_t num = atoi(chpos);

            chpos = strchr((char*)packet_data->data, '\n');
            if (chpos != nullptr) {
                chpos = strchr(chpos + 1, '\n');
            }
            if (chpos != nullptr) {
                chpos = strchr(chpos + 1, '\n');
            }

            for (int i = 0; chpos != nullptr && i < num; i++) {
                while (*chpos != '\0' && isprint((unsigned char)*chpos) == 0) {
                    chpos++;
                }
                if (*chpos == '\0') {
                    break;
                }

                char bbuf[1024];
                char* outpos = bbuf;
                char* outend = bbuf + sizeof(bbuf) - 1;
                while ((unsigned char)*chpos >= 0x20) {
                    if (outpos < outend) {
                        *outpos = *chpos;
                        outpos++;
                    }
                    chpos++;
                }
                *outpos = 0;

                g_WwwServerList.push_back( std::string(bbuf) + '|');
            }

            while (g_Director->net_local.ReceiveAnyPacket() != nullptr)
            {}
            return 1;
        }
            break;

        case HAT_CHAR_LIST: {
            wnd->net_session.hat_id = *(int32_t*)packet_data->data;
            wnd->m_GameSession.hat_char_ids.clear();

            HatCharId* chars = (HatCharId*)(packet_data->data + 4);
            for (int i = 0; i < packet_data->count / 8; i++) {
                wnd->m_GameSession.hat_char_ids.push_back(chars[i]);
            }
        }
            break;

        case HAT_CHAR_DATA: {
            HatCharId* chr = (HatCharId*)packet_data->data;

            std::string fname;
            fname = StrFormat("%u%u.a2c", chr->id1, chr->id2);

            DiskFile fl;
            if (packet_data->count < 0x18) {
                if (fl.Open(fname.c_str(), BinaryFile::kRead)) {
                    FileSectionBasicInfo* basic;
                    FileSectionStats* stats;
                    uint8_t* kstat;
                    PacketUnitStateVec* equip;
                    PacketUnitStateVec* state;
                    uint8_t* a40;
                    uint32_t a40_sz;
                    int32_t res = ParsePlayerFile(&fl, &basic, &stats, &kstat, &equip, &state, &a40, &a40_sz);
                    fl.Close();
                    if (res == 0)
                        wnd->m_GameSession.pending_hat_downloads.push_back(*chr);
                } else {
                    wnd->m_GameSession.pending_hat_downloads.push_back(*chr);
                }
            }
            else if (fl.Open(fname.c_str(), BinaryFile::kCreate | BinaryFile::kWrite)) {
                fl.Write(packet_data->data + 8, packet_data->count - 8);
                fl.Close();
            }
            else
                g_GameStatusCode = SESSION_ERROR_HAT_CONNECTION_LOST;

            if (g_GameStatusCode != SESSION_ERROR_NONE) {
                while (g_Director->net_local.ReceiveAnyPacket() != nullptr) {
                }
                return 0;
            }
            break;
        }
            break;

        case HAT_TICKET:
            wnd->m_GameSession.hat_ticket.id1 = packet_2dwords->param1;
            wnd->m_GameSession.hat_ticket.id2 = packet_2dwords->param2;
            netlog::logf("HAT->C", "TICKET %08X/%08X", (unsigned)packet_2dwords->param1,
                         (unsigned)packet_2dwords->param2);

            while (g_Director->net_local.ReceiveAnyPacket() != nullptr)
            {}
            return 1;
            break;

        case HAT_SESSION_SETUP: {
            // client: 41697d — hat session setup (client packet payload base = pkt+0xe)
            uint8_t* p = (uint8_t*)packet_data->data;
            wnd->net_session.hat_id = *(int32_t*)(p + 0);
            wnd->m_GameSession.hat_ticket.id1 = *(int32_t*)(p + 4);
            wnd->m_GameSession.hat_ticket.id2 = *(int32_t*)(p + 8);
            wnd->m_GameSession.sessionKeyPart1 = *(int32_t*)(p + 0xc);
            wnd->m_GameSession.sessionKeyPart2 = *(int32_t*)(p + 0x10);
            wnd->net_session.connect_address = std::string((char*)p + 0x14, packet_data->count - 0x14);
            netlog::logf("HAT->C", "SESSION_SETUP hat_id=%d ticket=%08X/%08X keys=%08X/%08X addr=%s",
                         wnd->net_session.hat_id, (unsigned)wnd->m_GameSession.hat_ticket.id1,
                         (unsigned)wnd->m_GameSession.hat_ticket.id2,
                         (unsigned)wnd->m_GameSession.sessionKeyPart1,
                         (unsigned)wnd->m_GameSession.sessionKeyPart2,
                         wnd->net_session.connect_address.c_str());
        } break;

        case HAT_SESSION_FAIL:
            // client: 416948
            netlog::logf("HAT->C", "SESSION_FAIL");
            wnd->net_session.hat_id = -1;
            break;

        case HAT_ERROR:
            // client: 41695a
            netlog::logf("HAT->C", "HAT_ERROR code=%d", packet_dword->value);
            g_GameStatusCode = (SessionError)((packet_dword->value + 0x18) | SESSION_ERROR_FLAG);
            break;

#ifdef A2TANGAR_HAT
        case SERVER_ITEM_DEFS:
            ApplyServerItemDefs(packet_data->data, packet_data->count);
            break;
        case SERVER_PLAYER_PROGRESS:
            ApplyServerPlayerProgress(packet_data->data, packet_data->count);
            break;
#endif
        case SERVER_SCENARIO_STATE:
            if (ScenarioApplySyncPayload(packet_data->data, packet_data->count)) {
                if (MainWindow* mwnd = GetMainWindow()) {
                    mwnd->SyncCampaignMissionText();
                    if ((mwnd->dialogsMask & DIALOG_MASK_TAVERN) != 0) {
                        if (mwnd->vis_tav != nullptr) {
                            mwnd->vis_tav->SyncScenarioEntries();
                        }
                        if (mwnd->vis_tavkaarg != nullptr) {
                            mwnd->vis_tavkaarg->SyncScenarioEntries();
                        }
                        if (mwnd->vis_tavdruid != nullptr) {
                            mwnd->vis_tavdruid->SyncScenarioEntries();
                        }
                    }
                    if (mwnd->vis_msgbox != nullptr) {
                        mwnd->vis_msgbox->Redraw();
                    }
                }
            }
            break;
        }

        if (pkt->id == breakid) {
            return 1;
        }
    }
    return 1;
}

// 41b2a4 (client: 41cb2c)
void VisPlayingArea::SendChatPacket(const char* nam, int32_t token, int32_t playerid) {

    PacketJoin* join = &g_Director->packets.packet_join;
    join->id = CHAT;
    join->from_player_id = this->my_main_unit->index;
    join->to_player_id = 0;

    strcpy(join->name, nam);

    if (playerid == 0) {
        join->player_id = 0;
        join->token_id = CHAT_TYPE_REGULAR;
        join->color = 0;
        join->flags = 0;
    } else {
        join->__as_dword = this->map_players[playerid]->index;
    }

    join->__as_dword |= token << 8;

    if (g_Director->net_local.IsActive() == 0) {
        if (g_Director->net_main.IsActive() && g_Director->server) {
            g_Director->net_main.QueuePacketSend(join);
            g_Director->net_main.SendAllData();
        }
    } else {
        g_Director->net_local.QueuePacketSend(join);
    }
}

// 41a8cc (client: 41c158)
void VisPlayingArea::SendShopClose() {
    PacketWord* pkt = &g_Director->packets.packet_word;

    pkt->id = SHOP_CLOSE;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->value = this->GetMyUnit()->unit_id;

    g_Director->net_local.QueuePacketSend(pkt);

    GetMainWindow()->dialogsMask &= ~DIALOG_MASK_SHOP;
}

// 40d7f3 (client: 40d87a)
int32_t VisPlayingArea::SendEnterGameAndWait() {
    MainWindow* wnd = GetMainWindow();

    if (wnd->sessionMode == SESSION_SINGLEPLAYER && (wnd->net_session.internet_game == 0 || wnd->hat_settings.ishat == 0)) {
        g_Director->net_local.SendLatency(g_CmdLatency, 0);

        NetClientPeer* conn = g_Director->net_local.GetFirstClient();
        if (conn) {
            g_Director->ll_driver.SetLatency(conn->GetUid(), g_CmdLatency);
        }
    }

    PacketEnterGame *pkt = &g_Director->packets.packet_enter_game;

    pkt->id = ENTER_GAME;
    strcpy(pkt->text, wnd->m_GameSession.character_name);
    memcpy(&pkt->value1, &wnd->m_GameSession.sessionKeyPart1, 8);

    EnterGameParams enter_params;
    enter_params.cd_flag = static_cast<uint8_t>(g_IsCdPresent);
    enter_params.color_slot = static_cast<uint8_t>(wnd->m_GameSession.color);
    enter_params.min_level = static_cast<uint8_t>(wnd->m_GameSession.GetSkillTier1());
    enter_params.max_level = static_cast<uint8_t>(wnd->m_GameSession.GetSkillTier2());
    pkt->value3 = enter_params;
    pkt->to_player_id = 0;

    this->objects.clear();

    if (this->my_unit) {
        delete this->my_unit;
    }

    this->my_unit = nullptr;

    this->UpdateSelectionState();

    g_Director->net_local.QueuePacketSend(pkt);

    if (wnd->serverBootstrapEnabled != 0) {
        g_Director->server->PumpNetwork();
    }
    
    uint32_t stime = GetTicksMs();
    while (IntSize(map_players) < 2) {
        while (g_Director->net_local.GetClientsPktNum() == 0) {

            if (PumpOneAppEvent() == PumpEventResult::kQuit) {
                return 0;
            }

            if (g_CmdTimeout < GetTicksMs() - stime) {
                g_GameStatusCode = SESSION_ERROR_SERVER_NO_RESPONSE;
                return 0;
            }

            g_mousept.Update();
            PresentFrameIfDirty(false);
            g_Director->net_local.ProcessConnections();
        }

        if (this->ProcessPackets(SERVER_TICK) == 0) {
            return 0;
        }
    }
    return 1;
}

// 40d4e2 (client: 40d569)
int VisPlayingArea::ConnectAndJoinSession() {
    g_GameStatusCode = SESSION_ERROR_NONE;

    MainWindow* wnd = GetMainWindow();

    if (wnd->sessionMode == SESSION_CLIENT || wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        g_Director->net_main.SetLinkedHLDriver(&g_Director->net_local);
        g_Director->net_local.SetLinkedHLDriver(&g_Director->net_main);
        g_Director->net_main.ProcessConnections();
        g_Director->net_local.ProcessConnections();
    } else {
        CLlNetSession* session = nullptr;
        if (wnd->net_sessions.sessions) {
            session = wnd->net_sessions.sessions + wnd->net_sessions.selected_index;
        }
        
        if (g_Director->ll_driver.Connect(wnd->m_GameSession.character_name, session) == 0) {
            wnd->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, TxtFile::AllLines[0x9a], nullptr, 0));
            return 0;
        }
    }

    g_Director->net_local.ProcessConnections();

    if (this->SendEnterGameAndWait()) {
        return 1;
    }

    if ((g_GameStatusCode & 0xff) < 11) {
        wnd->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, TxtFile::AllLines[(g_GameStatusCode & 0xff) + 0xc0], nullptr, 0));
    } else {
        wnd->ModalScreen(new VisMessageBoxWithList(1, 64, 100, 380, 594, txt_patch.GetLine(g_GameStatusCode & 0xff), nullptr, 0));
    }
    return 0;
}

// 41cbb8 (client: 41e43c) - 0041cbb8
void VisPlayingArea::SendJoinMap() {
    MainWindow* wnd = GetMainWindow();

    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = JOIN_MAP;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param1_b0 = wnd->m_GameSession.body;
    pkt->param1_b1 = wnd->m_GameSession.reaction;
    pkt->param1_b2 = wnd->m_GameSession.mind;
    pkt->param1_b3 = wnd->m_GameSession.spirit;
    pkt->param2_b0 = wnd->m_GameSession.main_sphere;
    pkt->param2_b1 = wnd->m_GameSession.face | wnd->m_GameSession.type;
    pkt->param2_b2 = wnd->m_GameSession.color;

    g_Director->net_local.QueuePacketSend(pkt);
}

// 41cc78 (client: 41e4fc)
void VisPlayingArea::SendRequestUnitUpdateFile(const std::string& fname) {
    PacketData* pkt = &g_Director->packets.packet_data;

    pkt->id = REQUEST_UNIT_UPDATE;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->count = 0;

    DiskFile fl;
    if (fl.Open(fname.c_str(), BinaryFile::kRead)) {
        int32_t len = fl.GetLength();
        if (len < 0x8000) {
            fl.Read(pkt->data, len);
            pkt->count = len;
        }
        fl.Close();
    }

    g_Director->net_local.QueuePacketSend(pkt);
}

// 41d2da (client: 41eb5c)
void VisPlayingArea::ResetWorldState(int32_t arg) {
    this->my_unit = nullptr;
    this->verified_map_path.clear();
    this->last_downloaded_map_path.clear();
    g_ConnectedServerID = 0;
    ActiveCampaign().ResetClientState();
#ifdef A2TANGAR_HAT
    ClearServerItemDefs();
    ClearServerPlayerProgress();
#endif
    this->primary_selected_object = nullptr;
    this->selected_object_count = 0;
    this->selection_flags = SEL_NONE;
    this->hovered_unit = nullptr;
    this->hovered_unit_id = 0;
    this->order_mode = ORDER_MODE_NONE;
    MainWindow* wnd = GetMainWindow();
    if (wnd != nullptr && wnd->vis_invtype1 != nullptr) {
        wnd->vis_invtype1->BindUnitInventory(nullptr);
    }

    if (!this->objects.empty()) {
        auto it = this->objects.begin();
        while (it != this->objects.end()) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
            if (obj) {
                delete obj;
            }
        }

        this->objects.clear();
    }

    if (!this->projectiles.empty()) {
        auto it = this->projectiles.begin();
        while (it != this->projectiles.end()) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
            if (obj) {
                delete obj;
            }
        }

        this->projectiles.clear();
    }

    this->damage_labels.clear();

    if (arg == 0) {
        int32_t limit = (std::min)(17, IntSize(this->map_players));
        for (int32_t i = 1; i < limit; i++) {
            MapPlayerData* mp = this->map_players[i];
            if (mp && (mp->flags & 1) != 0) {
                delete mp;
                this->map_players[i] = nullptr;
            }
        }
    } else {
        for (int i = 1; i < IntSize(this->map_players); i++) {
            MapPlayerData* mp = this->map_players[i];
            if (mp) {
                delete mp;
            }
        }
        if (IntSize(this->map_players)) {
            this->map_players.resize(1);
        }
        this->my_main_unit = nullptr;
    }

    this->terrain_light_override_cells.clear();

    if (this->scenario) {
        delete this->scenario;
        this->scenario = nullptr;
    }

    while (g_Director->net_local.ReceiveAnyPacket())
    {}

    if (g_dsound_channels) {
        for (int i = 0; i < g_dsound_channel_num; i++) {
            g_dsound_channels[i].Clear();
        }
    }

    if (g_SfxArray[sfx_id::victory]) {
        g_SfxArray[sfx_id::victory]->Release();
    }

    if (g_SfxArray[sfx_id::defeat]) {
        g_SfxArray[sfx_id::defeat]->Release();
    }

    for (int i = 0; i < static_cast<int>(g_mapmusicinfos.size()); i++) {
        delete g_mapmusicinfos[i];
    }

    g_mapmusicinfos.clear();
}

// 41b4b0 (client: 41cd38)
int32_t VisPlayingArea::IsBookOpen() {
    MainWindow* wnd = GetMainWindow();
    if (wnd->dialogsMask & DIALOG_MASK_SHOP) {
        CVisualObject* shop = wnd->vis_root->FindChild(1000);
        return shop != nullptr && shop->FindChild(MAP_CHILD_SPELL_BOOK) != nullptr;
    }

    return this->FindChild(MAP_CHILD_SPELL_BOOK) != nullptr;
}

// 41b495 (client: 41cd1d)
int32_t VisPlayingArea::IsBagOpen() {
    return this->FindChild(MAP_CHILD_BAG) != nullptr;
}

// 41afcf (client: 41c857)
void VisPlayingArea::SendPlayerName(std::string str) {
    PacketJoin* pkt = &g_Director->packets.packet_join;
    pkt->id = REQUEST_SAVE_GAME;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    strcpy(pkt->name, str.c_str());

    g_Director->net_local.QueuePacketSend(pkt);
}

// 41a735 (client: 41bfc1)
void VisPlayingArea::SendDiplomacyState() {
    PacketTerrain* pkt = &g_Director->packets.packet_terrain;
    pkt->id = SET_DIPLOMACY;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    memcpy(pkt->buf, this->my_main_unit->diplomacy.data(), IntSize(this->my_main_unit->diplomacy) * 2);
    pkt->count = IntSize(this->my_main_unit->diplomacy);
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41c39c (client: 41dc24)
void VisPlayingArea::StopAmbientSounds() {
    this->ambient_view_x = -1;
    this->ambient_view_y = -1;
    SoundChannel* ch1 = g_SfxArray[sfx_id::water_loop]->FindPlayingChannel();
    SoundChannel* ch2 = g_SfxArray[sfx_id::fire_loop]->FindPlayingChannel();
    if (ch1) {
        ch1->Stop();
    }
    if (ch2) {
        ch2->Stop();
    }
}

// 41ce5a (client: 41e6de)
void VisPlayingArea::CleanupCompletedMissionMapState() {
    std::vector<uint32_t> arr;
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;

        if (dynamic_cast<const CUnit*>(obj) == nullptr) {
            arr.push_back(key);
        } else {
            CUnit* uni = (CUnit*)obj;
            if ((uni->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 && uni->hp >= -10 && uni->map_player == this->my_main_unit) {
                uni->death_state = 0;
                uni->action = ACTION_NONE;
                uni->action_segments = 0;
                uni->SetSelected(0);
            } else {
                arr.push_back(key);
            }
        }
    }

    this->my_unit->SetSelected(1);

    //Remove it here or while iteration
    for (int i = 0; i < IntSize(arr); i++) {
        delete this->objects[arr[i]];
        this->objects.erase(arr[i]);
    }
    arr.clear();

    for (auto it = this->projectiles.begin(); it != this->projectiles.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;

        delete obj;
        this->projectiles.erase(key);
    }

    this->damage_labels.clear();

    if (this->scenario) {
        delete this->scenario;
    }
    this->scenario = nullptr;

    while (IntSize(this->map_players) > 1) {
        MapPlayerData* mp = this->map_players[1];
        if (mp != nullptr && mp != this->my_main_unit) {
            delete mp;
        }
        VecRemoveAt(this->map_players, 1);
    }

    VecSetAtGrow(this->map_players, this->my_main_unit->index, this->my_main_unit);

    this->terrain_light_override_cells.clear();

    while (g_Director->net_local.ReceiveAnyPacket() != nullptr)
    {}

    if (g_dsound_channels) {
        for (int i = 0; i < g_dsound_channel_num; i++) {
            g_dsound_channels[i].Clear();
        }
    }

    if (g_SfxArray[sfx_id::victory]) {
        g_SfxArray[sfx_id::victory]->Release();
    }

    if (g_SfxArray[sfx_id::defeat]) {
        g_SfxArray[sfx_id::defeat]->Release();
    }

    this->UpdateSelectionState();

    for (int i = 0; i < static_cast<int>(g_mapmusicinfos.size()); i++) {
        delete g_mapmusicinfos[i];
    }
    g_mapmusicinfos.clear();
}

// 416cf7 (client: 41850e)
void VisPlayingArea::UpdateSelectionState() {

    MainWindow* mwnd = GetMainWindow();
    this->selected_object_count = 0;
    this->primary_selected_object = nullptr;
    this->selection_flags = SEL_NONE;
    this->selected_available_spell_mask = 0;
    this->active_spell_effect_mask = 0;
    this->selected_active_spell_mask = 0;

    for (int i = 0; i < 24; i++) {
        this->spell_damage_min[i] = 0;
        this->spell_damage_max[i] = 0;
        this->spell_range_min[i] = 0xffff;
        this->spell_range_max[i] = 0;
        this->spell_mana_cost1[i] = 0xffff;
        this->spell_mana_cost2[i] = 0;
        this->spell_power_min[i] = 0xffff;
        this->spell_power_max[i] = 0;
        this->spell_val1_min[i] = 0xffff;
        this->spell_val1_max[i] = -0xffff;
        this->spell_val2_min[i] = 0xffff;
        this->spell_val2_max[i] = 0;
        this->spell_val3_min[i] = 0xffff;
        this->spell_val3_max[i] = -0xffff;
        this->spell_val4_min[i] = 0xffff;
        this->spell_val4_max[i] = 0;
        this->spell_val5_min[i] = 0xffff;
        this->spell_val5_max[i] = 0;
        this->spell_val6_min[i] = 0xffff;
        this->spell_val6_max[i] = 0;
        this->spell_val7_min[i] = 0xffff;
        this->spell_val7_max[i] = 0;
    }

    bool firstsel = false;

    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;

        if (obj->IsSelected() == 0) {
            continue;

        // if selected
        }
        this->selected_object_count++;
        this->selected_available_spell_mask |= obj->availableSpellMask;
        if (obj->active_spell != 0 && obj->active_spell < SPELL_ID_TO_BOOK_MASK.size()) {
            this->selected_active_spell_mask |= SPELL_ID_TO_BOOK_MASK[obj->active_spell];
        }

        if (!firstsel) {
            this->primary_selected_object = obj;
            firstsel = true;
        }

        if (mwnd->dialogsMask == DIALOG_MASK_INGAME || (mwnd->dialogsMask & DIALOG_MASK_SHOP) != 0) {
            if (typeid(*obj) == typeid(CUnit)) {
                CUnit* unit = (CUnit*)obj;

                this->selection_flags |= SEL_GROUND_UNIT;

                if ((unit->typeId == unit_type::npc_mage || unit->typeId == unit_type::npc_druid) && unit->availableSpellMask != 0) {
                    this->selection_flags |= SEL_NPC_CASTER;
                    this->UpdateSpellModifiers(unit);
                }

                if (unit->unitFlags & UNIT_FLAG_PLAYER_CLASS) {
                    this->selection_flags |= SEL_HERO;
                }

                this->UpdateSpellEffects(unit);
            } else if (typeid(*obj) == typeid(CAirUnit)) {
                this->selection_flags |= SEL_AIR_UNIT;
            } else if (typeid(*obj) == typeid(CStructure)) {
                this->selection_flags |= SEL_STRUCTURE;
            }
        }
        else {
            this->selection_flags = SEL_HERO;
        }
    }

    if (this->selected_object_count > 0 && this->primary_selected_object->map_player != this->my_main_unit) {
        this->selection_flags |= SEL_FOREIGN;
    }
    
    if (this->selected_object_count == 0 || (this->selection_flags & SEL_NON_CONTROLLABLE) != 0) {
        mwnd->vis_right_panel->MsgProc(VIS_MSG_ORDERS_DISABLE, 0, 0);
    } else {
        mwnd->vis_right_panel->MsgProc(VIS_MSG_ORDERS_ENABLE, this->AvailableOrderMask(), 0);
    }

    mwnd->vis_charinfo->MsgProc(VIS_MSG_STATUS_REFRESH, 0, 0);
    mwnd->vis_sidestatus->MsgProc(VIS_MSG_STATUS_REFRESH, 0, 0);
    if (this->selected_object_count == 1 && (this->selection_flags & SEL_HERO) != 0) {
        mwnd->vis_invtype1->BindUnitInventory(this->primary_selected_object);
    } else {
        mwnd->vis_invtype1->BindUnitInventory(nullptr);
    }

}

// split from 416cf7 (client: 41850e)
void VisPlayingArea::UpdateSpellEffects(CUnit* unit) {
    for (TokenEntry* t : unit->tokenEntries) {
        if (!t || t->GetType() != TokenEntry::TYPE_SPELL) {
            continue;
        }

        uint32_t cast_spell = t->GetCastSpellId();
        if (cast_spell == 0 || cast_spell >= SPELL_ID_TO_BOOK_MASK.size()) {
            continue;
        }

        unit->activeSpellEffectMask |= SPELL_ID_TO_BOOK_MASK[cast_spell];
        this->active_spell_effect_mask |= SPELL_ID_TO_BOOK_MASK[cast_spell];
    }
}

// split from 416cf7 (client: 41850e)
void VisPlayingArea::UpdateSpellModifiers(CUnit* unit) {
    for (int i = 0; i < 24; i++) {
        if ((unit->availableSpellMask & (1 << i)) == 0) {
            continue;
        }

        Spell s(BOOK_POS_TO_SPELL_ID[i + 1]);

        const uint8_t spellbase = unit->skill_levels[s.spell_info->Values()[0].sphere - 1];
        int32_t v = (spellbase - 30) + unit->mind;
        if (v < 0) {
            v = 0;
        }
        if (v >= 256) {
            v = 255;
        }

        s.SetPower(v);

        this->spell_damage_min[i] += s.damage_min;
        this->spell_damage_max[i] += s.damage_min + s.damage_spread;
        this->spell_mana_cost1[i] = s.mana_cost;
        this->spell_mana_cost2[i] = s.mana_cost;

        if (this->spell_range_min[i] > s.max_range) {
            this->spell_range_min[i] = s.max_range;
        }

        if (this->spell_range_max[i] < s.max_range) {
            this->spell_range_max[i] = s.max_range;
        }

        if (this->spell_power_min[i] > s.spell_power) {
            this->spell_power_min[i] = s.spell_power;
        }
        
        if (this->spell_power_max[i] < s.spell_power) {
            this->spell_power_max[i] = s.spell_power;
        }
        
        if (BOOK_POS_TO_SPELL_ID[i + 1] == 0x12) { // STONE_CURSE
            this->spell_power_min[i] = 0;
        }

        const uint8_t spd = s.GetSpeed(v);
        if (spd != 0) {
            if (this->spell_val1_min[i] > spd) {
                this->spell_val1_min[i] = spd;
            }
            if (this->spell_val1_max[i] < spd) {
                this->spell_val1_max[i] = spd;
            }
        }

        const uint8_t res = s.GetResistance(v);
        if (this->spell_val2_min[i] > res) {
            this->spell_val2_min[i] = res;
        }
        if (this->spell_val2_max[i] < res) {
            this->spell_val2_max[i] = res;
        }

        const int16_t sigh = s.GetSight(v);
        if (sigh != 0) {
            if (this->spell_val3_min[i] > sigh) {
                this->spell_val3_min[i] = sigh;
            }
            if (this->spell_val3_max[i] < sigh) {
                this->spell_val3_max[i] = sigh;
            }
        }

        const uint8_t mxprob = s.GetMaximumDamageProbability(v);
        if (this->spell_val4_min[i] > mxprob) {
            this->spell_val4_min[i] = mxprob;
        }
        if (this->spell_val4_max[i] < mxprob) {
            this->spell_val4_max[i] = mxprob;
        }

        const uint8_t mnprob = s.GetMinimumDamageProbability(v);
        if (this->spell_val5_min[i] > mnprob) {
            this->spell_val5_min[i] = mnprob;
        }
        if (this->spell_val5_max[i] < mnprob) {
            this->spell_val5_max[i] = mnprob;
        }

        const uint8_t rs = s.GetRays(v);
        if (this->spell_val6_min[i] > rs) {
            this->spell_val6_min[i] = rs;
        }
        if (this->spell_val6_max[i] < rs) {
            this->spell_val6_max[i] = rs;
        }

        const uint8_t bn5 = s.GetShieldAbsorb(v);
        if (this->spell_val7_min[i] > bn5) {
            this->spell_val7_min[i] = bn5;
        }
        if (this->spell_val7_max[i] < bn5) {
            this->spell_val7_max[i] = bn5;
        }
    }
}

// 417af6 (client: 4192c7)
uint32_t VisPlayingArea::AvailableOrderMask() const {
    if ((this->selection_flags & SEL_FOREIGN) == 0) {
        if (this->selected_available_spell_mask != 0 || this->active_spell_effect_mask != 0) {
            return 0xff; // ~0
        }

        return 0xef;  // ~(0x10)
    }

    return 0;
}

// 41cad0 (client: 41e354)
void VisPlayingArea::SendGameMode(int32_t m) {
    Packet2Dwords *pkt = &g_Director->packets.packet_2dwords;
    pkt->id = JOIN_MISSION;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param1 = m;
    
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41aaaa (client: 41c336)
void VisPlayingArea::SendWimpyMode(int32_t wim) {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = SET_PARAMETER;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param1 = set_param_op::wimpy_mode;
    pkt->param2 = wim;

    g_Director->net_local.QueuePacketSend(pkt);
}

// 41abd2 (client: 41c45e)
void VisPlayingArea::SendFormationMode(int32_t form) {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = SET_PARAMETER;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param1 = set_param_op::formation;
    pkt->param2 = form;

    g_Director->net_local.QueuePacketSend(pkt);
}

// 41ab74 (client: 41c400)
void VisPlayingArea::SendAutoCastSetting(int32_t unused) {
    (void)unused;
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = SET_PARAMETER;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param1 = set_param_op::autobuff;
    pkt->param2 = g_settings.AutoCasting;

    g_Director->net_local.QueuePacketSend(pkt);
}

// 41b6e0 (client: 41cf68)
void VisPlayingArea::RecalcVisibleMapHeight() {
    MainWindow* mwnd = GetMainWindow();

    int32_t btm = this->rect.bottom;
    CVisualObject* obj2 = this->FindChild(MAP_CHILD_BAG);
    CVisualObject* obj3 = this->FindChild(MAP_CHILD_SPELL_BOOK);

    if (obj2) {
        btm = obj2->GetRect().top + 2;
    }

    if (obj3) {
        btm = obj3->GetRect().top + 2;
    }

    btm = ((btm - 1) & (~0x1f)) + 0x20;
    this->view_tiles_y = btm / 32;
    
    int32_t min_y = this->ScrollMinY();
    int32_t max_y = (std::max)(min_y, this->ScrollMaxY());
    if (this->view_y > max_y) {
        this->view_y = max_y;
    }
    if (this->view_y < min_y) {
        this->view_y = min_y;
    }
    if (this->view_y + this->scroll_dy > max_y) {
        this->scroll_dy = max_y - this->view_y;
    }
    if (this->view_y + this->scroll_dy < min_y) {
        this->scroll_dy = min_y - this->view_y;
    }

    if (CVisualObject::FindChild(MAP_CHILD_CHAT_LINE)) {
        mwnd->vis_1200->RepositionAboveDialogs();
    }

    this->force_full_redraw = 1;
}

// 41b636 (client: 41cebe)
void VisPlayingArea::CloseSpellBook() {
    MainWindow* mwnd = GetMainWindow();

    if ((mwnd->dialogsMask & DIALOG_MASK_SHOP) == 0) {
        this->RemoveChild(mwnd->vis_spellbook);
    } else {
        CVisualObject* shop = mwnd->vis_root->FindChild(1000);
        if (shop != nullptr) {
            shop->RemoveChild(mwnd->vis_spellbook);
        }
    }

    g_SfxArray[sfx_id::bag_toggle]->Play(g_SoundSettings.sfx_pos, 0, 0, 220, 0);

    mwnd->vis_right_panel->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);

    this->RecalcVisibleMapHeight();
}

// 41b509 (client: 41cd91)
void VisPlayingArea::OpenSpellBook() {

    MainWindow* mwnd = GetMainWindow();

    if (this->IsBagOpen() == 0) {
        mwnd->vis_spellbook->SetRect(0, this->rect.bottom - 85, this->rect.right, this->rect.bottom);
    } else {
        mwnd->vis_spellbook->SetRect(0, this->rect.bottom - 175, this->rect.right, this->rect.bottom - 90);
    }

    if ((mwnd->dialogsMask & DIALOG_MASK_SHOP) == 0) {
        this->AddChild(mwnd->vis_spellbook);
    } else {
        mwnd->vis_spellbook->SetRect(0, 305, 480, 390);
        CVisualObject* shop = mwnd->vis_root->FindChild(1000);
        if (shop != nullptr) {
            shop->AddChild(mwnd->vis_spellbook);
        }
    }

    g_SfxArray[sfx_id::bag_toggle]->Play(g_SoundSettings.sfx_pos, 0, 0, 220, 0);

    mwnd->vis_right_panel->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);

    this->RecalcVisibleMapHeight();
}

// 41b40e (client: 41cc96)
void VisPlayingArea::CloseBag() {
    MainWindow* mwnd = GetMainWindow();

    if (this->IsBookOpen()) {
        mwnd->vis_spellbook->SetRect(0, this->rect.bottom - 85, this->rect.right, this->rect.bottom);
    }

    this->RemoveChild(mwnd->vis_invtype1);

    g_SfxArray[sfx_id::bag_toggle]->Play(g_SoundSettings.sfx_pos, 0, 0, 220, 0);

    this->RecalcVisibleMapHeight();
}

// 41b381 (client: 41cc09)
void VisPlayingArea::OpenBag() {
    MainWindow* mwnd = GetMainWindow();

    if (this->IsBookOpen()) {
        mwnd->vis_spellbook->SetRect(0, this->rect.bottom - 175, this->rect.right, this->rect.bottom - 90);
    }
    
    this->AddChild(mwnd->vis_invtype1);

    g_SfxArray[sfx_id::bag_toggle]->Play(g_SoundSettings.sfx_pos, 0, 0, 220, 0);
    this->RecalcVisibleMapHeight();
}

// 41b10f (client: 41c997)
void VisPlayingArea::SendRequestUnitsResend() {
    Packet* pkt = &g_Director->packets.packet;
    pkt->id = REQUEST_UNITS_RESEND;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41b064 (client: 41c8ec)
void VisPlayingArea::SendCheatShop(int32_t arg1, int32_t arg2) {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = CHEAT_SHOP;
    pkt->param1 = arg1;
    pkt->param2 = arg2;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41b0be (client: 41c946)
void VisPlayingArea::SendAdjustPlayerGoldAction(int32_t goldDelta) const {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = CHEAT_MONEY;
    pkt->param1 = goldDelta;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 403f4f (client: 403ff6)
void VisPlayingArea::ScrollMapX(int32_t dx) {
    this->scroll_dx += dx;
    int32_t min_x = this->ScrollMinX();
    int32_t max_x = (std::max)(min_x, this->ScrollMaxX());
    if (this->scroll_dx + this->view_x < min_x) {
        this->scroll_dx = min_x - this->view_x;
    }

    if (this->scroll_dx + this->view_x > max_x) {
        this->scroll_dx = max_x - this->view_x;
    }
}

// 403fc5 (client: 40406c)
void VisPlayingArea::ScrollMapY(int32_t dy) {
    this->scroll_dy += dy;
    int32_t min_y = this->ScrollMinY();
    int32_t max_y = (std::max)(min_y, this->ScrollMaxY());
    if (this->scroll_dy + this->view_y < min_y) {
        this->scroll_dy = min_y - this->view_y;
    }

    if (this->scroll_dy + this->view_y > max_y) {
        this->scroll_dy = max_y - this->view_y;
    }
}

// 41a856 (client: 41c0e2)
void VisPlayingArea::OnOpenShopDialog() {
    PacketWord* pkt = &g_Director->packets.packet_word;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->id = ENTER_SHOP;
    pkt->value = this->GetMyUnit()->unit_id;
    g_Director->net_local.QueuePacketSend(pkt);

    GetMainWindow()->dialogsMask |= DIALOG_MASK_SHOP;
}

// 41adbb (client: 41c647)
void VisPlayingArea::NetOnOpenInnDialog() {
    PacketWord* pkt = &g_Director->packets.packet_word;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->id = ENTER_INN;
    pkt->value = this->GetMyUnit()->unit_id;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41f830 (client: 420c60)
CUnit* VisPlayingArea::GetMyUnit() {
    return this->my_unit;
}

// 41f6d0 (client: 420990)
void VisPlayingArea::CycleFormation() {
    this->formation = (this->formation + 1) % 3;
    this->SendFormationMode(this->formation);
}

// 41f720 (client: 4209e0)
void VisPlayingArea::CycleWimpyMode() {
    this->wimpy = (this->wimpy + 1) % 3;
    this->SendWimpyMode(this->wimpy);
}

// 41f770 (client: 420a30)
void VisPlayingArea::ToggleShowHp() {
    this->show_hp = this->show_hp == 0;
}

// 41f7b0 (client: 420a70)
void VisPlayingArea::ToggleFlyingHp() {
    this->flying_hp = this->flying_hp == 0;
}

// 41f7f0 (client: 420ab0)
int32_t VisPlayingArea::GetWimpyMode() {
    return this->wimpy;
}

// 41f810 (client: 420ad0)
int32_t VisPlayingArea::GetFormation() {
    return this->formation;
}

// 416983 (client: 41819a)
void VisPlayingArea::SelectControlGroup(int32_t digit) {
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsInControlGroup(digit)) {
            obj->SetSelected(1);
        } else if (g_kbShiftState == 0) {
            obj->SetSelected(0);
        }
    }
    this->UpdateSelectionState();
}

// 416a02 (client: 418219)
void VisPlayingArea::AssignControlGroup(int32_t digit) {
    if (this->selection_flags & SEL_FOREIGN) {
        return;
    }
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsInControlGroup(digit)) {
            obj->RemoveControlGroup(digit);
        }
        if (obj->IsSelected() && obj->map_player == this->my_main_unit) {
            obj->SetControlGroup(digit);
        }
    }
    this->UpdateSelectionState();
}

// 416aa6 (client: 4182bd)
void VisPlayingArea::AddToControlGroup(int32_t digit) {
    if (this->selection_flags & SEL_FOREIGN) {
        return;
    }
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsInControlGroup(digit)) {
            obj->RemoveControlGroup(digit);
        }
        if (obj->IsSelected() && obj->map_player == this->my_main_unit) {
            obj->AddControlGroup(digit);
        }
    }
    this->UpdateSelectionState();
}

// 416b4a (client: 418361)
void VisPlayingArea::SelectControlGroupAndCenter(int32_t digit) {
    int32_t sum_x = 0;
    int32_t sum_y = 0;
    int32_t count = 0;
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsInControlGroup(digit)) {
            obj->SetSelected(1);
            count++;
            sum_x += obj->x_pos >> 8;
            sum_y += obj->y_pos >> 8;
        } else {
            obj->SetSelected(0);
        }
    }
    this->UpdateSelectionState();
    if (count > 0) {
        int32_t avg_x = sum_x / count;
        int32_t avg_y = sum_y / count;
        this->MsgProc(VIS_MSG_SCROLL_VIEW, avg_x - this->view_tiles_x / 2, avg_y - this->view_tiles_y / 2);
    }
}

// 416c4c (client: 418463)
void VisPlayingArea::SelectAllOwnUnits() {
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (dynamic_cast<const CUnit*>(obj) != nullptr && obj->map_player == this->my_main_unit &&
            ((CUnit*)obj)->death_state <= 1 && !(((CUnit*)obj)->unitFlags & UNIT_FLAG_HIDDEN)) {
            obj->SetSelected(1);
        } else {
            obj->SetSelected(0);
        }
    }
    this->UpdateSelectionState();
}

// 4168bd (client: 4180d4)
void VisPlayingArea::CancelOrderMode() {
    MainWindow* wnd = GetMainWindow();
    if (this->order_mode != ORDER_MODE_NONE) {
        if (this->order_mode == ORDER_MODE_CAST && this->IsBookOpen()) {
            this->CloseSpellBook();
        }
        wnd->vis_spellbook->ClearSpellSelection();
        this->order_mode = ORDER_MODE_NONE;
        wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
    } else {
        for (auto it = this->objects.begin(); it != this->objects.end(); ) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
            obj->SetSelected(0);
        }
        this->UpdateSelectionState();
    }
}

// 4167f7 (client: 41800e)
void VisPlayingArea::ScrollViewTo(int32_t wparam, int32_t lparam) {
    if (this->scenario == nullptr) {
        return;
    }
    int32_t min_x = this->ScrollMinX();
    int32_t max_x = (std::max)(min_x, this->ScrollMaxX());
    int32_t min_y = this->ScrollMinY();
    int32_t max_y = (std::max)(min_y, this->ScrollMaxY());
    if (wparam < min_x) {
        wparam = min_x;
    }
    if (lparam < min_y) {
        lparam = min_y;
    }
    if (wparam > max_x) {
        wparam = max_x;
    }
    if (lparam > max_y) {
        lparam = max_y;
    }
    this->scroll_dx = wparam - this->view_x;
    this->scroll_dy = lparam - this->view_y;
    MainWindow* wnd = GetMainWindow();
    wnd->vis_minimap->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
}

// 403f08 (client: 403faf)
void VisPlayingArea::SetScenario(Scenario* scen) {
    this->scenario = scen;
    this->map_width = this->scenario->GetWidth();
    this->map_height = this->scenario->GetHeight();
    int32_t min_x = this->ScrollMinX();
    int32_t max_x = (std::max)(min_x, this->ScrollMaxX());
    int32_t min_y = this->ScrollMinY();
    int32_t max_y = (std::max)(min_y, this->ScrollMaxY());
    if (this->view_x < min_x) {
        this->view_x = min_x;
    }
    if (this->view_x > max_x) {
        this->view_x = max_x;
    }
    if (this->view_y < min_y) {
        this->view_y = min_y;
    }
    if (this->view_y > max_y) {
        this->view_y = max_y;
    }
    this->scroll_dx = 0;
    this->scroll_dy = 0;
}

// 418f93 (client: 41a74e)
void VisPlayingArea::SetOrderMode(int32_t arg) {
    MainWindow* wnd = GetMainWindow();
    uint32_t avail = this->AvailableOrderMask();
    int32_t mode = arg;
    if (arg == ORDER_MODE_SHORTCUT_CAST) {
        mode = ORDER_MODE_CAST;
    }
    if (arg == ORDER_MODE_SCROLL_CAST) {
        mode = ORDER_MODE_CAST;
    }
    if (this->order_mode == ORDER_MODE_CAST && mode != ORDER_MODE_CAST && this->IsBookOpen()) {
        this->CloseSpellBook();
        wnd->vis_spellbook->ClearSpellSelection();
    }
    if ((avail & (1 << (mode - 1))) != 0 || arg == ORDER_MODE_SCROLL_CAST) {
        this->order_mode = mode;
        wnd->vis_ordertoolbar->MsgProc(VIS_MSG_TOOLBAR_ORDER_SELECT, mode - 1, 0);
        switch (arg) {
        case ORDER_MODE_GUARD:
            this->SendGroupGuard();
            this->order_mode = ORDER_MODE_NONE;
            wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
            break;
        case ORDER_MODE_AGGRESSIVE:
            this->SendGroupAggressive();
            this->order_mode = ORDER_MODE_NONE;
            wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
            break;
        case ORDER_MODE_RETREAT:
            this->SendGroupGoHome();
            this->order_mode = ORDER_MODE_NONE;
            wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
            break;
        case ORDER_MODE_CAST:
            if (!this->IsBookOpen()) {
                this->OpenSpellBook();
            }
            break;
        }
    }
}

// 419154 (client: 41a90f)
void VisPlayingArea::SendGroupMove(uint16_t x, uint16_t y) {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_MOVE;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->x = x;
    int32_t tile_y = this->ScreenToTileRow(g_mousept.pos.x, g_mousept.pos.y) + this->view_y;
    pkt->y = tile_y;
    pkt->y_high = tile_y >> 8;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr && unit->last_action != ACTION_MOVE) {
        unit->PlayMoveVoice();
    }
}

// 419246 (client: 41a9ff)
void VisPlayingArea::SendGroupAttack(uint16_t id) {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_ATTACK;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param = id;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayAttackVoice();
    }
}

// 41930d (client: 41aac4)
void VisPlayingArea::SendGroupAttackMove(uint16_t x, uint16_t y) {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_ATTACK_MOVE;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->x = x;
    pkt->y = y;
    pkt->y_high = y >> 8;
    pkt->to_player_id = 0;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr && unit->last_action != ACTION_MOVE) {
        unit->PlaySwarmVoice();
    }
}

// 4193e8 (client: 41ab9d)
void VisPlayingArea::SendGroupGuard() {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_GUARD;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayDefendVoice();
    }
}

// 4194a2 (client: 41ac55)
void VisPlayingArea::SendGroupAggressive() {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_AGGRESSIVE;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayDefendVoice();
    }
}

// 41955c (client: 41ad0d)
void VisPlayingArea::SendGroupAttackTarget(uint16_t id) {
    auto it = this->objects.begin();
    CGameObject* obj;
    if (!MapLookup(this->objects, id, obj) || dynamic_cast<const CUnit*>(obj) == nullptr) {
        return;
    }
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_ATTACK_TARGET;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param = id;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayDefendVoice();
    }
}

// 41965d (client: 41ae0a)
void VisPlayingArea::SendGroupPatrol(uint16_t x, uint16_t y) {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_PATROL;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->x = x;
    pkt->y = y;
    pkt->y_high = y >> 8;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayMoveVoice();
    }
}

namespace {

void SendGroupCastCommon(VisPlayingArea* self, PacketGroupOrder* pkt, uint8_t group_pkt_id, uint8_t scroll_pkt_id, int32_t spell) {
    MainWindow* wnd = GetMainWindow();
    if (wnd->vis_spellbook->IsSpellAvailable(spell - 1) != 0 && wnd->vis_spellbook->spell == -1) {
        pkt->id = group_pkt_id;
        pkt->slot = spell;
        for (auto it = self->objects.begin(); it != self->objects.end(); ++it) {
            CGameObject* obj = it->second;
            if (obj->IsSelected() && (obj->availableSpellMask & (1 << (spell - 1))) != 0) {
                pkt->AppendWord(obj->unit_id);
            }
        }
        g_Director->net_local.QueuePacketSend(pkt);
    }

    auto consume_scroll = [](CGameObject* obj, uint16_t slot) {
        TokenEntry* entry = obj->tokenEntries[slot];
        if (entry != nullptr) {
            if (entry->count == 1) {
                VecRemoveAt(obj->tokenEntries, slot);
                delete entry;
            } else {
                entry->count--;
            }
        }
    };

    if (wnd->vis_spellbook->spell >= 0 && self->selected_object_count == 1 && self->primary_selected_object != nullptr) {
        uint16_t slot = wnd->vis_spellbook->spell;
        if (slot < IntSize(self->primary_selected_object->tokenEntries)) {
            pkt->id = scroll_pkt_id;
            pkt->count = 0;
            pkt->AppendWord(self->primary_selected_object->unit_id);
            pkt->slot = slot;
            pkt->slot_high = slot >> 8;
            g_Director->net_local.QueuePacketSend(pkt);
            consume_scroll(self->primary_selected_object, slot);
        }
        wnd->vis_spellbook->spell = -1;
        wnd->vis_spellbook->selected = -1;
    } else if (wnd->vis_spellbook->IsSpellEffectActive(spell - 1) != 0) {
        for (auto it = self->objects.begin(); it != self->objects.end(); ++it) {
            CGameObject* obj = it->second;
            if (!obj->IsSelected() || (obj->activeSpellEffectMask & (1 << (spell - 1))) == 0) {
                continue;
            }
            pkt->count = 0;
            pkt->AppendWord(obj->unit_id);
            uint16_t slot = 0xFFFF;
            if (wnd->vis_spellbook->spell >= 0) {
                slot = wnd->vis_spellbook->spell;
            } else {
                for (int32_t i = 0; i < IntSize(obj->tokenEntries); i++) {
                    TokenEntry* entry = obj->tokenEntries[i];
                    if (entry != nullptr && (entry->flg & 0x10) != 0 && entry->GetCastSpellId() == BOOK_POS_TO_SPELL_ID[spell]) {
                        slot = i;
                        break;
                    }
                }
            }
            pkt->slot = slot;
            pkt->slot_high = slot >> 8;
            if (slot == 0xFFFF || slot >= IntSize(obj->tokenEntries)) {
                continue;
            }
            pkt->id = scroll_pkt_id;
            g_Director->net_local.QueuePacketSend(pkt);
            consume_scroll(obj, slot);
            wnd->vis_spellbook->spell = -1;
            wnd->vis_spellbook->selected = -1;
        }
    }
    self->UpdateSelectionState();
}

} // namespace

// 41972f (client: 41aeda)
void VisPlayingArea::SendGroupCastAtPosition(uint16_t x, uint16_t y, int32_t spell) {
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_CAST_POS;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->x = x;
    pkt->y = y;
    pkt->y_high = y >> 8;
    pkt->count = 0;
    SendGroupCastCommon(this, pkt, GROUP_CAST_POS, SCROLL_CAST_POS, spell);
}

// 419ba1 (client: 41b346)
void VisPlayingArea::SendGroupCastAtUnit(uint16_t id, int32_t spell) {
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param = id;
    pkt->count = 0;
    SendGroupCastCommon(this, pkt, GROUP_CAST_UNIT, SCROLL_CAST_UNIT, spell);
}

// 40328e (client: 403311)
void VisPlayingArea::FreeTileGrids() {
    free(this->tile_units);
    free(this->tile_air_units);
    free(this->tile_structures);
    free(this->tile_backpacks);
    free(this->tile_special_units);
    free(this->corner_tile_kind);
    free(this->corner_tile_kind_prev);
    free(this->corner_light);
    free(this->corner_light_prev);
    free(this->tile_light);
    free(this->tile_corner_y);
    free(this->tile_top_y);
    free(this->tile_bottom_y);
    free(this->height_cells);
}

// 40403b (client: 4040e2)
void VisPlayingArea::RebuildWorldGrids() {
    this->dirty_rect.SetRectEmpty();
    const size_t tile_ptr_bytes = static_cast<size_t>(this->tile_grid_bytes / 4) * sizeof(CGameObject*);
    memset(this->tile_units, 0, tile_ptr_bytes);
    memset(this->tile_air_units, 0, tile_ptr_bytes);
    memset(this->tile_structures, 0, tile_ptr_bytes);
    memset(this->tile_backpacks, 0, tile_ptr_bytes);
    memset(this->tile_special_units, 0, tile_ptr_bytes);
    if (g_VideoOptionFlags == 2) {
        memcpy(this->corner_light_prev, this->corner_light, this->corner_grid_bytes / 4);
    }
    memset(this->corner_light, 0xFF, this->corner_grid_bytes / 4);
    this->lightning_active = 0;
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        obj->UpdateMapPosition();
        obj->UpdateTileLayer();
        obj->UpdateLight();
    }
    memset(this->corner_tile_kind, 0, this->corner_grid_bytes);
    uint16_t* landscape = this->scenario->GetLandscape();
    int32_t out_idx = 0;
    const bool has_border = this->IsMapEdgeEnabled();
    for (int32_t y = -3; y <= this->view_tiles_y + 7; y++) {
        int32_t tile_y = y + this->view_y;
        bool y_in_ring = has_border ? (tile_y >= 7 && tile_y <= this->map_height - 7)
                                    : (tile_y >= 0 && tile_y < this->map_height);
        int32_t sample_y = has_border ? (std::max)(8, (std::min)(tile_y, this->map_height - 8)) : tile_y;
        int32_t row_idx = sample_y * this->map_width;
        for (int32_t x = -3; x <= this->view_tiles_x + 3; x++) {
            int32_t tile_x = x + this->view_x;
            bool x_in_ring = has_border ? (tile_x >= 7 && tile_x <= this->map_width - 7)
                                        : (tile_x >= 0 && tile_x < this->map_width);
            if (!y_in_ring || !x_in_ring) {
                this->corner_tile_kind[out_idx] = 0x10;
                out_idx++;
                continue;
            }
            int32_t sample_x = has_border ? (std::max)(8, (std::min)(tile_x, this->map_width - 8)) : tile_x;
            int32_t h_idx = x + 3 + (y + 3) * (this->view_tiles_x + 6);
            if (x == this->view_tiles_x + 3) {
                h_idx--;
            }
            if (y == this->view_tiles_y + 7) {
                h_idx -= this->view_tiles_x + 6;
            }
            uint16_t tile = landscape[row_idx + sample_x] & LandscapeTile::FOW_MASK;
            if (tile == LandscapeTile::FOW_VISIBLE) {
                if (g_Animation != 0) {
                    Rect rect((x - 3) * 0x20, this->tile_top_y[h_idx] - 0x60, (x + 3) * 0x20, this->tile_bottom_y[h_idx] + 0x60);
                    this->dirty_rect |= rect;
                } else if (this->minimap_dirty != 0) {
                    Rect rect((x - 1) * 0x20, this->tile_top_y[h_idx] - 0x60, (x + 2) * 0x20, this->tile_bottom_y[h_idx] + 0x60);
                    this->dirty_rect |= rect;
                }
                this->corner_tile_kind[out_idx] = 0;
            } else if (tile == LandscapeTile::FOW_EXPLORED) {
                this->corner_tile_kind[out_idx] = 8;
            } else {
                this->corner_tile_kind[out_idx] = 0x10;
            }
            out_idx++;
        }
    }
    memcpy(this->corner_tile_kind_prev, this->corner_tile_kind, this->corner_grid_bytes);
    for (auto it = this->projectiles.begin(); it != this->projectiles.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        obj->UpdateMapPosition();
        obj->UpdateLight();
    }
    for (auto it = this->lightning_cells.begin(); it != this->lightning_cells.end(); ) {
        uint16_t key;
        uint32_t value;
        auto _cur_it = it++; key = _cur_it->first; value = _cur_it->second;
        int32_t brightness = -1;
        switch (value >> 1) {
        case 0:
            brightness = 0x24;
            break;
        case 1:
            brightness = 0x18;
            break;
        case 2:
            brightness = 0xC;
            break;
        case 3:
            brightness = 0;
            break;
        case 4:
            brightness = 0xC;
            break;
        case 5:
            brightness = 0;
            break;
        case 6:
            brightness = 0xC;
            break;
        case 7:
            brightness = 0;
            break;
        case 8:
            brightness = 0x14;
            break;
        case 9:
            brightness = 0x1C;
            break;
        case 10:
            brightness = 0x24;
            break;
        }
        int32_t lx = key & 0xFF;
        int32_t ly = key >> 8;
        if (brightness >= 0) {
            this->ApplyDynamicLight(lx, ly, 1, brightness);
        }
        if (g_Animation == 0) {
            lx -= this->view_x;
            ly -= this->view_y;
            Rect rect((lx - 1) * 0x20, (ly - 2) * 0x20, (lx + 2) * 0x20, (ly + 2) * 0x20);
            this->dirty_rect |= rect;
        }
    }
    for (auto it = this->terrain_light_override_cells.begin(); it != this->terrain_light_override_cells.end(); ) {
        uint16_t key;
        uint32_t value;
        auto _cur_it = it++; key = _cur_it->first; value = _cur_it->second;
        int32_t lx = key & 0xFF;
        int32_t ly = key >> 8;
        if (this->view_x - 3 <= lx && lx < this->view_x + 3 + this->view_tiles_x &&
            this->view_y - 3 <= ly && ly < this->view_y + 7 + this->view_tiles_y && value != 0) {
            lx -= this->view_x;
            ly -= this->view_y;
            if (g_Lightning == 0) {
                Rect rect((lx - 1) * 0x20, (ly - 3) * 0x20, (lx + 2) * 0x20, (ly + 2) * 0x20);
                this->dirty_rect |= rect;
            } else {
                Rect rect((lx - 3) * 0x20, (ly - 3) * 0x20, (lx + 4) * 0x20, (ly + 4) * 0x20);
                this->dirty_rect |= rect;
            }
        }
    }
    for (TakeDamage& dmg : this->damage_labels) {
        int32_t left = (dmg.GetScreenX() - 0x30) & ~0x1F;
        int32_t top = dmg.GetScreenY() - 0x30;
        int32_t right = ((dmg.GetScreenX() + 0x30) & ~0x1F) + 0x20;
        int32_t bottom = dmg.GetScreenY() + 0x30;
        Rect rect(left, top, right, bottom);
        this->dirty_rect |= rect;
    }
    this->UpdateTileLight();
}

// 404912 (client: 4049b7)
void VisPlayingArea::ApplyTerrainLightOverrides() {
    uint8_t* buf = this->scenario->GetOverlayMap();
    for (auto it = this->terrain_light_override_cells.begin(); it != this->terrain_light_override_cells.end(); ) {
        uint16_t key;
        uint32_t value;
        auto _cur_it = it++; key = _cur_it->first; value = _cur_it->second;
        int32_t x = key & 0xFF;
        int32_t y = key >> 8;
        if (x < 0 || x + 1 >= this->map_width || y < 0 || y + 1 >= this->map_height) {
            continue;
        }
        int32_t idx = y * this->map_width + x;
        if (value & 0x8000) {
            buf[idx] = 0;
            buf[idx + 1] = 0;
            buf[idx + this->map_width] = 0;
            buf[idx + this->map_width + 1] = 0;
        }
        if (value & 0x4000) {
            buf[idx] = 0x50;
            buf[idx + 1] = 0x50;
            buf[idx + this->map_width] = 0x50;
            buf[idx + this->map_width + 1] = 0x50;
        }
    }
}

// 403b8f (client: 403c36)
int32_t VisPlayingArea::StepShadowRay(int32_t arg1, int32_t arg2, int32_t arg3, int32_t arg4) {
    int32_t idx;
    if (arg2 > 0) {
        idx = arg2 * this->map_width + arg1;
    } else {
        idx = arg1 - (-arg2) * this->map_width;
    }
    int32_t nx = arg1 + this->shadow_step[arg1][arg2][0];
    int32_t ny = arg2 + this->shadow_step[arg1][arg2][1];
    int8_t* heights = this->scenario->GetMapHeights();
    int32_t base = heights[arg3 + idx] - arg4;
    int32_t val = this->shadow_light[nx][ny] - (this->shadow_ray_len[arg1][arg2] + base);
    this->shadow_light[arg1][arg2] = val;
    return val <= 0;
}

// 41b155 (client: 41c9dd)
void VisPlayingArea::SendRequestRespawn() {
    Packet* pkt = &g_Director->packets.packet;
    pkt->id = REQUEST_RESPAWN;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41ce14 (client: 41e698)
void VisPlayingArea::SendHurtSelf() {
    Packet* pkt = &g_Director->packets.packet;
    pkt->id = HURT_SELF;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41ac2d (client: 41c4b9)
void VisPlayingArea::SendHotkeyBroadcast(int32_t id) {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = SET_PARAMETER;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param1 = set_param_op::hotkey_broadcast;
    pkt->param2 = id;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41ac88 (client: 41c514)
void VisPlayingArea::SendDropGold(int32_t arg1, int32_t arg2) {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = DROP_GOLD;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param1 = arg1;
    pkt->param2 = arg2;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 404a2c (client: 404ad1)
void VisPlayingArea::UpdateTileLight() {
    int32_t delta = g_DeltaCLR.brightness;
    memset(this->tile_light, delta >> 2, this->tile_grid_bytes / 4);
    for (auto it = this->terrain_light_override_cells.begin(); it != this->terrain_light_override_cells.end(); ) {
        uint16_t key;
        uint32_t value;
        auto _cur_it = it++; key = _cur_it->first; value = _cur_it->second;
        int32_t x = key & 0xFF;
        int32_t y = key >> 8;
        if (x < this->view_x - 3 || y < this->view_y - 3 ||
            x >= this->view_x + this->view_tiles_x + 3 || y >= this->view_y + this->view_tiles_y + 7) {
            continue;
        }
        int32_t idx = (x - this->view_x) + ((y - this->view_y) + 3) * (this->view_tiles_x + 6) + 3;
        if ((value & 0x8000) != 0) {
            this->tile_light[idx] = 0;
        }
        if ((value & 0x4000) != 0) {
            this->tile_light[idx] = 0xC;
        }
        if ((value & 8) != 0) {
            int32_t brightness = (abs(this->anim_tick / 2 + x * y) % 5 & 1) != 0 ? 0xC : 0;
            this->ApplyDynamicLight(x, y, 1, brightness);
        }
    }
    for (int32_t ty = 0; ty < this->view_tiles_y + 10; ty++) {
        for (int32_t tx = 0; tx < this->view_tiles_x + 6; tx++) {
            int32_t idx = ty * (this->view_tiles_x + 7) + tx;
            int32_t idx_next = idx + this->view_tiles_x + 7;
            int32_t v0 = this->corner_light[idx] - 0x20;
            if (v0 < 0) {
                v0 = 0;
            }
            int32_t v1 = this->corner_light[idx + 1] - 0x20;
            if (v1 < 0) {
                v1 = 0;
            }
            int32_t v2 = this->corner_light[idx_next] - 0x20;
            if (v2 < 0) {
                v2 = 0;
            }
            int32_t v3 = this->corner_light[idx_next + 1] - 0x20;
            if (v3 < 0) {
                v3 = 0;
            }
            if (v0 + v1 + v2 + v3 == 0x37C) {
                continue;
            }
            if (v0 == 0xDF) {
                v0 = delta;
            }
            if (v1 == 0xDF) {
                v1 = delta;
            }
            if (v2 == 0xDF) {
                v2 = delta;
            }
            if (v3 == 0xDF) {
                v3 = delta;
            }
            int32_t light = (v0 + v1 + v2 + v3) >> 4;
            if (light >= delta >> 2) {
                light = delta >> 2;
            }
            this->tile_light[ty * (this->view_tiles_x + 6) + tx] = light;
        }
    }
}

// 404da3 (client: 404e40)
void VisPlayingArea::AddHitRect(Rect* rect, uint16_t unit_id) {
    VecSetAtGrow(this->hit_rects, this->hit_count, *rect);
    VecSetAtGrow(this->hit_unit_ids, this->hit_count, unit_id);
    this->hit_count++;
}

// 41ab05 (client: 41c391)
void VisPlayingArea::CycleAutoCastGroup() {
    int32_t mode = g_settings.AutoCasting & AutoCastSettings::TIER_MASK;
    if (mode == AutoCastSettings::TIER_LOW) {
        mode = AutoCastSettings::TIER_MEDIUM;
    } else if (mode == AutoCastSettings::TIER_MEDIUM) {
        mode = AutoCastSettings::TIER_HIGH;
    } else if (mode == AutoCastSettings::TIER_HIGH) {
        mode = AutoCastSettings::TIER_LOW;
    }
    g_settings.AutoCasting = (g_settings.AutoCasting & AutoCastSettings::TARGET_MASK) | mode;
    this->SendAutoCastSetting();
}

// 41a66e (client: 41befc)
void VisPlayingArea::SendGroupEnterBuilding(uint16_t id) {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_ENTER_BUILDING;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->param = id;
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayMoveVoice();
    }
}

// 41a7c7 (client: 41c053)
void VisPlayingArea::SendItemOperation(uint8_t arg1, uint16_t arg2, uint8_t arg3, uint16_t arg4, uint16_t arg5) {
    PacketItemTransfer* pkt = &g_Director->packets.packet_item_transfer;
    pkt->id = ITEM_OPERATION;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->unit_id = this->primary_selected_object->unit_id;
    pkt->type = (TransferSource)arg1;
    pkt->subtype = (TransferDest)arg3;
    pkt->param1 = arg2;
    pkt->param2 = arg4;
    pkt->param3 = arg5;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41a5b4 (client: 41bd57)
void VisPlayingArea::SendGroupStop() {
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_STOP;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->count = 0;
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayDefendVoice();
    }
}

// 41a33f (client: 41bae8)
void VisPlayingArea::SendGroupPickup(uint16_t x, uint16_t y) {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_PICKUP;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->x = x;
    pkt->y = y;
    pkt->y_high = y >> 8;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->param = obj->shopInventoryVisibleStart;
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayPickupVoice();
    }
}

// 41a425 (client: 41bbcc)
void VisPlayingArea::SendGroupGoHome() {
    auto it = this->objects.begin();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_GO_HOME;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->count = 0;
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected()) {
            pkt->AppendWord(obj->unit_id);
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayRetreatVoice();
    }
}

// 41a4df (client: 41bc84)
void VisPlayingArea::SendGroupGather() {
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_GATHER;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->count = 0;
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected() && (((CUnit*)obj)->unitFlags & UNIT_FLAG_PLAYER_CLASS)) {
            pkt->AppendWord(obj->unit_id);
            break;
        }
    }
    g_Director->net_local.QueuePacketSend(pkt);
    CUnit* unit = this->PickVoiceUnit();
    if (unit != nullptr) {
        unit->PlayPickupVoice();
    }
}

// 4184b8 (client: 419c7d)
int32_t VisPlayingArea::ScreenToTileRow(int32_t x, int32_t y) {
    int32_t stride6 = this->view_tiles_x + 6;
    int32_t stride7 = this->view_tiles_x + 7;
    int32_t tx = (x >> 5) + 3;
    int32_t frac = x & 0x1F;
    if (tx < 0) {
        tx = 0;
        frac = 0;
    } else if (tx >= stride6) {
        tx = stride6 - 1;
        frac = 31;
    }
    // Map heights are int8_t ([-128, 127]), so for row ty:
    //   tile_top_y >= ty * 32 - 127  => ty <= floor((y + 127) / 32)
    //   tile_bottom_y <= (ty + 1) * 32 + 128 = ty * 32 + 160 => ty >= ceil((y - 160) / 32)
    int32_t ty_start = (std::max)(-3, (y - 129) >> 5);
    int32_t ty_end = (std::min)(this->view_tiles_y + 7, ((y + 127) >> 5) + 1);
    for (int32_t ty = ty_start; ty < ty_end; ty++) {
        int32_t idx6 = tx + (ty + 3) * stride6;
        int32_t h_min = this->tile_top_y[idx6];
        if (h_min > y) {
            continue;
        }
        int32_t h_max = this->tile_bottom_y[idx6];
        if (h_max < y) {
            continue;
        }
        int32_t idx7 = tx + (ty + 3) * stride7;
        int32_t h1 = this->tile_corner_y[idx7];
        int32_t h2 = this->tile_corner_y[idx7 + 1];
        int32_t top = h1 + (h2 - h1) * frac / 32;
        int32_t idx7b = idx7 + stride7;
        int32_t h3 = this->tile_corner_y[idx7b];
        int32_t h4 = this->tile_corner_y[idx7b + 1];
        int32_t bottom = h3 + (h4 - h3) * frac / 32;
        if (top > y) {
            continue;
        }
        if (bottom < y) {
            continue;
        }
        return ty;
    }
    return this->view_tiles_y + 4;
}

// 41864d (client: 419e12)
uint32_t VisPlayingArea::UpdateMouseHover() {
    MainWindow* wnd = GetMainWindow();
    uint32_t avail = HOVER_NONE;
    CUnit* old_unit = this->hovered_unit;
    uint16_t old_id = (uint16_t)this->hovered_unit_id;
    this->hovered_unit = nullptr;
    this->hovered_unit_id = 0;
    this->quest_some_id_2 = 0;
    this->quest_landmark_some_id = 0;
    this->quest_building_some_id = 0;
    this->quest_some_id = 0;

    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());
    if (!screen_rect.PtInRect(mouse_pt)) {
        if (this->hovered_unit != old_unit) {
            wnd->vis_charinfo->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
            wnd->vis_sidestatus->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
        }
        return avail;
    }

    CGameObject* picked_obj = nullptr;
    uint16_t picked_id = 0;
    uint32_t picked_avail = HOVER_NONE;

    Rect mouse_rect(g_mousept.pos.x - 1, g_mousept.pos.y - 1, g_mousept.pos.x + 1, g_mousept.pos.y + 1);
    for (int32_t i = this->hit_count - 1; i >= 0; i--) {
        Rect unit_rect = this->hit_rects[i];
        unit_rect.NormalizeRect();
        Rect intersect_rect;
        if (!intersect_rect.IntersectRect(&unit_rect, &mouse_rect)) {
            continue;
        }
        CGameObject* obj;
        if (!MapLookup(this->objects, this->hit_unit_ids[i], obj)) {
            continue;
        }
        uint32_t obj_avail = HOVER_NONE;
        if (typeid(*obj) == typeid(CUnit)) {
            obj_avail |= HOVER_GROUND_UNIT;
        }
        if (typeid(*obj) == typeid(CAirUnit)) {
            obj_avail |= HOVER_AIR_UNIT;
        }
        if (typeid(*obj) == typeid(CStructure)) {
            StructureInfo* info = g_StructuresInfo[obj->typeId];
            if (info->usable != 0) {
                obj_avail |= HOVER_USABLE_BUILDING;
            } else if (info->indestructible != 0) {
                continue;
            }
            obj_avail |= HOVER_STRUCTURE;
        }
        // Prefer units over buildings so nearby mobs/characters are not shadowed by a structure's selection box.
        if (dynamic_cast<const CStructure*>(obj) != nullptr) {
            if (picked_obj == nullptr) {
                picked_obj = obj;
                picked_id = this->hit_unit_ids[i];
                picked_avail = obj_avail;
            }
            continue;
        }
        picked_obj = obj;
        picked_id = this->hit_unit_ids[i];
        picked_avail = obj_avail;
        break;
    }

    if (picked_obj != nullptr) {
        avail |= picked_avail;
        if (this->my_main_unit->IsHostile(picked_obj->map_player->index) != 0) {
            avail |= HOVER_HOSTILE;
        }
        this->hovered_unit = (CUnit*)picked_obj;
        if (wnd->sessionMode != SESSION_LOCAL_BATTLE) {
            for (auto it = this->quest_map->quests_map.begin(); it != this->quest_map->quests_map.end(); ) {
                uint32_t quest_id;
                Quest* quest;
                auto _cur_it = it++; quest_id = _cur_it->first; quest = _cur_it->second;
                if (this->hovered_unit->unit_id == quest->GetObj() && quest->IsInWork() != 0) {
                    if (quest->Kind() != Quest::KIND_KILL_GROUP && quest->Kind() != Quest::KIND_INTERCEPT_GROUP) {
                        this->quest_some_id_2 = quest->GetQuestId();
                    }
                } else if (this->hovered_unit->unit_id == quest->GetLandmarkId().building_id) {
                    this->quest_landmark_some_id = quest->GetQuestId();
                }
                if (this->hovered_unit->unit_id == quest->GetBuildingId()) {
                    this->quest_building_some_id = quest->GetQuestId();
                }
                if (dynamic_cast<const CUnit*>(static_cast<const CGameObject*>(this->hovered_unit)) != nullptr && quest->IsInWork() != 0) {
                    if (this->hovered_unit->questFlags == quest->GetObj() && (quest->Kind() == Quest::KIND_KILL_GROUP || quest->Kind() == Quest::KIND_INTERCEPT_GROUP)) {
                        this->quest_some_id = quest->GetQuestId();
                    }
                    if (this->hovered_unit->typeId == (quest->GetObj() & 0xFF) && this->hovered_unit->face == (quest->GetObj() >> 8) && quest->Kind() == Quest::KIND_KILL_N) {
                        this->quest_some_id_2 = quest->GetQuestId();
                    }
                    if (this->hovered_unit->map_player->index == quest->GetObj() && quest->Kind() == Quest::KIND_KILL_INN_DEFENDERS) {
                        this->quest_some_id_2 = quest->GetQuestId();
                    }
                }
            }
        }
        this->hovered_unit_id = picked_id;
    }

    CVisualObject* child2 = this->FindChild(MAP_CHILD_BAG);
    CVisualObject* child3 = this->FindChild(MAP_CHILD_SPELL_BOOK);
    if (child2 != nullptr) {
        Point pt(g_mousept.GetX(), g_mousept.GetY());
        if (child2->GetRect().PtInRect(pt)) {
            this->hovered_unit = nullptr;
            this->hovered_unit_id = 0;
        }
    }
    if (child3 != nullptr) {
        Point pt(g_mousept.GetX(), g_mousept.GetY());
        if (child3->GetRect().PtInRect(pt)) {
            this->hovered_unit = nullptr;
            this->hovered_unit_id = 0;
        }
    }

    int32_t tile_x = g_mousept.pos.x >> 5;
    int32_t tile_y = this->ScreenToTileRow(g_mousept.pos.x, g_mousept.pos.y);
    uint16_t* land = this->scenario->GetLandscape();
    int32_t map_x = tile_x + this->view_x;
    int32_t map_y = tile_y + this->view_y;
    const bool has_border = this->IsMapEdgeEnabled();
    const int32_t play_min_x = has_border ? 8 : 0;
    const int32_t play_max_x = has_border ? (this->map_width - 9) : (this->map_width - 2);
    const int32_t play_min_y = has_border ? 8 : 0;
    const int32_t play_max_y = has_border ? (this->map_height - 9) : (this->map_height - 2);
    uint16_t land_flags = LandscapeTile::FOW_MASK;
    if (map_x >= play_min_x && map_x <= play_max_x && map_y >= play_min_y && map_y <= play_max_y) {
        int32_t cell = map_x + map_y * this->map_width;
        land_flags = (land[cell] & LandscapeTile::FOW_MASK) | (land[cell + 1] & LandscapeTile::FOW_MASK) |
            (land[cell + 1 + this->map_width] & LandscapeTile::FOW_MASK) | (land[cell + this->map_width] & LandscapeTile::FOW_MASK);
    }
    if (land_flags == LandscapeTile::FOW_VISIBLE &&
        tile_x >= -3 && tile_x < this->view_tiles_x + 3 &&
        tile_y >= -3 && tile_y < this->view_tiles_y + 7 &&
        this->tile_backpacks[tile_x + 3 + (tile_y + 3) * (this->view_tiles_x + 6)] != 0) {
        avail |= HOVER_SACK;
    }
    if (land_flags != LandscapeTile::FOW_VISIBLE) {
        avail |= HOVER_FOG;
    }
    tile_x = has_border ? (std::max)(play_min_x, (std::min)(map_x, play_max_x)) : map_x;
    tile_y = has_border ? (std::max)(play_min_y, (std::min)(map_y, play_max_y)) : map_y;
    if (this->hovered_unit != old_unit) {
        wnd->vis_charinfo->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
        wnd->vis_sidestatus->MsgProc(VIS_MSG_DATA_REFRESH, 0, 0);
        if (this->hovered_unit != nullptr) {
            this->hovered_unit->m_bSelectionDirty = 1;
        }
        CGameObject* prev_obj = old_unit;
        if (MapLookup(this->objects, old_id, prev_obj)) {
            prev_obj->m_bSelectionDirty = 1;
        }
    }
    this->last_mouse_tile_x = tile_x;
    this->last_mouse_tile_y = tile_y;
    return avail;
}

// 40b314 (client: 40b35f)
void VisPlayingArea::UpdateMapCursor() {
    MainWindow* wnd = GetMainWindow();
    if (wnd->dialogsMask != DIALOG_MASK_INGAME) {
        return;
    }
    CSprite256* cursor_sprite = g_mousept.GetCursorSprite();
    Rect screen_rect;
    this->ClientRectToScreen(&screen_rect, this->rect);
    Rect scroll_rect = screen_rect;
    if (g_ScreenSize.bottom == 600) {
        scroll_rect.bottom = 600;
    }
    CCursor* cursor = nullptr;
    Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());
    Rect select_frame = g_mousept.GetSelectFrame();
    select_frame.NormalizeRect();
    if (!scroll_rect.PtInRect(mouse_pt)) {
        this->UpdateMouseHover();
        return;
    }
    int32_t kb_control = g_kbControlState;
    int32_t kb_menu = g_kbMenuState;
    bool hover_updated = false;
    uint32_t cached_avail = HOVER_NONE;
    if (g_mousept.GetX() == 0) {
        if (g_mousept.GetY() == 0) {
            cursor = g_Cursors[CURSOR_ARROW7];
        } else if (g_mousept.GetY() < g_ScreenSize.bottom - 2) {
            cursor = g_Cursors[CURSOR_ARROW6];
        } else {
            cursor = g_Cursors[CURSOR_ARROW5];
        }
    } else if (g_mousept.GetX() < g_ScreenSize.right - 2) {
        if (g_mousept.GetY() == 0) {
            cursor = g_Cursors[CURSOR_ARROW0];
        } else if (g_mousept.GetY() < g_ScreenSize.bottom - 2) {
            if (screen_rect.PtInRect(mouse_pt)) {
                Rect dlg_icon_rc = this->GetCampaignDialogIconRect();
                if (!dlg_icon_rc.IsRectEmpty() && dlg_icon_rc.PtInRect(mouse_pt)) {
                    cursor = g_Cursors[CURSOR_DEFAULT];
                } else if (this->order_mode != ORDER_MODE_NONE) {
                    switch (this->order_mode) {
                    case ORDER_MODE_ATTACK:
                        cursor = g_Cursors[CURSOR_ATTACK];
                        break;
                    case ORDER_MODE_MOVE:
                        cursor = g_Cursors[CURSOR_MOVE];
                        break;
                    case ORDER_MODE_DEFEND:
                        cursor = g_Cursors[CURSOR_DEFEND];
                        break;
                    case ORDER_MODE_CAST:
                        cursor = g_Cursors[CURSOR_CAST];
                        break;
                    case ORDER_MODE_SWARM:
                        cursor = g_Cursors[CURSOR_SWARM];
                        break;
                    case ORDER_MODE_RETREAT:
                        cursor = g_Cursors[CURSOR_PATROL];
                        break;
                    }
                    cached_avail = this->UpdateMouseHover();
                    hover_updated = true;
                    if ((cached_avail & HOVER_FOG) != 0 && cursor == g_Cursors[CURSOR_CAST]) {
                        cursor = g_Cursors[CURSOR_MOVE];
                    }
                    if (g_mousept.GetSelectState() != 0 && !select_frame.IsRectEmpty()) {
                        cursor = g_Cursors[CURSOR_DEFAULT];
                    }
                } else if (this->IsBookOpen() != 0 && wnd->vis_spellbook->GetActiveSlot() >= 0 &&
                    (this->selected_available_spell_mask != 0 || this->active_spell_effect_mask != 0) && (this->selection_flags & SEL_FOREIGN) == 0) {
                    uint32_t avail = this->UpdateMouseHover();
                    cached_avail = avail;
                    hover_updated = true;
                    cursor = g_Cursors[CURSOR_CAST];
                    if ((avail & HOVER_FOG) != 0) {
                        cursor = g_Cursors[CURSOR_MOVE];
                    }
                    if ((avail & HOVER_UNIT_MASK) == 0 && wnd->vis_spellbook->NeedsUnitTarget() != 0) {
                        cursor = g_Cursors[CURSOR_MOVE];
                    }
                    int32_t pickup_flag = (this->selected_object_count == 1 && (this->selection_flags & SEL_GROUND_UNIT) != 0) ? 1 : 0;
                    int32_t town_flag = pickup_flag;
                    if (pickup_flag != 0) {
                        pickup_flag = ((CUnit*)this->primary_selected_object)->unitFlags & UNIT_FLAG_PLAYER_CLASS;
                        if (pickup_flag != 0) {
                            pickup_flag = (avail == HOVER_SACK || (this->hovered_unit == this->primary_selected_object && (avail & HOVER_SACK) != 0)) ? 1 : 0;
                        }
                    }
                    if (town_flag != 0) {
                        town_flag = ((((CUnit*)this->primary_selected_object)->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 && (avail & HOVER_USABLE_BUILDING) != 0) ? 1 : 0;
                    }
                    if (kb_menu != 0) {
                        cursor = g_Cursors[CURSOR_MOVE];
                    } else if (kb_control != 0) {
                        if ((avail & HOVER_UNIT_MASK) != 0) {
                            cursor = g_Cursors[CURSOR_ATTACK];
                        } else {
                            cursor = g_Cursors[CURSOR_SWARM];
                        }
                    } else if ((avail & HOVER_HOSTILE_OR_STRUCT) == 0 && g_kbShiftState != 0) {
                        cursor = g_Cursors[CURSOR_SELECT];
                    }
                    if (pickup_flag != 0 && cursor == g_Cursors[CURSOR_MOVE]) {
                        cursor = g_Cursors[CURSOR_PICKUP];
                    }
                    if (cursor == g_Cursors[CURSOR_CAST] && wnd->vis_spellbook->NeedsUnitTarget() != 0 && (avail & HOVER_HOSTILE) == 0 &&
                        wnd->vis_spellbook->HasSelectedSpell() == 0 && g_SpellOffensive[wnd->vis_spellbook->GetActiveSlot()] != 0) {
                        if ((avail & HOVER_UNIT_MASK) != 0) {
                            cursor = g_Cursors[CURSOR_SELECT];
                        } else {
                            cursor = g_Cursors[CURSOR_MOVE];
                        }
                    }
                    if (town_flag != 0 && (avail & HOVER_HOSTILE) == 0) {
                        cursor = g_Cursors[CURSOR_TOWN];
                    }
                } else {
                    uint32_t avail = this->UpdateMouseHover();
                    cached_avail = avail;
                    hover_updated = true;
                    if (this->selected_object_count == 0) {
                        if ((avail & HOVER_SELECTABLE_MASK) != 0) {
                            cursor = g_Cursors[CURSOR_SELECT];
                        } else {
                            cursor = g_Cursors[CURSOR_DEFAULT];
                        }
                    } else if ((this->selection_flags & SEL_NON_CONTROLLABLE) != 0) {
                        if ((avail & HOVER_SELECTABLE_MASK) != 0) {
                            cursor = g_Cursors[CURSOR_SELECT];
                        } else {
                            cursor = g_Cursors[CURSOR_DEFAULT];
                        }
                    } else {
                        int32_t pickup_flag = (this->selected_object_count == 1 && (this->selection_flags & SEL_GROUND_UNIT) != 0) ? 1 : 0;
                        int32_t town_flag = pickup_flag;
                        if (pickup_flag != 0) {
                            pickup_flag = ((CUnit*)this->primary_selected_object)->unitFlags & UNIT_FLAG_PLAYER_CLASS;
                            if (pickup_flag != 0) {
                                pickup_flag = (avail == HOVER_SACK || (this->hovered_unit == this->primary_selected_object && (avail & HOVER_SACK) != 0)) ? 1 : 0;
                            }
                        }
                        if (town_flag != 0) {
                            town_flag = ((((CUnit*)this->primary_selected_object)->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 && (avail & HOVER_USABLE_BUILDING) != 0) ? 1 : 0;
                        }
                        if ((avail & HOVER_HOSTILE) != 0) {
                            if (kb_menu != 0) {
                                cursor = g_Cursors[CURSOR_MOVE];
                            } else if ((avail & HOVER_STRUCTURE) == 0) {
                                if (kb_control != 0) {
                                    cursor = g_Cursors[CURSOR_SWARM];
                                } else {
                                    cursor = g_Cursors[CURSOR_ATTACK];
                                }
                            } else {
                                cursor = g_Cursors[CURSOR_SELECT];
                            }
                        } else if ((avail & HOVER_SELECTABLE_MASK) != 0) {
                            if (kb_menu != 0) {
                                cursor = g_Cursors[CURSOR_MOVE];
                            } else if (kb_control != 0) {
                                cursor = g_Cursors[CURSOR_ATTACK];
                            } else if (pickup_flag != 0) {
                                cursor = g_Cursors[CURSOR_PICKUP];
                            } else if (town_flag != 0) {
                                cursor = g_Cursors[CURSOR_TOWN];
                            } else {
                                cursor = g_Cursors[CURSOR_SELECT];
                            }
                        } else {
                            if (kb_control != 0) {
                                cursor = g_Cursors[CURSOR_SWARM];
                            } else if (kb_menu != 0) {
                                cursor = g_Cursors[CURSOR_MOVE];
                            } else if (pickup_flag != 0) {
                                cursor = g_Cursors[CURSOR_PICKUP];
                            } else {
                                cursor = g_Cursors[CURSOR_MOVE];
                            }
                        }
                    }
                    if (g_mousept.GetSelectState() != 0 && !select_frame.IsRectEmpty()) {
                        cursor = g_Cursors[CURSOR_DEFAULT];
                    }
                }
            }
        } else {
            cursor = g_Cursors[CURSOR_ARROW4];
        }
    } else {
        if (g_mousept.GetY() == 0) {
            cursor = g_Cursors[CURSOR_ARROW1];
        } else if (g_mousept.GetY() < g_ScreenSize.bottom - 2) {
            cursor = g_Cursors[CURSOR_ARROW2];
        } else {
            cursor = g_Cursors[CURSOR_ARROW3];
        }
    }
    CVisualObject* child2 = this->FindChild(MAP_CHILD_BAG);
    CVisualObject* child3 = this->FindChild(MAP_CHILD_SPELL_BOOK);
    if (child2 != nullptr && child2->GetRect().PtInRect(mouse_pt)) {
        cursor = g_Cursors[CURSOR_DEFAULT];
    }
    if (child3 != nullptr && child3->GetRect().PtInRect(mouse_pt)) {
        cursor = g_Cursors[CURSOR_DEFAULT];
    }
    if (wnd->drag_entry != nullptr) {
        uint32_t avail = hover_updated ? cached_avail : this->UpdateMouseHover();
        cursor = wnd->item_cursor;
        if (wnd->dialogsMask == DIALOG_MASK_INGAME && this->selected_object_count == 1 &&
            dynamic_cast<const CUnit*>(this->primary_selected_object) != nullptr &&
            (((CUnit*)this->primary_selected_object)->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 &&
            this->primary_selected_object->map_player == this->my_main_unit) {
            int32_t tile_x = (g_mousept.GetX() >> 5) + this->view_x;
            int32_t tile_y = this->ScreenToTileRow(g_mousept.GetX(), g_mousept.GetY()) + this->view_y;
            if (abs(tile_x - this->primary_selected_object->tileX) <= 2 &&
                abs(tile_y - this->primary_selected_object->tileY) <= 2 && (avail & HOVER_GROUND_UNIT) != 0) {
                cursor = g_Cursors[CURSOR_BACKPACK];
            }
        }
    }
    if (cursor != nullptr && cursor_sprite != cursor->GetSprite()) {
        cursor->Use();
    }
}

#ifndef A2TANGAR_HAT
namespace {

// Corner bitmasks (TL=1, TR=2, BL=4, BR=8) for standard 14-subtile terrain groups and 8-subtile water groups.
static const uint8_t kStdCornerMask[4][14] = {
    {  8, 10,  2,  7,  5, 13,  0, 10, 10,  0,  7,  5,  5, 15 },
    { 12, 15,  3,  3,  0, 12, 12, 11,  2,  3,  3,  8, 14, 12 },
    {  4,  5,  1, 11, 10, 14, 12,  7,  1,  3,  3,  4, 13, 12 },
    { 15, 15, 15, 15, 15, 15,  0,  5,  1,  0, 15, 10, 10, 14 },
};

static const uint8_t kWatCornerMask[4][8] = {
    {  8, 10,  2,  7,  5, 13, 11,  2 },
    { 12, 15,  3,  3,  0, 12,  7,  1 },
    {  4,  5,  1, 11, 10, 14,  4, 13 },
    { 15, 15, 15, 15, 15, 15,  8, 14 },
};

static uint16_t* FindAnyTerrainPalette(int32_t preferred_type) {
    if (preferred_type >= 0 && preferred_type < 32 && g_TerPalettes[preferred_type] != nullptr) {
        return g_TerPalettes[preferred_type]->GetPalette(0);
    }
    for (int32_t i = 0; i < 32; i++) {
        if (g_TerPalettes[i] != nullptr) {
            return g_TerPalettes[i]->GetPalette(0);
        }
    }
    return nullptr;
}

static void MapTerTypeToEdgeKinds(int32_t ter_type, int32_t water_frame, EdgeTerrainKind& out_fg, EdgeTerrainKind& out_host) {
    out_host = EDGE_TERRAIN_LAND;
    switch (ter_type) {
    case 0:
    case 6:
        out_fg = EDGE_TERRAIN_GRASS;
        break;
    case 1:
        out_fg = EDGE_TERRAIN_CRACKS;
        break;
    case 2:
        out_fg = EDGE_TERRAIN_SAND;
        break;
    case 3:
        out_fg = EDGE_TERRAIN_SAVANNA;
        break;
    case 4:
        out_fg = EDGE_TERRAIN_LOW_ROCKS;
        break;
    case 5:
        out_fg = EDGE_TERRAIN_CRACKS;
        out_host = EDGE_TERRAIN_LOW_ROCKS;
        break;
    case 7:
        out_fg = EDGE_TERRAIN_HIGH_ROCKS;
        out_host = EDGE_TERRAIN_LOW_ROCKS;
        break;
    case 8:
    case 9:
    case 10:
    case 11:
        out_fg = static_cast<EdgeTerrainKind>(EDGE_TERRAIN_WATER_0 + (water_frame & 3));
        break;
    case 12:
        out_fg = EDGE_TERRAIN_ROAD;
        break;
    default:
        out_fg = EDGE_TERRAIN_LAND;
        break;
    }
}

} // namespace
#endif

// Returns true when the map-edge tiles & 8-tile overscroll feature is active.
#ifndef A2TANGAR_HAT
bool VisPlayingArea::IsMapEdgeEnabled() const {
    return tangar_cfg::map_edge && this->map_width > 16 && this->map_height > 16;
}
#endif

static void SyncEdgeTerrainTiles(bool load_enabled) {
#ifndef A2TANGAR_HAT
    static const char* const kEdgeFileNames[EDGE_TERRAIN_COUNT] = {
        "graphics\\terrain\\edge_grass.bmp",
        "graphics\\terrain\\edge_cracks.bmp",
        "graphics\\terrain\\edge_sand.bmp",
        "graphics\\terrain\\edge_savanna.bmp",
        "graphics\\terrain\\edge_low_rocks.bmp",
        "graphics\\terrain\\edge_high_rocks.bmp",
        "graphics\\terrain\\edge_road.bmp",
        "graphics\\terrain\\edge_land.bmp",
        "graphics\\terrain\\edge_water_0.bmp",
        "graphics\\terrain\\edge_water_1.bmp",
        "graphics\\terrain\\edge_water_2.bmp",
        "graphics\\terrain\\edge_water_3.bmp",
    };
    if (!load_enabled) {
        for (int32_t i = 0; i < EDGE_TERRAIN_COUNT; i++) {
            if (g_ter_edge_tiles[i] != nullptr) {
                delete g_ter_edge_tiles[i];
                g_ter_edge_tiles[i] = nullptr;
            }
        }
    } else {
        for (int32_t i = 0; i < EDGE_TERRAIN_COUNT; i++) {
            if (g_ter_edge_tiles[i] == nullptr && Resources::Active().GetFatInfo(kEdgeFileNames[i]) != nullptr) {
                g_ter_edge_tiles[i] = new CBmp256(kEdgeFileNames[i]);
                g_mousept.Update();
            }
        }
    }
#else
    (void)load_enabled;
#endif
}

void VisPlayingArea::OnMapEdgeSettingChanged() {
    if (this->scenario == nullptr) {
        return;
    }
    SyncEdgeTerrainTiles(this->IsMapEdgeEnabled());
    int32_t min_x = this->ScrollMinX();
    int32_t max_x = (std::max)(min_x, this->ScrollMaxX());
    int32_t min_y = this->ScrollMinY();
    int32_t max_y = (std::max)(min_y, this->ScrollMaxY());
    if (this->view_x < min_x) {
        this->view_x = min_x;
    } else if (this->view_x > max_x) {
        this->view_x = max_x;
    }
    if (this->view_y < min_y) {
        this->view_y = min_y;
    } else if (this->view_y > max_y) {
        this->view_y = max_y;
    }
    this->MakeHeightCells();
}

// Resolves terrain tile pixel data, palette, and 4-corner static light for playable tiles,
// 8th-layer crumbled border edge tiles, and outer-7 pure-black void cells.
bool VisPlayingArea::ResolveTerrainTile(int32_t tile_x, int32_t tile_y, uint8_t*& out_data, uint16_t*& out_pal,
    int32_t& out_l1, int32_t& out_l2, int32_t& out_l3, int32_t& out_l4) {
    uint8_t* f18map = this->scenario->GetOverlayMap();
    uint16_t* landscape = this->scenario->GetLandscape();
    const bool has_border = this->IsMapEdgeEnabled();

    bool in_playable = has_border
        ? (tile_x >= 8 && tile_x < this->map_width - 8 && tile_y >= 8 && tile_y < this->map_height - 8)
        : (tile_x >= 0 && tile_x + 1 < this->map_width && tile_y >= 0 && tile_y + 1 < this->map_height);

    if (in_playable) {
        int32_t cell = tile_x + tile_y * this->map_width;
        int32_t cell2 = cell + this->map_width;
        uint16_t land_val = landscape[cell];
        uint16_t tile_id = land_val & LandscapeTile::CLIENT_TERRAIN_MASK;
        int32_t ter_type = tile_id >> 6;
        int32_t ter_var = (tile_id >> 4) & 3;
        bool animated = ter_type >= 8 && ter_type < 12;
        if (animated) {
            int32_t frame = (ter_type + (tile_x + 1) * tile_y + (this->anim_tick >> 2)) & 3;
            if (g_Animation == 0) {
                frame = 0;
            }
            ter_type = frame + 8;
        }
        CGameBitmap* tile = g_ter_tiles(ter_var, ter_type);
        if (tile == nullptr || g_TerPalettes[ter_type] == nullptr) {
            return false;
        }
        if ((land_val & LandscapeTile::SCORCHED_OR_IMP_FLAG) != 0 && !animated) {
            memcpy(this->scratch_tile->GetData(), (uint8_t*)tile->GetData() + (tile_id & 0xF) * 0x400, 0x400);
            CopyIndexedSkip0((uint8_t*)this->scratch_tile->GetData(),
                (uint8_t*)g_TerDirtBmp->GetData() + ((tile_x + tile_y * 5) & 3) * 0x400, 0x400);
            tile = this->scratch_tile;
            tile_id &= 0xFFF0;
        }
        out_l1 = f18map[cell];
        out_l2 = f18map[cell + 1];
        out_l3 = f18map[cell2];
        out_l4 = f18map[cell2 + 1];
        out_pal = g_TerPalettes[ter_type]->GetPalette(0);
        out_data = (uint8_t*)tile->GetData() + (tile_id & 0xF) * 0x400;
        return true;
    }

#ifndef A2TANGAR_HAT
    if (!has_border) {
        return false;
    }

    // Outer 7 layers (and out-of-map coordinates): solid black void tile so scrolled frames never smear.
    bool in_edge_ring =
        tile_x >= 7 && tile_x <= this->map_width - 8 &&
        tile_y >= 7 && tile_y <= this->map_height - 8;
    if (!in_edge_ring) {
        out_pal = FindAnyTerrainPalette(0);
        if (out_pal == nullptr) {
            return false;
        }
        out_data = g_ter_black_tile;
        out_l1 = 0;
        out_l2 = 0;
        out_l3 = 0;
        out_l4 = 0;
        return true;
    }

    // 8th layer: crumbled border edge tile derived from the adjacent playable cell.
    int32_t px = (std::max)(8, (std::min)(tile_x, this->map_width - 9));
    int32_t py = (std::max)(8, (std::min)(tile_y, this->map_height - 9));
    uint16_t adj_val = landscape[px + py * this->map_width];
    uint16_t adj_id = adj_val & LandscapeTile::CLIENT_TERRAIN_MASK;
    int32_t ter_type = adj_id >> 6;
    int32_t ter_var = (adj_id >> 4) & 3;
    int32_t sub_tile = adj_id & 0xF;
    bool is_water = (ter_type >= 8 && ter_type < 12);
    int32_t water_frame = 0;
    int32_t draw_ter_type = ter_type;
    if (is_water) {
        water_frame = (ter_type + (tile_x + 1) * tile_y + (this->anim_tick >> 2)) & 3;
        if (g_Animation == 0) {
            water_frame = 0;
        }
        draw_ter_type = water_frame + 8;
    }

    // Sample corner light clamped to playable border corners [8 .. map_width-8, 8 .. map_height-8].
    int32_t lx0 = (std::max)(8, (std::min)(tile_x, this->map_width - 8));
    int32_t lx1 = (std::max)(8, (std::min)(tile_x + 1, this->map_width - 8));
    int32_t ly0 = (std::max)(8, (std::min)(tile_y, this->map_height - 8));
    int32_t ly1 = (std::max)(8, (std::min)(tile_y + 1, this->map_height - 8));
    out_l1 = f18map[lx0 + ly0 * this->map_width];
    out_l2 = f18map[lx1 + ly0 * this->map_width];
    out_l3 = f18map[lx0 + ly1 * this->map_width];
    out_l4 = f18map[lx1 + ly1 * this->map_width];
    out_pal = FindAnyTerrainPalette(draw_ter_type);
    if (out_pal == nullptr) {
        return false;
    }

    uint8_t cmask = 15;
    if (is_water) {
        if (sub_tile < 8) {
            cmask = kWatCornerMask[ter_var][sub_tile];
        }
    } else if (sub_tile < 14) {
        cmask = kStdCornerMask[ter_var][sub_tile];
    }

    EdgeTerrainKind fg_kind = EDGE_TERRAIN_LAND;
    EdgeTerrainKind host_kind = EDGE_TERRAIN_LAND;
    MapTerTypeToEdgeKinds(ter_type, water_frame, fg_kind, host_kind);

    const bool is_n = (tile_y == 7);
    const bool is_s = (tile_y == this->map_height - 8);
    const bool is_w = (tile_x == 7);
    const bool is_e = (tile_x == this->map_width - 8);

    int32_t edge_sub = 0;
    EdgeTerrainKind chosen_kind = fg_kind;
    bool is_transition_edge = false;
    int32_t trans_var = 0;
    int32_t trans_sub = 0;

    if ((is_n || is_s) && (is_w || is_e)) {
        uint8_t corner_bit = 1;
        if (is_n && is_w) {
            edge_sub = 12;
            corner_bit = 1;
        } else if (is_n && is_e) {
            edge_sub = 13;
            corner_bit = 2;
        } else if (is_s && is_w) {
            edge_sub = 14;
            corner_bit = 4;
        } else {
            edge_sub = 15;
            corner_bit = 8;
        }
        chosen_kind = ((cmask & corner_bit) != 0) ? fg_kind : host_kind;
    } else {
        uint32_t hash_val = (static_cast<uint32_t>(tile_x) * 73856093u) ^ (static_cast<uint32_t>(tile_y) * 19349663u);
        int32_t variant = static_cast<int32_t>(hash_val % 3u);
        uint8_t b1 = 0;
        uint8_t b2 = 0;
        if (is_n) {
            edge_sub = 0 + variant;
            b1 = (cmask & 1) != 0 ? 1 : 0;
            b2 = (cmask & 2) != 0 ? 1 : 0;
        } else if (is_s) {
            edge_sub = 3 + variant;
            b1 = (cmask & 4) != 0 ? 1 : 0;
            b2 = (cmask & 8) != 0 ? 1 : 0;
        } else if (is_w) {
            edge_sub = 6 + variant;
            b1 = (cmask & 1) != 0 ? 1 : 0;
            b2 = (cmask & 4) != 0 ? 1 : 0;
        } else {
            edge_sub = 9 + variant;
            b1 = (cmask & 2) != 0 ? 1 : 0;
            b2 = (cmask & 8) != 0 ? 1 : 0;
        }

        if (b1 == 0 && b2 == 0) {
            chosen_kind = host_kind;
        } else if (b1 == 1 && b2 == 1) {
            chosen_kind = fg_kind;
        } else {
            is_transition_edge = true;
            if (is_n || is_s) {
                trans_var = 0;
                trans_sub = (b1 != 0) ? 4 : 1;
            } else {
                trans_var = 1;
                trans_sub = (b1 != 0) ? 2 : 0;
            }
            chosen_kind = host_kind;
        }
    }

    CBmp256* edge_bmp = g_ter_edge_tiles[chosen_kind];
    if (edge_bmp == nullptr) {
        out_data = g_ter_black_tile;
        return true;
    }
    uint8_t* edge_data = static_cast<uint8_t*>(edge_bmp->GetData()) + edge_sub * 0x400;

    if (is_transition_edge) {
        CGameBitmap* trans_bmp = g_ter_tiles(trans_var, draw_ter_type);
        if (trans_bmp != nullptr && this->scratch_tile != nullptr) {
            uint8_t* dst = static_cast<uint8_t*>(this->scratch_tile->GetData());
            const uint8_t* src = static_cast<const uint8_t*>(trans_bmp->GetData()) + trans_sub * 0x400;
            for (int32_t i = 0; i < 0x400; i++) {
                dst[i] = (edge_data[i] != 0) ? src[i] : 0;
            }
            out_data = dst;
            return true;
        }
    }

    out_data = edge_data;
    return true;
#else
    return false;
#endif
}

// Returns true if (tile_x, tile_y) is an animated water tile (playable or 8th-layer water edge).
bool VisPlayingArea::IsAnimatedWaterTile(int32_t tile_x, int32_t tile_y, bool require_visible) const {
    uint16_t* landscape = this->scenario->GetLandscape();
    const bool has_border = this->IsMapEdgeEnabled();
    int32_t px = tile_x;
    int32_t py = tile_y;
    if (has_border) {
        if (tile_x < 7 || tile_x > this->map_width - 8 || tile_y < 7 || tile_y > this->map_height - 8) {
            return false;
        }
        px = (std::max)(8, (std::min)(tile_x, this->map_width - 9));
        py = (std::max)(8, (std::min)(tile_y, this->map_height - 9));
    } else if (tile_x < 0 || tile_x + 1 >= this->map_width || tile_y < 0 || tile_y + 1 >= this->map_height) {
        return false;
    }

    int32_t cell = px + py * this->map_width;
    uint16_t land_val = landscape[cell];
    int32_t ter_type = (land_val & LandscapeTile::CLIENT_TERRAIN_MASK) >> 6;
    if (ter_type < 8 || ter_type >= 12) {
        return false;
    }
    if (require_visible) {
        int32_t cell2 = cell + this->map_width;
        if (((land_val & LandscapeTile::FOW_MASK) | (landscape[cell + 1] & LandscapeTile::FOW_MASK) |
            (landscape[cell2] & LandscapeTile::FOW_MASK) |
            (landscape[cell2 + 1] & LandscapeTile::FOW_MASK)) != LandscapeTile::FOW_VISIBLE) {
            return false;
        }
    }
    return true;
}

// 404e1a (client: 404eb5)
void VisPlayingArea::DrawTerrainFull() {
    Rect clip;
    GetClipRect(&clip);
    if (clip.IsRectEmpty()) {
        return;
    }
    int32_t h_row = this->view_tiles_x + 7;
    int32_t x_min = (std::max)(0, clip.left >> 5);
    int32_t x_max = (std::min)(this->view_tiles_x - 1, (clip.right - 1) >> 5);
    int32_t y_start = (std::max)(0, (clip.top - 129) >> 5);
    int32_t y_end = (std::min)(this->view_tiles_y + 4, ((clip.bottom + 126) >> 5) + 1);
    for (int32_t y = y_start; y < y_end; y++) {
        int32_t tile_y = y + this->view_y;
        int32_t h_idx = (y + 3) * h_row + 3;
        int32_t h_idx2 = h_idx + h_row;
        for (int32_t x = x_max; x >= x_min; x--) {
            int32_t tile_x = x + this->view_x;
            int32_t h1 = this->tile_corner_y[x + h_idx];
            int32_t h2 = this->tile_corner_y[x + h_idx + 1];
            int32_t h3 = this->tile_corner_y[x + h_idx2];
            int32_t h4 = this->tile_corner_y[x + h_idx2 + 1];
            if ((h1 >= clip.bottom && h2 >= clip.bottom) || (h3 < clip.top && h4 < clip.top)) {
                continue;
            }
            uint8_t* tile_data = nullptr;
            uint16_t* pal = nullptr;
            int32_t l1 = 0;
            int32_t l2 = 0;
            int32_t l3 = 0;
            int32_t l4 = 0;
            if (!this->ResolveTerrainTile(tile_x, tile_y, tile_data, pal, l1, l2, l3, l4)) {
                continue;
            }
            if (h1 == h2 && h3 == h4 && h1 + 0x20 == h3) {
                DrawFlatTile(x * 0x20, h1, l1, l2, l3, l4, tile_data, pal);
            } else {
                DrawDeformedTile(x * 0x20, (x + 1) * 0x20, h1, h2, h3, h4,
                                 l1, l2, l3, l4, tile_data, pal);
            }
        }
    }
}

// GPU-версия отрисовки тайлов террейна (presenter rawgl3): вместо CPU-блицов
// ставит инстансы тайлов в FBO террейна. Вызывается только из RenderGameAreaGPU.
// Логика цикла идентична DrawTerrainFull (клиент 404e1a).
void VisPlayingArea::DrawTerrainFullGPU() {
    Rect clip;
    GetClipRect(&clip);
    if (clip.IsRectEmpty()) {
        return;
    }
    const bool lit_pass = (this->lightning_active != 0 && (g_VideoOptionFlags & 2) == 0 && g_Lightning != 0);
    const bool has_border = this->IsMapEdgeEnabled();
    uint8_t* f18map = this->scenario->GetOverlayMap();
    uint16_t* landscape = this->scenario->GetLandscape();
    int32_t h_row = this->view_tiles_x + 7;
    int32_t x_min = (std::max)(0, clip.left >> 5);
    int32_t x_max = (std::min)(this->view_tiles_x - 1, (clip.right - 1) >> 5);
    int32_t y_start = (std::max)(0, (clip.top - 129) >> 5);
    int32_t y_end = (std::min)(this->view_tiles_y + 4, ((clip.bottom + 126) >> 5) + 1);

    // Построить статический буфер для всего поля (x, высоты, UV, mode, dirt —
    // пересчитываются только при изменении размера поля).
    GetTerrainGL3().BuildStaticBuffer(this->view_tiles_x, this->view_tiles_y + 4);

    for (int32_t y = y_start; y < y_end; y++) {
        int32_t tile_y = y + this->view_y;
        int32_t h_idx = (y + 3) * h_row + 3;
        int32_t h_idx2 = h_idx + h_row;
        int32_t row_cell = tile_y * this->map_width;
        for (int32_t x = x_max; x >= x_min; x--) {
            int32_t h1 = this->tile_corner_y[x + h_idx];
            int32_t h2 = this->tile_corner_y[x + h_idx + 1];
            int32_t h3 = this->tile_corner_y[x + h_idx2];
            int32_t h4 = this->tile_corner_y[x + h_idx2 + 1];
            if ((h1 >= clip.bottom && h2 >= clip.bottom) || (h3 < clip.top && h4 < clip.top)) {
                continue;
            }
            int32_t tile_x = x + this->view_x;
            int32_t tx = x;
            int32_t ty = y;
            int32_t tile_index = ty * this->view_tiles_x + tx;

            bool in_playable = has_border
                ? (tile_x >= 8 && tile_x < this->map_width - 8 && tile_y >= 8 && tile_y < this->map_height - 8)
                : (tile_x >= 0 && tile_x + 1 < this->map_width && tile_y >= 0 && tile_y + 1 < this->map_height);

            if (!in_playable) {
                GfxTerrainTile tt{};
                tt.x0 = x * 0x20;
                tt.x1 = (x + 1) * 0x20;
                tt.h0 = h1;  tt.h1 = h2;
                tt.h2 = h3;  tt.h3 = h4;
                tt.mode = 1;
                tt.dirt_variant = -1;
                GetTerrainGL3().UpdateStaticTile(tx, ty, tt);
                GetTerrainGL3().DrawTileIndexed(tile_index, 0, 0, 0, 0);
                continue;
            }

            int32_t cell = tile_x + row_cell;
            int32_t cell2 = cell + this->map_width;
            uint16_t land_val = landscape[cell];
            uint16_t tile_id = land_val & LandscapeTile::CLIENT_TERRAIN_MASK;
            int32_t ter_type = tile_id >> 6;
            int32_t ter_var = (tile_id >> 4) & 3;
            bool animated = ter_type >= 8 && ter_type < 12;
            if (animated) {
                int32_t frame = (ter_type + (tile_x + 1) * tile_y + (this->anim_tick >> 2)) & 3;
                if (g_Animation == 0) {
                    frame = 0;
                }
                ter_type = frame + 8;
            }
            int32_t subtile_orig = (int32_t)(tile_id & 0xF);
            int32_t l1 = f18map[cell];
            int32_t l2 = f18map[cell + 1];
            int32_t l3 = f18map[cell2];
            int32_t l4 = f18map[cell2 + 1];
            if (lit_pass) {
                // Динамический свет (молнии/вспышки): min(corner_light, f18map),
                // как в CPU RedrawLitTerrain.
                int32_t vis_idx = x + 3 + (y + 3) * h_row;
                int32_t vis_idx2 = vis_idx + h_row;
                l1 = (std::min)(l1, (int32_t)this->corner_light[vis_idx]);
                l2 = (std::min)(l2, (int32_t)this->corner_light[vis_idx + 1]);
                l3 = (std::min)(l3, (int32_t)this->corner_light[vis_idx2]);
                l4 = (std::min)(l4, (int32_t)this->corner_light[vis_idx2 + 1]);
            }

            // Обновить статические данные тайла (x0, h0-h3, mode, dirt).
            GfxTerrainTile tt{};
            tt.x0 = x * 0x20;
            tt.x1 = (x + 1) * 0x20;
            tt.h0 = h1;  tt.h1 = h2;
            tt.h2 = h3;  tt.h3 = h4;
            tt.tileset = ter_type;
            tt.variant = ter_var;
            tt.subtile = subtile_orig;
            if ((land_val & LandscapeTile::SCORCHED_OR_IMP_FLAG) != 0 && !animated) {
                tt.mode = 2;
                tt.dirt_variant = (tile_x + tile_y * 5) & 3;
            } else {
                tt.mode = 0;
                tt.dirt_variant = -1;
            }
            GetTerrainGL3().UpdateStaticTile(tx, ty, tt);

            // Отрисовать с динамическим освещением (только l0-l3 передаются каждый кадр).
            GetTerrainGL3().DrawTileIndexed(tile_index, l1, l2, l3, l4);
        }
    }
}

// 405399 (client: 405434)
void VisPlayingArea::DrawTerrainAnimated(int32_t arg) {
    Rect clip;
    GetClipRect(&clip);
    if (clip.IsRectEmpty()) {
        return;
    }
    int32_t y_off = (this->tile_scroll_y + arg) * 0x20;
    int32_t h_row = this->view_tiles_x + 7;
    int32_t map_x_min = (std::max)(0, clip.left >> 5);
    int32_t map_x_max = (std::min)(this->view_tiles_x - 1, (clip.right - 1) >> 5);
    int32_t y_start = (std::max)(0, (clip.top - y_off - 129) >> 5);
    int32_t y_end = (std::min)(this->view_tiles_y + 4, ((clip.bottom - y_off + 126) >> 5) + 1);
    for (int32_t y = y_start; y < y_end; y++) {
        int32_t tile_y = y + this->view_y;
        int32_t h_base = (y + 3) * h_row + 3;
        for (int32_t map_x = map_x_max; map_x >= map_x_min; map_x--) {
            int32_t x = map_x - this->tile_scroll_x;
            if (x < 0) {
                x += this->view_tiles_x;
            }
            int32_t tile_x = x + this->view_x;
            if (!this->IsAnimatedWaterTile(tile_x, tile_y, true)) {
                continue;
            }
            int32_t h_idx = x + h_base;
            int32_t h1 = this->tile_corner_y[h_idx] + y_off;
            int32_t h2 = this->tile_corner_y[h_idx + 1] + y_off;
            int32_t h_idx2 = h_idx + h_row;
            int32_t h3 = this->tile_corner_y[h_idx2] + y_off;
            int32_t h4 = this->tile_corner_y[h_idx2 + 1] + y_off;
            if ((h1 >= clip.bottom && h2 >= clip.bottom) || (h3 < clip.top && h4 < clip.top)) {
                continue;
            }
            uint8_t* tile_data = nullptr;
            uint16_t* pal = nullptr;
            int32_t l1 = 0;
            int32_t l2 = 0;
            int32_t l3 = 0;
            int32_t l4 = 0;
            if (!this->ResolveTerrainTile(tile_x, tile_y, tile_data, pal, l1, l2, l3, l4)) {
                continue;
            }
            if (h1 == h2 && h3 == h4 && h1 + 0x20 == h3) {
                DrawFlatTile(map_x * 0x20, h1, l1, l2, l3, l4, tile_data, pal);
            } else {
                DrawDeformedTile(map_x * 0x20, (map_x + 1) * 0x20, h1, h2, h3, h4,
                                 l1, l2, l3, l4, tile_data, pal);
            }
        }
    }
}

// 40587b (client: 405908)
void VisPlayingArea::DrawTerrainScrolled(int32_t arg) {
    Rect clip;
    GetClipRect(&clip);
    if (clip.IsRectEmpty()) {
        return;
    }
    int32_t y_off = (this->tile_scroll_y + arg) * 0x20;
    int32_t h_row = this->view_tiles_x + 7;
    int32_t map_x_min = (std::max)(0, clip.left >> 5);
    int32_t map_x_max = (std::min)(this->view_tiles_x - 1, (clip.right - 1) >> 5);
    int32_t y_start = (std::max)(0, (clip.top - y_off - 129) >> 5);
    int32_t y_end = (std::min)(this->view_tiles_y + 4, ((clip.bottom - y_off + 126) >> 5) + 1);
    for (int32_t y = y_start; y < y_end; y++) {
        int32_t tile_y = y + this->view_y;
        int32_t h_idx = (y + 3) * h_row + 3;
        int32_t h_idx2 = h_idx + h_row;
        for (int32_t map_x = map_x_max; map_x >= map_x_min; map_x--) {
            int32_t x = map_x - this->tile_scroll_x;
            if (x < 0) {
                x += this->view_tiles_x;
            }
            int32_t tile_x = x + this->view_x;
            int32_t h1 = this->tile_corner_y[x + h_idx] + y_off;
            int32_t h2 = this->tile_corner_y[x + h_idx + 1] + y_off;
            int32_t h3 = this->tile_corner_y[x + h_idx2] + y_off;
            int32_t h4 = this->tile_corner_y[x + h_idx2 + 1] + y_off;
            if ((h1 >= clip.bottom && h2 >= clip.bottom) || (h3 < clip.top && h4 < clip.top)) {
                continue;
            }
            uint8_t* tile_data = nullptr;
            uint16_t* pal = nullptr;
            int32_t l1 = 0;
            int32_t l2 = 0;
            int32_t l3 = 0;
            int32_t l4 = 0;
            if (!this->ResolveTerrainTile(tile_x, tile_y, tile_data, pal, l1, l2, l3, l4)) {
                continue;
            }
            if (h1 == h2 && h3 == h4 && h1 + 0x20 == h3) {
                DrawFlatTile(map_x * 0x20, h1, l1, l2, l3, l4, tile_data, pal);
            } else {
                DrawDeformedTile(map_x * 0x20, (map_x + 1) * 0x20, h1, h2, h3, h4,
                                 l1, l2, l3, l4, tile_data, pal);
            }
        }
    }
}

// 405d0e (client: 405d9b)
void VisPlayingArea::RedrawLitTerrain() {
    Rect clip;
    GetClipRect(&clip);
    if (clip.IsRectEmpty()) {
        return;
    }
    int32_t h_row = this->view_tiles_x + 7;
    int32_t x_min = (std::max)(0, clip.left >> 5);
    int32_t x_max = (std::min)(this->view_tiles_x - 1, (clip.right - 1) >> 5);
    int32_t y_start = (std::max)(0, (clip.top - 129) >> 5);
    int32_t y_end = (std::min)(this->view_tiles_y + 4, ((clip.bottom + 126) >> 5) + 1);
    for (int32_t y = y_start; y < y_end; y++) {
        int32_t tile_y = y + this->view_y;
        int32_t h_idx = (y + 3) * h_row + 3;
        int32_t h_idx2 = h_idx + h_row;
        for (int32_t x = x_max; x >= x_min; x--) {
            int32_t tile_x = x + this->view_x;
            int32_t vis_idx = x + h_idx;
            int32_t vis_idx2 = x + h_idx2;
            int32_t l1 = this->corner_light[vis_idx];
            int32_t l2 = this->corner_light[vis_idx + 1];
            int32_t l3 = this->corner_light[vis_idx2];
            int32_t l4 = this->corner_light[vis_idx2 + 1];
            if (l1 + l2 + l3 + l4 == 0x3FC) {
                continue;
            }
            int32_t h1 = this->tile_corner_y[vis_idx];
            int32_t h2 = this->tile_corner_y[vis_idx + 1];
            int32_t h3 = this->tile_corner_y[vis_idx2];
            int32_t h4 = this->tile_corner_y[vis_idx2 + 1];
            if ((h1 >= clip.bottom && h2 >= clip.bottom) || (h3 < clip.top && h4 < clip.top)) {
                continue;
            }
            uint8_t* tile_data = nullptr;
            uint16_t* pal = nullptr;
            int32_t fl1 = 0;
            int32_t fl2 = 0;
            int32_t fl3 = 0;
            int32_t fl4 = 0;
            if (!this->ResolveTerrainTile(tile_x, tile_y, tile_data, pal, fl1, fl2, fl3, fl4)) {
                continue;
            }
            l1 = (std::min)(l1, fl1);
            l2 = (std::min)(l2, fl2);
            l3 = (std::min)(l3, fl3);
            l4 = (std::min)(l4, fl4);
            if (h1 == h2 && h3 == h4 && h1 + 0x20 == h3) {
                DrawFlatTile(x * 0x20, h1, l1, l2, l3, l4, tile_data, pal);
            } else {
                DrawDeformedTile(x * 0x20, (x + 1) * 0x20, h1, h2, h3, h4, l1, l2, l3, l4, tile_data, pal);
            }
        }
    }
}

// 406f7b (client: 406fea)
void VisPlayingArea::RenderWorldFrame() {
    MainWindow* wnd = GetMainWindow();
    if (wnd->dialogsMask != DIALOG_MASK_INGAME || this->scenario == nullptr) {
        return;
    }

    Rect clip_rect;
    Rect local_rect;
    std::vector<uint32_t> dummy_arr;

    this->gap_0xa90++;
    this->ClientRectToScreen(&local_rect, this->rect);
    this->UpdateAmbientSounds();
    // SCROLL_part1/part2 hooks (4070F6/4073C9): rate-limit the world scroll
    // to g_scrollintv milliseconds between steps
    {
        static uint32_t tangar_last_scroll_time = 0;
        uint32_t now = GetTicksMs();
        if (now - tangar_last_scroll_time < tangar_cfg::g_scrollintv) {
            this->scroll_dx = 0;
            this->scroll_dy = 0;
        } else if (this->scroll_dx != 0 || this->scroll_dy != 0) {
            tangar_last_scroll_time = now;
        }
    }
    if (abs(this->scroll_dx) >= this->view_tiles_x / 2 || abs(this->scroll_dy) >= this->view_tiles_y / 2) {
        this->force_full_redraw = 1;
    }
    this->view_x += this->scroll_dx;
    this->view_y += this->scroll_dy;
    int32_t clamp_min_x = this->ScrollMinX();
    int32_t clamp_max_x = (std::max)(clamp_min_x, this->ScrollMaxX());
    int32_t clamp_min_y = this->ScrollMinY();
    int32_t clamp_max_y = (std::max)(clamp_min_y, this->ScrollMaxY());
    if (this->view_x < clamp_min_x) {
        this->view_x = clamp_min_x;
    } else if (this->view_x > clamp_max_x) {
        this->view_x = clamp_max_x;
    }
    if (this->view_y < clamp_min_y) {
        this->view_y = clamp_min_y;
    } else if (this->view_y > clamp_max_y) {
        this->view_y = clamp_max_y;
    }
    int32_t view_moved;
    if (this->view_x == this->prev_view_x && this->view_y == this->prev_view_y) {
        view_moved = 0;
    } else {
        view_moved = 1;
    }
    this->MakeHeightCells();
    this->RebuildWorldGrids();
    this->dirty_rect.IntersectRect(&this->dirty_rect, &local_rect);
    if (view_moved != 0) {
        this->dirty_rect = local_rect;
    }
    if (this->full_redraw_requested != 0) {
        this->dirty_rect = local_rect;
        this->full_redraw_requested = 0;
    }
    uint32_t anim_redraw = this->anim_tick - this->anim_redraw_tick > 3;
    if (anim_redraw != 0) {
        this->anim_redraw_tick = this->anim_tick;
    }
    VisInvBase* child2 = (VisInvBase*)this->FindChild(MAP_CHILD_BAG);
    CVisualObject* child3 = this->FindChild(MAP_CHILD_SPELL_BOOK);
    Rect childs_rect(0, 0, 0, 0);
    uintptr_t childs_size = reinterpret_cast<uintptr_t>(child2) + reinterpret_cast<uintptr_t>(child3) + static_cast<uintptr_t>(IntSize(this->msglog.text));
    if (child2 != nullptr) {
        childs_rect |= child2->GetRect();
    }
    if (child3 != nullptr) {
        childs_rect |= child3->GetRect();
    }
    if (childs_size != this->cached_msg_count) {
        this->dirty_rect = local_rect;
    }
    if (child2 != nullptr && child2->HasAnimatingCells() != 0) {
        this->dirty_rect = local_rect;
    }
    g_mousept.Update();
    // --- Игровая область: единственная точка диспетча CPU vs GPU.
    if (GfxGpuRenderingEnabled()) {
        this->RenderGameAreaGPU(anim_redraw);
    } else {
        this->RenderGameAreaCPU(anim_redraw);
    }
    // clip_rect для UI: игровая область управляет своим локальным clip_rect,
    // поэтому обновляем сохранённый прямоугольник перед отрисовкой UI.
    GetClipRect(&clip_rect);
    // GPU: GUI-FBO очищается каждый кадр (BeginGuiFrame), поэтому грань правой
    // панели (panel_draws ниже) должна перерисовываться каждый кадр. Clip=
    // dirty_rect на статичных кадрах пуст → грань исчезает → мерцание. На GPU
    // клип = local_rect (всегда покрывает 16px-колонку грани у правого края
    // игровой области). CPU-путь не меняется: back surface persistent, клип=
    // dirty_rect (грань доживается с предыдущего кадра).
    const bool gpu_panel_ui = GfxGpuRenderingEnabled();
    if (!gpu_panel_ui) {
        LockBackSurface();
    }
    SetClipRect(gpu_panel_ui ? local_rect : this->dirty_rect);

    if (child3 != nullptr) {
        FillRectColorSimple(local_rect.left, child3->GetRect().top + 2, local_rect.right, local_rect.bottom, 0);
    } else if (child2 != nullptr) {
        FillRectColorSimple(local_rect.left, child2->GetRect().top + 2, local_rect.right, local_rect.bottom, 0);
    }
    // Правые панели-фоны (crystall/cmdbarl/headsl/textbackl/humanbackl/extra)
    // мигрируют в GUI-слой (gui_fbo) через SpriteGL3, когда terrain GL3
    // инициализирован; иначе CPU-путь в surf1_buf. Паритет:
    // CBmp64::DrawSubRectMasked == SpriteGL3::DrawBmpSubRectMasked (пиксель 0 =
    // ключ прозрачности). Список отрисовки строим один раз (включая A2CLIENT
    // gap-логику), затем рисуем в нужный таргет.
    struct PanelDraw { CBmp64* bmp; int32_t x, y, l, t, r, b; };
    std::vector<PanelDraw> panel_draws;
    panel_draws.push_back({g_bmp_crystall, local_rect.right - 0x10, local_rect.top, 0, 0, 0x10, 0x9e});
    uint32_t top_panel_kind = (uint32_t)(this->selected_object_count == 0) | (this->selection_flags & SEL_NON_CONTROLLABLE);
    if (top_panel_kind == 0) {
        panel_draws.push_back({g_bmp_cmdbarl, local_rect.right - 0x10, local_rect.top + 0x9e, 0, 0, 0x10, 0x50});
    } else {
        panel_draws.push_back({g_bmp_headsl, local_rect.right - 0x10, local_rect.top + 0x9e, 0, 0, 0x10, 0x50});
    }
    int32_t info_mode = wnd->vis_charinfo->info_mode;
    if (info_mode == 0) {
        panel_draws.push_back({g_bmp_textbackl, local_rect.right - 0x10, local_rect.top + 0xee, 0, 0, 0x10, 0xf2});
    } else {
        panel_draws.push_back({g_bmp_humanbackl, local_rect.right - 0x10, local_rect.top + 0xee, 0, 0, 0x10, 0xf2});
    }
    int32_t sidestatus_h = wnd->vis_sidestatus->GetRect().Height();
    int32_t charinfo_h = wnd->vis_charinfo->GetRect().Height();
    uint32_t panel_cmp = charinfo_h <= sidestatus_h;
    {
        int32_t gap_top = local_rect.top + 480;
        int32_t gap_end = (panel_cmp != 0) ? (local_rect.bottom - charinfo_h) : local_rect.bottom;
        int32_t gap = gap_end - gap_top;
        int32_t top_used = 0;
        if (g_bmp_extra800l != nullptr && gap >= g_bmp_extra800l->GetHeight(0)) {
            panel_draws.push_back({g_bmp_extra800l, local_rect.right - 0x10, gap_top, 0, 0, 0x10, g_bmp_extra800l->GetHeight(0)});
            top_used = g_bmp_extra800l->GetHeight(0);
        } else if (g_bmp_extra1024l != nullptr && gap >= g_bmp_extra1024l->GetHeight(0)) {
            panel_draws.push_back({g_bmp_extra1024l, local_rect.right - 0x10, gap_top, 0, 0, 0x10, g_bmp_extra1024l->GetHeight(0)});
            top_used = g_bmp_extra1024l->GetHeight(0);
        }
        if (panel_cmp != 0) {
            int32_t rem = gap - top_used;
            if (g_bmp_extra800l != nullptr && rem >= g_bmp_extra800l->GetHeight(0)) {
                int32_t h = g_bmp_extra800l->GetHeight(0);
                panel_draws.push_back({g_bmp_extra800l, local_rect.right - 0x10, gap_end - h, 0, 0, 0x10, h});
            } else if (g_bmp_extra1024l != nullptr && rem >= g_bmp_extra1024l->GetHeight(0)) {
                int32_t h = g_bmp_extra1024l->GetHeight(0);
                panel_draws.push_back({g_bmp_extra1024l, local_rect.right - 0x10, gap_end - h, 0, 0, 0x10, h});
            }
            // Tangar info_panel_left_sprite (40A939): lower text strip pinned to bottom.
            panel_draws.push_back({g_bmp_textbackl, local_rect.right - 0x10, gap_end, 0, 0, 0x10, charinfo_h});
        }
    }
    {
    RenderScope scope(RenderLayer::Gui);
    for (const PanelDraw& pd : panel_draws) {
        // CBmp64::DrawSubRectMasked маршрутизирует через GetRenderPipeline():
        // в RenderScope(Gui) на GPU это GUI-FBO, на CPU — back surface.
        pd.bmp->DrawSubRectMasked(pd.x, pd.y, pd.l, pd.t, pd.r, pd.b);
    }
    }
    SetClipRect(local_rect);
    TakeDamage::DrawDamages(&this->damage_labels);
    // msglog.Draw() перенесён в текстовый GPU-проход ниже (GUI-FBO).
    this->fps_frames++;
    uint32_t now = GetTicksMs();
    if (this->fps_last_tick == 0) {
        this->fps_last_tick = now;
    }
    this->fps_time_ms += now - this->fps_last_tick;
    this->fps_last_tick = now;
    if ((uint32_t)this->fps_time_ms > 1000) {
        this->fps = ((double)(uint32_t)this->fps_frames * 1000.0) / (double)(uint32_t)this->fps_time_ms;
        this->fps_time_ms -= 1000;
        this->fps_frames = 0;
    }
    // --- Текстовая группа (fps/time/stopwatch, net stats) → GUI-слой ---
    // GPU-текст рисуется через SpriteGL3 в текущий render target;
    // фон net stats — DrawRect (в GUI-FBO) вместо FillRectColorSimple (CPU).
    {
    RenderScope scope(RenderLayer::Gui);
    this->msglog.Draw(); // чат/лог: текст в тот же GUI-FBO (GPU-ветка шрифта)
    auto info_fill = [&](int32_t l, int32_t t, int32_t r, int32_t b, uint32_t clr) {
        FillRectColorSimple(l, t, r, b, clr);
    };
    {
        // Tangar INFO_fps: config-gated fps/time rows replace the retail
        // g_ShowFps box (patch hook 40AAF5..40ABDA).
        int32_t info_top = local_rect.top + 16;
        if (tangar_cfg::r_fps) {
            char fps_buf[32];
            sprintf(fps_buf, "%3.1f", this->fps);
            g_font1->DrawTextWithShadow(local_rect.right - 136, info_top, "fps:", CGameFont::ALIGN_LEFT_TOP, clrsh_TechBlack, 1);
            g_font1->DrawTextWithShadow(local_rect.right - 86, info_top, fps_buf, CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
            info_top += 16;
        }
        if (tangar_cfg::r_time) {
            time_t now = time(NULL);
            struct tm tmv = {};
            if (A2LocalTime(now, &tmv)) {
                char time_buf[32];
                sprintf(time_buf, "%02u:%02u:%02u", tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
                g_font1->DrawTextWithShadow(local_rect.right - 136, info_top, "time:", CGameFont::ALIGN_LEFT_TOP, clrsh_TechBlack, 1);
                g_font1->DrawTextWithShadow(local_rect.right - 86, info_top, time_buf, CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
            }
            info_top += 16;
        }
        Rect dlg_icon_rc = this->GetCampaignDialogIconRect();
        if (!dlg_icon_rc.IsRectEmpty()) {
            const auto& dialogs = ActiveCampaign().client_mission_dialogs;
            int32_t unread_count = 0;
            for (const CampaignMissionDialogEntry& entry : dialogs) {
                if (entry.unread) {
                    unread_count++;
                }
            }
            Point mouse_pt(g_mousept.GetX(), g_mousept.GetY());
            const bool hovered = dlg_icon_rc.PtInRect(mouse_pt) != 0;
            const uint32_t since_notify = GetTicksMs() - ActiveCampaign().client_last_dialog_notify_ms;
            const bool pulse = (unread_count > 0 && since_notify < 4000u && ((since_notify / 250u) & 1u) == 0);

            uint32_t bg_clr = hovered ? GetColorRGB(48, 38, 22) : GetColorRGB(24, 20, 14);
            uint32_t border_clr = (unread_count > 0 || hovered)
                ? (pulse ? GetColorRGB(255, 240, 128) : GetColorRGB(224, 184, 72))
                : GetColorRGB(128, 108, 68);
            info_fill(dlg_icon_rc.left, dlg_icon_rc.top, dlg_icon_rc.right, dlg_icon_rc.bottom, border_clr);
            info_fill(dlg_icon_rc.left + 2, dlg_icon_rc.top + 2, dlg_icon_rc.right - 2, dlg_icon_rc.bottom - 2, bg_clr);

            if (this->campaign_dialog_icon_sprite == nullptr) {
                this->campaign_dialog_icon_sprite = new CSprite256("graphics\\interface\\subobj.256");
                this->campaign_dialog_icon_sprite->ResetPalette(1, 1, 0);
            }
            if (this->campaign_dialog_icon_sprite != nullptr) {
                int32_t frame = (unread_count > 0) ? 0 : 1;
                int32_t sw = this->campaign_dialog_icon_sprite->GetWidth(frame);
                int32_t sh = this->campaign_dialog_icon_sprite->GetHeight(frame);
                if (sw <= 0) {
                    sw = 24;
                }
                if (sh <= 0) {
                    sh = 24;
                }
                int32_t ix = dlg_icon_rc.left + (dlg_icon_rc.Width() - sw) / 2;
                int32_t iy = dlg_icon_rc.top + (dlg_icon_rc.Height() - sh) / 2;
                this->campaign_dialog_icon_sprite->Draw(ix, iy, frame, 0, 0);
            }
            if (unread_count > 0) {
                char badge[16];
                snprintf(badge, sizeof(badge), "%d", unread_count);
                g_font1->DrawTextWithShadow(dlg_icon_rc.right - 4, dlg_icon_rc.bottom - 14, badge, CGameFont::ALIGN_RIGHT, clrsh_GoldenFizz, 1);
            }
        }
    }
    if (wnd->sessionMode == SESSION_SINGLEPLAYER && g_ShowNetStats != 0) {
        NetClientPeer* client = g_Director->net_local.GetClientByPlayerID(0);
        if (client != nullptr) {
            uint32_t uid = client->GetUid();
            ConnStatInfo* stat;
            if (MapLookup(g_Director->net_local.client_stat, uid, stat)) {
                info_fill(local_rect.right - 0xb4, local_rect.top + 0x1e, local_rect.right - 0x1e, local_rect.top + 0x69,
                    GetColorRGB(8, 8, 8));
                g_font1->DrawTextWithShadow(local_rect.right - 0x69, local_rect.top + 0x23, txt_patch.GetLine(74), CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 1);
                std::string str;
                int32_t speed = 0;
                if (stat->time != 0) {
                    speed = (int32_t)stat->total_bytes / (int32_t)stat->time;
                }
                str = StrFormat("%s %d %s", txt_patch.GetLine(75), stat->cur_bs, txt_patch.GetLine(61));
                g_font1->DrawTextWithShadow(local_rect.right - 0xaf, local_rect.top + 0x34, str.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
                str = StrFormat("%s %d %s", txt_patch.GetLine(76), speed, txt_patch.GetLine(61));
                g_font1->DrawTextWithShadow(local_rect.right - 0xaf, local_rect.top + 0x45, str.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
                str = StrFormat("%s %d %s", txt_patch.GetLine(77), stat->max_bs, txt_patch.GetLine(61));
                g_font1->DrawTextWithShadow(local_rect.right - 0xaf, local_rect.top + 0x56, str.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 1);
            }
        }
    }

    }
    SetClipRect(clip_rect);
    CVisualObject::Draw();
    if (!gpu_panel_ui) {
        UnlockBackSurface();
    }
    this->UpdateMapCursor();
    if (childs_size == this->cached_msg_count) {
        this->dirty_rect.SubtractRect(&this->dirty_rect, &childs_rect);
        if (!childs_rect.IsRectEmpty()) {
            gfxFlushRect(childs_rect);
        }
    }
    this->cached_msg_count = childs_size;
    gfxFlushRect(this->dirty_rect);
    Rect fps_area;
    Rect fps_flush(0x168, 0, 0x1c2, 0x18);
    Rect net_flush(300, 0x1e, 0x1c2, 0x69);
    if (g_ShowFps != 0) {
        gfxFlushRect(fps_flush);
    }
    if (g_ShowNetStats != 0 && wnd->sessionMode == SESSION_SINGLEPLAYER) {
        gfxFlushRect(net_flush);
    }
    this->force_full_redraw = 0;
    this->scroll_dx = 0;
    this->scroll_dy = 0;
    this->prev_view_x = this->view_x;
    this->prev_view_y = this->view_y;
}

void VisPlayingArea::RenderGameAreaCPU(uint32_t anim_redraw) {
    Rect clip_rect;
    LockTerrainSurface();
    GetClipRect(&clip_rect);
    if (this->force_full_redraw != 0) {
        SetClipRect(0, 0, this->view_tiles_x << 5, this->view_tiles_y << 5);
        this->DrawTerrainFull();
        this->tile_scroll_y = 0;
        this->tile_scroll_x = 0;
    } else if (this->scroll_dx != 0 || this->scroll_dy != 0) {
        int32_t old_tx = this->tile_scroll_x;
        int32_t old_ty = this->tile_scroll_y;
        this->tile_scroll_x += this->scroll_dx;
        if (this->tile_scroll_x < 0) {
            this->tile_scroll_x += this->view_tiles_x;
        }
        if (this->tile_scroll_x >= this->view_tiles_x) {
            this->tile_scroll_x -= this->view_tiles_x;
        }
        this->tile_scroll_y += this->scroll_dy;
        if (this->tile_scroll_y < 0) {
            this->tile_scroll_y += this->view_tiles_y;
        }
        if (this->tile_scroll_y >= this->view_tiles_y) {
            this->tile_scroll_y -= this->view_tiles_y;
        }
        Rect rc1;
        Rect rc2;
        Rect rc3;
        Rect rc4;
        if (this->scroll_dx != 0) {
            rc1.SetRect(old_tx << 5, 0, this->tile_scroll_x << 5, this->tile_scroll_y << 5);
            rc2.SetRect(old_tx << 5, this->tile_scroll_y << 5, this->tile_scroll_x << 5, this->view_tiles_y << 5);
            rc1.NormalizeRect();
            rc2.NormalizeRect();
            if (abs(this->tile_scroll_x - old_tx) < this->view_tiles_x / 2) {
                if (!rc1.IsRectEmpty()) {
                    SetClipRect(rc1);
                    this->DrawTerrainScrolled(-this->view_tiles_y);
                }
                if (!rc2.IsRectEmpty()) {
                    SetClipRect(rc2);
                    this->DrawTerrainScrolled(0);
                }
            } else {
                rc3.SetRect(0, rc1.TopLeft().y, rc1.TopLeft().x, rc1.BottomRight().y);
                if (!rc3.IsRectEmpty()) {
                    SetClipRect(rc3);
                    this->DrawTerrainScrolled(-this->view_tiles_y);
                }
                rc3.SetRect(rc1.BottomRight().x, rc1.TopLeft().y, this->view_tiles_x << 5, rc1.BottomRight().y);
                if (!rc3.IsRectEmpty()) {
                    SetClipRect(rc3);
                    this->DrawTerrainScrolled(-this->view_tiles_y);
                }
                rc3.SetRect(0, rc2.TopLeft().y, rc2.TopLeft().x, rc2.BottomRight().y);
                if (!rc3.IsRectEmpty()) {
                    SetClipRect(rc3);
                    this->DrawTerrainScrolled(0);
                }
                rc3.SetRect(rc2.BottomRight().x, rc2.TopLeft().y, this->view_tiles_x << 5, rc2.BottomRight().y);
                if (!rc3.IsRectEmpty()) {
                    SetClipRect(rc3);
                    this->DrawTerrainScrolled(0);
                }
            }
        }
        if (this->scroll_dy != 0) {
            rc1.SetRect(0, old_ty << 5, this->view_tiles_x << 5, this->tile_scroll_y << 5);
            rc1.NormalizeRect();
            if (abs(this->tile_scroll_y - old_ty) < this->view_tiles_y / 2) {
                SetClipRect(rc1);
                if (this->scroll_dy < 0) {
                    this->DrawTerrainScrolled(0);
                } else {
                    this->DrawTerrainScrolled(-this->view_tiles_y);
                }
            } else {
                rc2.SetRect(0, 0, this->view_tiles_x << 5, rc1.TopLeft().y);
                if (!rc2.IsRectEmpty()) {
                    SetClipRect(rc2);
                    this->DrawTerrainScrolled(-this->view_tiles_y);
                }
                rc2.SetRect(0, rc1.BottomRight().y, this->view_tiles_x << 5, this->view_tiles_y << 5);
                if (!rc2.IsRectEmpty()) {
                    SetClipRect(rc2);
                    this->DrawTerrainScrolled(0);
                }
            }
        }
    } else {
        if (anim_redraw != 0 && g_Animation != 0) {
            int32_t split_y = this->tile_scroll_y << 5;
            int32_t full_w = this->view_tiles_x << 5;
            int32_t full_h = this->view_tiles_y << 5;
            if (split_y < full_h) {
                SetClipRect(0, split_y, full_w, full_h);
                this->DrawTerrainAnimated(0);
            }
            if (split_y > 0) {
                SetClipRect(0, 0, full_w, split_y);
                this->DrawTerrainAnimated(-this->view_tiles_y);
            }
        }
    }
    SetClipRect(clip_rect);
    UnlockTerrainSurface();
    g_mousept.Update();
    SetClipRect(this->dirty_rect);
    CopyScreenBlock(this->tile_scroll_x, this->tile_scroll_y, this->view_tiles_x << 5, this->view_tiles_y << 5);
    SetClipRect(clip_rect);
    g_mousept.Update();
    LockBackSurface();
    GetClipRect(&clip_rect);
    SetClipRect(this->dirty_rect);
    if (this->lightning_active != 0 && (g_VideoOptionFlags & 2) == 0 && g_Lightning != 0) {
        this->RedrawLitTerrain();
    }
    this->DrawWorldEntitiesCPU(clip_rect);
    SetClipRect(clip_rect);
    UnlockBackSurface();
    g_mousept.Update();
}

void VisPlayingArea::RenderGameAreaGPU(uint32_t anim_redraw) {
    (void)anim_redraw;
    Rect clip_rect;
    GetClipRect(&clip_rect);
    // --- rawgl3: begin shader terrain frame (one per RenderWorldFrame).
    GetTerrainGL3().BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom, clip_rect);

    // Force terrain draw every frame when GPU renderer is active, so the
    // terrain FBO is always populated even on static frames.
    SetClipRect(0, 0, this->view_tiles_x << 5, this->view_tiles_y << 5);
    this->DrawTerrainFullGPU();
    SetClipRect(clip_rect);
    g_mousept.Update();
    SetClipRect(this->dirty_rect);
    // Динамическое освещение ландшафта (молнии/вспышки) учитывается прямо
    // в DrawTerrainFullGPU при формировании инстансов (см. lit_pass).
    // --- rawgl3: flush queued tile instances into the terrain FBO.
    GetTerrainGL3().EndFrame(nullptr, g_ScreenSize.right, g_ScreenSize.bottom);
    // GPU-сущности (тени + спрайты) рисуются в тот же terrain FBO поверх тайлов,
    // в правильном порядке: тень объекта → спрайт объекта → тень следующего …
    // render_fbo_ принудительно сбрасывается в terrain FBO (0): предыдущие
    // GUI-проходы (VisSideStatus/VisMiniMap/VisCharInfo и т.п.) могли оставить
    // его равным gui_fbo — тогда сущности рисовались бы в GUI-FBO и стирались
    // BeginGuiFrame ниже (мерцание персонажей/деревьев/построек при неподвижном
    // ландшафте).
    GetSpriteGL3().SetRenderTarget(0);
    GetSpriteGL3().BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);
    this->DrawWorldEntitiesGPU(clip_rect);
    GetSpriteGL3().EndFrame();
    // DistortMap-эффекты (CProjectile case 7): GPU-постпроход по terrain FBO.
    // Выполняется СРАЗУ после сущностей и ДО health bar / FOW: на CPU
    // RenderDistort идёт инлайн при отрисовке снарядов, то есть до health bar
    // и FOW, поэтому они не искажаются.
    GetTerrainGL3().ApplyDistortRequests();
    // Health bar + подписи: отдельный проход ПОСЛЕ distort (паритет с CPU —
    // health bar рисуются после distort и не искажаются молниями).
    GetSpriteGL3().BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);
    this->DrawWorldHealthBarsGPU();
    GetSpriteGL3().EndFrame();

    // FOW overlay поверх мира (как финальный проход в CPU DrawWorldEntitiesCPU).
    {
        const int32_t stride7 = this->view_tiles_x + 7;
        const int32_t clip_bottom = this->view_tiles_y << 5;
        for (int32_t ty = 0; ty < this->view_tiles_y + 4; ty++) {
            const int32_t base = 3 + (ty + 3) * stride7;
            for (int32_t tx = 0; tx < this->view_tiles_x; tx++) {
                const int32_t ci = tx + base;
                const int32_t t0 = this->corner_tile_kind[ci];
                const int32_t t1 = this->corner_tile_kind[ci + 1];
                const int32_t t2 = this->corner_tile_kind[ci + stride7];
                const int32_t t3 = this->corner_tile_kind[ci + stride7 + 1];
                if ((t0 | t1 | t2 | t3) == 0) continue;
                const int32_t h1 = this->tile_corner_y[ci];
                const int32_t h2 = this->tile_corner_y[ci + 1];
                const int32_t h3 = this->tile_corner_y[ci + stride7];
                const int32_t h4 = this->tile_corner_y[ci + stride7 + 1];
                if ((h1 >= clip_bottom && h2 >= clip_bottom) ||
                    (h3 < 0 && h4 < 0)) continue;
                GetTerrainGL3().DrawFowTileIndexed(ty * this->view_tiles_x + tx,
                                                   t0, t1, t2, t3);
            }
        }
        GetTerrainGL3().FlushFowOverlay();
    }
    // Рамка выделения: рисуется в gameplay-слой (terrain FBO) поверх мира,
    // как на CPU (рамка обрамляет выделенных юнитов на ландшафте). 1px белая.
    // Отдельный проход SpriteGL3 (BeginFrame/EndFrame) в terrain FBO.
    if (g_mousept.GetSelectState() != 0) {
        Rect sel = g_mousept.GetSelectFrame();
        sel.NormalizeRect();
        if (sel.Width() > 0 && sel.Height() > 0) {
            const uint16_t white = GetColorRGB(0xff, 0xff, 0xff);
            GetSpriteGL3().SetRenderTarget(0); // terrain FBO
            GetSpriteGL3().BeginFrame(g_ScreenSize.right, g_ScreenSize.bottom);
            GetSpriteGL3().DrawRect(sel.left, sel.top, sel.Width(), 1, white, 1.0f);
            GetSpriteGL3().DrawRect(sel.left, sel.bottom - 1, sel.Width(), 1, white, 1.0f);
            GetSpriteGL3().DrawRect(sel.left, sel.top, 1, sel.Height(), white, 1.0f);
            GetSpriteGL3().DrawRect(sel.right - 1, sel.top, 1, sel.Height(), white, 1.0f);
            GetSpriteGL3().EndFrame();
        }
    }
    // GUI-слой: отдельный RGBA8 FBO (прозрачный старт). GUI рисуется в него
    // через SpriteGL3 (SetRenderTarget), презентер композитит поверх terrain.
    // Tip/hint-окошко НЕ рисуется здесь: оно должно лежать поверх всего GUI
    // (правая панель, side status, char info, миникарта и т.д.), поэтому
    // отрисовывается в PresentFrameIfDirty после всех GUI-элементов (паритет
    // с CPU, где ComposePresentBuffer рисует hint последним через DrawOverlays).
    GetTerrainGL3().BeginGuiFrame();
    SetClipRect(clip_rect);
    g_mousept.Update();
}

void VisPlayingArea::DrawWorldEntitiesGPU(Rect& clip_rect) {
    int32_t tick = this->anim_tick;
    uint8_t* gfx_cells = this->scenario->GetObjectMap();
    uint16_t* landscape = this->scenario->GetLandscape();
    int32_t stride6 = this->view_tiles_x + 6;
    int32_t stride8 = this->view_tiles_x + 8;
    this->hit_count = 0;

    if (g_Shadows != 0) {
        for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
            int32_t row6 = (y + 3) * stride6 + 3;
            int32_t row8 = (y + 4) * stride8 + 4;
            for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
                CGameObject* obj = this->tile_structures[x + row6];
                if (obj != nullptr && obj->IsBlocked() < 2) {
                    uint32_t hgt = this->height_cells[x + row8];
                    obj->DrawShadowGPU(x, y, (int32_t)hgt);
                }
            }
        }
    }

    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        int32_t row6 = (y + 3) * stride6 + 3;
        int32_t row8 = (y + 4) * stride8 + 4;
        for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
            int32_t idx = x + row6;
            CGameObject* obj94 = this->tile_structures[idx];
            if (obj94 != nullptr && obj94->IsBlocked() < 2 && g_StructuresInfo[obj94->typeId]->flat != 0) {
                uint8_t light = this->tile_light[idx];
                uint32_t hgt = this->height_cells[x + row8];
                obj94->DrawGPU(x, y, (int32_t)light);
                StructureInfo* si = g_StructuresInfo[obj94->typeId];
                Rect sel = si->selection;
                sel.OffsetRect(obj94->mapBoundsLeft << 5,
                    ((obj94->mapBoundsTop + si->tile_height) - si->full_height) * 0x20 - hgt);
                if (obj94->IsBlocked() == 0) {
                    this->AddHitRect(&sel, obj94->unit_id);
                }
            }
        }
    }

    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        int32_t row6 = (y + 3) * stride6 + 3;
        for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
            int32_t idx = x + row6;
            CGameObject* obj9c = this->tile_special_units[idx];
            CGameObject* obj98 = this->tile_backpacks[idx];
            CUnit* fallen = static_cast<CUnit*>(this->tile_units[idx]);
            if (obj9c != nullptr && obj9c->IsBlocked() == 0) {
                uint8_t light = this->tile_light[idx];
                if (g_Shadows != 0) {
                    obj9c->DrawShadowGPU(x, y, (int32_t)light);
                }
                obj9c->DrawGPU(x, y, (int32_t)light);
            }
            // Draw unconscious/fallen ground units (death_state == 1, e.g. 0 HP) in the corpse
            // pass so standing units next to them render on top, while keeping them in tile_units
            // for hit-testing, health bars, and avoiding collisions with tile_special_units.
            if (fallen != nullptr && fallen->death_state != 0 && fallen->IsBlocked() == 0 &&
                (fallen->FindEffectTimer(0x20) < 0 || this->my_main_unit->SharesVisionWithUs(fallen->map_player->index) != 0)) {
                uint8_t light = this->tile_light[idx];
                UnitVFXInfo* vfx = g_VFX_info[fallen->typeId];
                Rect sel = vfx->selection;
                sel.OffsetRect(fallen->centerScreenX - vfx->center_x,
                    (fallen->centerScreenY - vfx->center_y) - fallen->terrainHeightOffset - fallen->z_pos);
                if (fallen->death_state < 2) {
                    this->AddHitRect(&sel, fallen->unit_id);
                }
                if (g_Shadows != 0) {
                    fallen->DrawShadowGPU(x, y, light);
                }
                fallen->DrawGPU(x, y, light);
            }
            if (obj98 != nullptr && obj98->IsBlocked() == 0) {
                uint8_t light = this->tile_light[idx];
                if (g_Shadows != 0) {
                    obj98->DrawShadowGPU(x, y, (int32_t)light);
                }
                obj98->DrawGPU(x, y, (int32_t)light);
            }
        }
    }

    const bool has_lightning = !this->lightning_cells.empty();
    const bool has_lightning_water = (g_Lightning != 0 && has_lightning);
    const bool has_light_override = !this->terrain_light_override_cells.empty();
    const double sun_tan = tan(this->scenario->GetRenderSunAngle());
    const int32_t sun_tanval = static_cast<int32_t>(sun_tan * 65536.0);

    for (int32_t y = -4; y < this->view_tiles_y + 8; y++) {
        bool y_inner = (y > -4 && y < this->view_tiles_y + 7);
        int32_t row6 = (y + 3) * stride6 + 3;
        int32_t row8 = (y + 4) * stride8 + 4;
        int32_t tile_y = y + this->view_y;
        bool y_in_map = (tile_y >= 0 && tile_y < this->map_height);
        bool y_in_map_quad = (tile_y >= 0 && tile_y + 1 < this->map_height);
        int32_t row_cell = this->map_width * tile_y;
        for (int32_t x = this->view_tiles_x + 3; x > -5; x--) {
            int32_t tile_x = x + this->view_x;
            bool in_map = (y_in_map && tile_x >= 0 && tile_x < this->map_width);
            bool in_map_quad = (y_in_map_quad && tile_x >= 0 && tile_x + 1 < this->map_width);
            int32_t cell = tile_x + row_cell;
            bool in_inner = (y_inner && x > -4 && x < this->view_tiles_x + 3);
            if (in_inner) {
                int32_t idx = x + row6;
                CUnit* unit = (CUnit*)this->tile_units[idx];
                CGameObject* bld = this->tile_structures[idx];
                if (bld != nullptr && bld->IsBlocked() < 2 && g_StructuresInfo[bld->typeId]->flat == 0) {
                    uint8_t light = this->tile_light[idx];
                    uint32_t hgt = this->height_cells[x + row8];
                    bld->DrawGPU(x, y, (int32_t)light);
                    StructureInfo* si = g_StructuresInfo[bld->typeId];
                    Rect sel = si->selection;
                    sel.OffsetRect(bld->mapBoundsLeft << 5,
                        ((bld->mapBoundsTop + si->tile_height) - si->full_height) * 0x20 - hgt);
                    if (bld->IsBlocked() == 0) {
                        this->AddHitRect(&sel, bld->unit_id);
                    }
                }
                if (unit != nullptr && unit->death_state == 0 && unit->IsBlocked() == 0 &&
                    (unit->FindEffectTimer(0x20) < 0 || this->my_main_unit->SharesVisionWithUs(unit->map_player->index) != 0)) {
                    uint8_t light = this->tile_light[idx];
                    UnitVFXInfo* vfx = g_VFX_info[unit->typeId];
                    Rect sel = vfx->selection;
                    sel.OffsetRect(unit->centerScreenX - vfx->center_x,
                        (unit->centerScreenY - vfx->center_y) - unit->terrainHeightOffset - unit->z_pos);
                    if (unit->death_state < 2) {
                        this->AddHitRect(&sel, unit->unit_id);
                    }
                    if (g_Shadows != 0) {
                        unit->DrawShadowGPU(x, y, (int32_t)light);
                    }
                    unit->DrawGPU(x, y, (int32_t)light);
                }
                if (has_lightning_water && in_map) {
                    uint16_t lkey = (x + this->view_x) | ((y + this->view_y) << 8);
                    uint32_t lval;
                    if (MapLookup(this->lightning_cells, lkey, lval)) {
                        int32_t terrain = (uint16_t)(landscape[cell] & LandscapeTile::CLIENT_TERRAIN_MASK) >> 6;
                        if (lval < 0x12 && terrain > 7 && terrain < 0xC) {
                            uint32_t hgt = this->height_cells[x + row8];
                            ProjectileInfo* proj = g_ProjectileInfos[8];
                            GetSpriteGL3().DrawSprite((x * 0x20 + 0x10) - proj->width / 2,
                                ((y * 0x20 + 0x10) - hgt) - proj->height / 2, (int32_t)(lval >> 1),
                                proj->GetSprite(), nullptr, 0, false);
                        }
                    }
                }
            }
            bool in_playable = this->IsMapEdgeEnabled()
                ? (tile_y >= 8 && tile_y < this->map_height - 8 && tile_x >= 8 && tile_x < this->map_width - 8)
                : in_map;
            uint8_t gfxb = in_playable ? gfx_cells[cell] : 0;
            if (gfxb != 0) {
                uint32_t hgt2 = this->height_cells[x + row8];
                gfxb--;
                if (gfxb < IntSize(g_GfxObjects) && g_GfxObjects[gfxb] != nullptr && this->IsGfxObjectHidden(gfxb, x, y, hgt2) == 0) {
                    int32_t lx = (std::max)(-3, (std::min)(x, this->view_tiles_x + 2));
                    int32_t ly = (std::max)(-3, (std::min)(y, this->view_tiles_y + 6));
                    int32_t gidx = lx + 3 + (ly + 3) * stride6;
                    uint8_t light2 = this->tile_light[gidx];
                    GfxObject* gobj = g_GfxObjects[gfxb];
                    int32_t file = gobj->file;
                    int32_t index = gobj->index;
                    int32_t frame_count = gobj->frame_count;
                    int32_t frame;
                    uint16_t land_cell = landscape[cell];
                    bool can_animate = false;
                    if (frame_count != 0 && in_map_quad) {
                        uint16_t lflags = (land_cell & LandscapeTile::FOW_MASK) | (landscape[cell + 1] & LandscapeTile::FOW_MASK) |
                            (landscape[cell + this->map_width] & LandscapeTile::FOW_MASK) | (landscape[cell + this->map_width + 1] & LandscapeTile::FOW_MASK);
                        can_animate = (lflags == LandscapeTile::FOW_VISIBLE);
                    }
                    bool has_dead_object = (gobj->dead_object >= 0 && gobj->dead_object < IntSize(g_GfxObjects) && g_GfxObjects[gobj->dead_object] != nullptr);
                    if (!can_animate) {
                        if ((land_cell & LandscapeTile::SCORCHED_OR_IMP_FLAG) == 0 || !has_dead_object) {
                            frame = index;
                        } else {
                            file = g_GfxObjects[gobj->dead_object]->file;
                            index = 0;
                            frame = 0;
                        }
                    } else if ((land_cell & LandscapeTile::SCORCHED_OR_IMP_FLAG) == 0 || !has_dead_object) {
                        int32_t fidx = (tick + x + this->view_x + (y + this->view_y) * (x + this->view_x)) % frame_count;
                        frame = index + gobj->frames[fidx];
                    } else {
                        file = g_GfxObjects[gobj->dead_object]->file;
                        index = 0;
                        frame = 0;
                    }
                    if (g_Animation == 0) {
                        frame = 0;
                    }
                    if (file >= 0 && file < IntSize(g_GfxFiles) && g_GfxFiles[file] != nullptr) {
                        CSprite256* spr = g_GfxFiles[file]->GetSprite();
                        CSprite256* spr_b = g_GfxFiles[file]->GetSpriteB();
                        if (spr != nullptr && spr_b != nullptr) {
                            int32_t yoff = static_cast<int32_t>(sun_tan *
                                static_cast<double>((spr->GetHeight(frame) / 2 + gobj->height / 2) - gobj->center_y));
                            int32_t cx = (gobj->center_x - gobj->width / 2) + spr->GetWidth(0) / 2;
                            int32_t cy = (gobj->center_y - gobj->height / 2) + spr->GetHeight(0) / 2;
                            int32_t draw_x = ((x * 0x20 + 0x10) - cx) - yoff;
                            int32_t draw_y = ((y * 0x20 + 0x10) - cy) - hgt2;
                            CGamePalette* palette = &spr->palette;
                            if (g_Shadows != 0) {
                                GetSpriteGL3().DrawShadow(draw_x, draw_y, frame, spr, &spr->palette, g_DeltaCLR.shade_delta, sun_tanval, 0, false);
                            }
                            if (g_settings.Smoothing != 0 && g_Shadows != 0) {
                                cx = (gobj->center_x - gobj->width / 2) + spr_b->GetWidth(0) / 2;
                                cy = (gobj->center_y - gobj->height / 2) + spr_b->GetHeight(0) / 2;
                                draw_x = ((x * 0x20 + 0x10) - cx) - yoff;
                                draw_y = ((y * 0x20 + 0x10) - cy) - hgt2;
                                GetSpriteGL3().DrawShadow(draw_x, draw_y, frame, spr_b, &spr_b->palette, g_DeltaCLR.lit_delta, sun_tanval, 0, false);
                            }
                            cx = (gobj->center_x - gobj->width / 2) + spr->GetWidth(frame) / 2;
                            cy = (gobj->center_y - gobj->height / 2) + spr->GetHeight(frame) / 2;
                            draw_x = (x * 0x20 + 0x10) - cx;
                            draw_y = ((y * 0x20 + 0x10) - cy) - hgt2;
                            GetSpriteGL3().DrawSprite(draw_x, draw_y, frame, spr, palette, light2, false);
                            if (g_settings.Smoothing != 0) {
                                cx = (gobj->center_x - gobj->width / 2) + spr_b->GetWidth(frame) / 2;
                                cy = (gobj->center_y - gobj->height / 2) + spr_b->GetHeight(frame) / 2;
                                draw_x = (x * 0x20 + 0x10) - cx;
                                draw_y = ((y * 0x20 + 0x10) - cy) - hgt2;
                                GetSpriteGL3().DrawSprite(draw_x, draw_y, frame, spr_b, palette, light2, false, 0.5f);
                            }
                        }
                    }
                    if (has_lightning) {
                        uint16_t fkey = (x + this->view_x) | ((y + this->view_y) << 8);
                        uint32_t fval;
                        if (MapLookup(this->lightning_cells, fkey, fval)) {
                            ProjectileInfo* proj = g_ProjectileInfos[0xF];
                            GetSpriteGL3().DrawSprite((x * 0x20 + 0x10) - proj->width / 2,
                                ((y * 0x20 + 0x10) - hgt2) - proj->height / 2, (int32_t)fval / 2,
                                proj->GetSprite(), nullptr, 0, false);
                        }
                    }
                }
            }
            if (has_light_override && in_inner && in_map_quad) {
                uint16_t tkey = (this->view_x + x) | ((this->view_y + y) << 8);
                uint32_t tval;
                if (MapLookup(this->terrain_light_override_cells, tkey, tval) && tval != 0) {
                    uint16_t lflags = (landscape[cell] & LandscapeTile::FOW_MASK) | (landscape[cell + 1] & LandscapeTile::FOW_MASK) |
                        (landscape[cell + this->map_width] & LandscapeTile::FOW_MASK) | (landscape[cell + this->map_width + 1] & LandscapeTile::FOW_MASK);
                    if (lflags == LandscapeTile::FOW_VISIBLE) {
                        int32_t tidx = x + row6;
                        this->DrawTileOverlayFxGPU(x * 0x20 + 0x10,
                            (int32_t)(this->tile_top_y[tidx] + this->tile_bottom_y[tidx]) / 2, tval, 1);
                    }
                }
            }
        }
    }
    SetClipRect(clip_rect);
    g_mousept.Update();
    SetClipRect(this->dirty_rect);

    if (g_Shadows != 0) {
        for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
            int32_t row6 = (y + 3) * stride6 + 3;
            int32_t row8 = (y + 4) * stride8 + 4;
            for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
                CGameObject* obj = this->tile_air_units[x + row6];
                if (obj != nullptr && obj->IsBlocked() == 0) {
                    uint32_t hgt = this->height_cells[x + row8];
                    obj->DrawShadowGPU(x, y, (int32_t)hgt);
                }
            }
        }
    }

    auto it = this->projectiles.begin();
    while (it != this->projectiles.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        obj->DrawGPU(0, 0, 0);
    }

    if (has_light_override) {
        for (int32_t y = 0; y < this->view_tiles_y + 4; y++) {
            int32_t tile_y = y + this->view_y;
            if (tile_y < 0 || tile_y + 1 >= this->map_height) {
                continue;
            }
            int32_t row6 = (y + 3) * stride6 + 3;
            int32_t row_cell = this->map_width * tile_y;
            for (int32_t x = this->view_tiles_x - 1; x >= 0; x--) {
                int32_t tile_x = x + this->view_x;
                if (tile_x < 0 || tile_x + 1 >= this->map_width) {
                    continue;
                }
                uint16_t tkey = tile_x | (tile_y << 8);
                uint32_t tval;
                if (MapLookup(this->terrain_light_override_cells, tkey, tval) && tval != 0) {
                    int32_t cell = tile_x + row_cell;
                    uint16_t lflags = (landscape[cell] & LandscapeTile::FOW_MASK) | (landscape[cell + 1] & LandscapeTile::FOW_MASK) |
                        (landscape[cell + this->map_width] & LandscapeTile::FOW_MASK) | (landscape[cell + this->map_width + 1] & LandscapeTile::FOW_MASK);
                    if (lflags == LandscapeTile::FOW_VISIBLE) {
                        int32_t tidx = x + row6;
                        this->DrawTileOverlayFxGPU(x * 0x20 + 0x10,
                            (int32_t)(this->tile_top_y[tidx] + this->tile_bottom_y[tidx]) / 2, tval, 0);
                    }
                }
            }
        }
    }

    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        int32_t row6 = (y + 3) * stride6 + 3;
        for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
            int32_t idx = x + row6;
            CGameObject* obj = this->tile_air_units[idx];
            if (obj != nullptr && obj->IsBlocked() == 0) {
                uint8_t light = this->tile_light[idx];
                UnitVFXInfo* vfx = g_VFX_info[obj->typeId];
                Rect sel = vfx->selection;
                sel.OffsetRect(obj->centerScreenX - vfx->center_x,
                    (obj->centerScreenY - vfx->center_y) - obj->terrainHeightOffset - obj->z_pos);
                if (((CUnit*)obj)->death_state < 2) {
                    this->AddHitRect(&sel, obj->unit_id);
                }
                obj->DrawGPU(x, y, (int32_t)light);
            }
        }
    }

    SetClipRect(clip_rect);
    g_mousept.Update();
    SetClipRect(this->dirty_rect);
}

// Health bar + подписи (номер контрольной группы, имя/клан) — отдельный
// GPU-проход. Вызывается в RenderGameAreaGPU ПОСЛЕ ApplyDistortRequests: на
// CPU health bar рисуются после инлайн-distort снарядов и не искажаются,
// здесь сохранён тот же порядок.
void VisPlayingArea::DrawWorldHealthBarsGPU() {
    const int32_t stride6 = this->view_tiles_x + 6;
    const int32_t stride8 = this->view_tiles_x + 8;
    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        int32_t row6 = (y + 3) * stride6 + 3;
        int32_t row8 = (y + 4) * stride8 + 4;
        for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
            int32_t idx = x + row6;
            CGameObject* obj8c = this->tile_units[idx];
            CGameObject* obj90 = this->tile_air_units[idx];
            CGameObject* obj94 = this->tile_structures[idx];
            if (obj94 == nullptr && obj8c == nullptr && obj90 == nullptr) {
                continue;
            }
            uint32_t hgt = this->height_cells[x + row8];
            if (obj94 != nullptr && obj94->IsSelected()) {
                obj94->DrawHealthBarGPU(x, y, hgt);
            }
            if (obj8c != nullptr && (obj8c->IsSelected() || (this->show_hp != 0 && obj8c->IsBlocked() == 0))) {
                obj8c->DrawHealthBarGPU(x, y, hgt);
            }
            if (obj90 != nullptr && (obj90->IsSelected() || (this->show_hp != 0 && obj90->IsBlocked() == 0))) {
                obj90->DrawHealthBarGPU(x, y, hgt);
            }
        }
    }
}
void VisPlayingArea::DrawWorldEntitiesCPU(Rect& clip_rect) {
    int32_t tick = this->anim_tick;
    uint8_t* gfx_cells = this->scenario->GetObjectMap();
    uint16_t* landscape = this->scenario->GetLandscape();
    int32_t stride6 = this->view_tiles_x + 6;
    int32_t stride8 = this->view_tiles_x + 8;
    this->hit_count = 0;

    if (g_Shadows != 0) {
        for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
            int32_t row6 = (y + 3) * stride6 + 3;
            int32_t row8 = (y + 4) * stride8 + 4;
            for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
                CGameObject* obj = this->tile_structures[x + row6];
                if (obj != nullptr && obj->IsBlocked() < 2) {
                    uint32_t hgt = this->height_cells[x + row8];
                    obj->DrawShadow(x, y, (int32_t)hgt);
                }
            }
        }
    }

    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        int32_t row6 = (y + 3) * stride6 + 3;
        int32_t row8 = (y + 4) * stride8 + 4;
        for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
            int32_t idx = x + row6;
            CGameObject* obj94 = this->tile_structures[idx];
            if (obj94 != nullptr && obj94->IsBlocked() < 2 && g_StructuresInfo[obj94->typeId]->flat != 0) {
                uint8_t light = this->tile_light[idx];
                uint32_t hgt = this->height_cells[x + row8];
                obj94->Draw(x, y, (int32_t)light);
                StructureInfo* si = g_StructuresInfo[obj94->typeId];
                Rect sel = si->selection;
                sel.OffsetRect(obj94->mapBoundsLeft << 5,
                    ((obj94->mapBoundsTop + si->tile_height) - si->full_height) * 0x20 - hgt);
                if (obj94->IsBlocked() == 0) {
                    this->AddHitRect(&sel, obj94->unit_id);
                }
            }
        }
    }

    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        int32_t row6 = (y + 3) * stride6 + 3;
        for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
            int32_t idx = x + row6;
            CGameObject* obj9c = this->tile_special_units[idx];
            CGameObject* obj98 = this->tile_backpacks[idx];
            CUnit* fallen = static_cast<CUnit*>(this->tile_units[idx]);
            if (obj9c != nullptr && obj9c->IsBlocked() == 0) {
                uint8_t light = this->tile_light[idx];
                if (g_Shadows != 0) {
                    obj9c->DrawShadow(x, y, (int32_t)light);
                }
                obj9c->Draw(x, y, (int32_t)light);
            }
            // Draw unconscious/fallen ground units (death_state == 1, e.g. 0 HP) in the corpse
            // pass so standing units next to them render on top, while keeping them in tile_units
            // for hit-testing, health bars, and avoiding collisions with tile_special_units.
            if (fallen != nullptr && fallen->death_state != 0 && fallen->IsBlocked() == 0 &&
                (fallen->FindEffectTimer(0x20) < 0 || this->my_main_unit->SharesVisionWithUs(fallen->map_player->index) != 0)) {
                uint8_t light = this->tile_light[idx];
                UnitVFXInfo* vfx = g_VFX_info[fallen->typeId];
                Rect sel = vfx->selection;
                sel.OffsetRect(fallen->centerScreenX - vfx->center_x,
                    (fallen->centerScreenY - vfx->center_y) - fallen->terrainHeightOffset - fallen->z_pos);
                if (fallen->death_state < 2) {
                    this->AddHitRect(&sel, fallen->unit_id);
                }
                if (g_Shadows != 0) {
                    fallen->DrawShadow(x, y, light);
                }
                fallen->Draw(x, y, light);
            }
            if (obj98 != nullptr && obj98->IsBlocked() == 0) {
                uint8_t light = this->tile_light[idx];
                if (g_Shadows != 0) {
                    obj98->DrawShadow(x, y, (int32_t)light);
                }
                obj98->Draw(x, y, (int32_t)light);
            }
        }
    }

    const bool has_lightning = !this->lightning_cells.empty();
    const bool has_lightning_water = (g_Lightning != 0 && has_lightning);
    const bool has_light_override = !this->terrain_light_override_cells.empty();
    const double sun_tan = tan(this->scenario->GetRenderSunAngle());
    const int32_t sun_tanval = static_cast<int32_t>(sun_tan * 65536.0);

    for (int32_t y = -4; y < this->view_tiles_y + 8; y++) {
        bool y_inner = (y > -4 && y < this->view_tiles_y + 7);
        int32_t row6 = (y + 3) * stride6 + 3;
        int32_t row8 = (y + 4) * stride8 + 4;
        int32_t tile_y = y + this->view_y;
        bool y_in_map = (tile_y >= 0 && tile_y < this->map_height);
        bool y_in_map_quad = (tile_y >= 0 && tile_y + 1 < this->map_height);
        int32_t row_cell = this->map_width * tile_y;
        for (int32_t x = this->view_tiles_x + 3; x > -5; x--) {
            int32_t tile_x = x + this->view_x;
            bool in_map = (y_in_map && tile_x >= 0 && tile_x < this->map_width);
            bool in_map_quad = (y_in_map_quad && tile_x >= 0 && tile_x + 1 < this->map_width);
            int32_t cell = tile_x + row_cell;
            bool in_inner = (y_inner && x > -4 && x < this->view_tiles_x + 3);
            if (in_inner) {
                int32_t idx = x + row6;
                CUnit* unit = (CUnit*)this->tile_units[idx];
                CGameObject* bld = this->tile_structures[idx];
                if (bld != nullptr && bld->IsBlocked() < 2 && g_StructuresInfo[bld->typeId]->flat == 0) {
                    uint8_t light = this->tile_light[idx];
                    uint32_t hgt = this->height_cells[x + row8];
                    bld->Draw(x, y, (int32_t)light);
                    StructureInfo* si = g_StructuresInfo[bld->typeId];
                    Rect sel = si->selection;
                    sel.OffsetRect(bld->mapBoundsLeft << 5,
                        ((bld->mapBoundsTop + si->tile_height) - si->full_height) * 0x20 - hgt);
                    if (bld->IsBlocked() == 0) {
                        this->AddHitRect(&sel, bld->unit_id);
                    }
                }
                if (unit != nullptr && unit->death_state == 0 && unit->IsBlocked() == 0 &&
                    (unit->FindEffectTimer(0x20) < 0 || this->my_main_unit->SharesVisionWithUs(unit->map_player->index) != 0)) {
                    uint8_t light = this->tile_light[idx];
                    UnitVFXInfo* vfx = g_VFX_info[unit->typeId];
                    Rect sel = vfx->selection;
                    sel.OffsetRect(unit->centerScreenX - vfx->center_x,
                        (unit->centerScreenY - vfx->center_y) - unit->terrainHeightOffset - unit->z_pos);
                    if (unit->death_state < 2) {
                        this->AddHitRect(&sel, unit->unit_id);
                    }
                    if (g_Shadows != 0) {
                        unit->DrawShadow(x, y, (int32_t)light);
                    }
                    unit->Draw(x, y, (int32_t)light);
                }
                if (has_lightning_water && in_map) {
                    uint16_t lkey = (x + this->view_x) | ((y + this->view_y) << 8);
                    uint32_t lval;
                    if (MapLookup(this->lightning_cells, lkey, lval)) {
                        int32_t terrain = (uint16_t)(landscape[cell] & LandscapeTile::CLIENT_TERRAIN_MASK) >> 6;
                        if (lval < 0x12 && terrain > 7 && terrain < 0xC) {
                            uint32_t hgt = this->height_cells[x + row8];
                            ProjectileInfo* proj = g_ProjectileInfos[8];
                            proj->GetSprite()->Draw((x * 0x20 + 0x10) - proj->width / 2,
                                ((y * 0x20 + 0x10) - hgt) - proj->height / 2, lval >> 1, 0, 0);
                        }
                    }
                }
            }
            bool in_playable = this->IsMapEdgeEnabled()
                ? (tile_y >= 8 && tile_y < this->map_height - 8 && tile_x >= 8 && tile_x < this->map_width - 8)
                : in_map;
            uint8_t gfxb = in_playable ? gfx_cells[cell] : 0;
            if (gfxb != 0) {
                uint32_t hgt2 = this->height_cells[x + row8];
                gfxb--;
                if (gfxb < IntSize(g_GfxObjects) && g_GfxObjects[gfxb] != nullptr && this->IsGfxObjectHidden(gfxb, x, y, hgt2) == 0) {
                    int32_t lx = (std::max)(-3, (std::min)(x, this->view_tiles_x + 2));
                    int32_t ly = (std::max)(-3, (std::min)(y, this->view_tiles_y + 6));
                    int32_t gidx = lx + 3 + (ly + 3) * stride6;
                    uint8_t light2 = this->tile_light[gidx];
                    GfxObject* gobj = g_GfxObjects[gfxb];
                    int32_t file = gobj->file;
                    int32_t index = gobj->index;
                    int32_t frame_count = gobj->frame_count;
                    int32_t frame;
                    uint16_t land_cell = landscape[cell];
                    bool can_animate = false;
                    if (frame_count != 0 && in_map_quad) {
                        uint16_t lflags = (land_cell & LandscapeTile::FOW_MASK) | (landscape[cell + 1] & LandscapeTile::FOW_MASK) |
                            (landscape[cell + this->map_width] & LandscapeTile::FOW_MASK) | (landscape[cell + this->map_width + 1] & LandscapeTile::FOW_MASK);
                        can_animate = (lflags == LandscapeTile::FOW_VISIBLE);
                    }
                    bool has_dead_object = (gobj->dead_object >= 0 && gobj->dead_object < IntSize(g_GfxObjects) && g_GfxObjects[gobj->dead_object] != nullptr);
                    if (!can_animate) {
                        if ((land_cell & LandscapeTile::SCORCHED_OR_IMP_FLAG) == 0 || !has_dead_object) {
                            frame = index;
                        } else {
                            file = g_GfxObjects[gobj->dead_object]->file;
                            index = 0;
                            frame = 0;
                        }
                    } else if ((land_cell & LandscapeTile::SCORCHED_OR_IMP_FLAG) == 0 || !has_dead_object) {
                        int32_t fidx = (tick + x + this->view_x + (y + this->view_y) * (x + this->view_x)) % frame_count;
                        frame = index + gobj->frames[fidx];
                    } else {
                        file = g_GfxObjects[gobj->dead_object]->file;
                        index = 0;
                        frame = 0;
                    }
                    if (g_Animation == 0) {
                        frame = 0;
                    }
                    if (file >= 0 && file < IntSize(g_GfxFiles) && g_GfxFiles[file] != nullptr) {
                        CSprite256* spr = g_GfxFiles[file]->GetSprite();
                        CSprite256* spr_b = g_GfxFiles[file]->GetSpriteB();
                        if (spr != nullptr && spr_b != nullptr) {
                            int32_t yoff = static_cast<int32_t>(sun_tan *
                                static_cast<double>((spr->GetHeight(frame) / 2 + gobj->height / 2) - gobj->center_y));
                            int32_t cx = (gobj->center_x - gobj->width / 2) + spr->GetWidth(0) / 2;
                            int32_t cy = (gobj->center_y - gobj->height / 2) + spr->GetHeight(0) / 2;
                            int32_t draw_x = ((x * 0x20 + 0x10) - cx) - yoff;
                            int32_t draw_y = ((y * 0x20 + 0x10) - cy) - hgt2;
                            CGamePalette* palette = &spr->palette;
                            if (g_Shadows != 0) {
                                spr->DrawShadowed(draw_x, draw_y, frame, g_DeltaCLR.shade_delta, sun_tanval, 0);
                            }
                            if (g_settings.Smoothing != 0 && g_Shadows != 0) {
                                cx = (gobj->center_x - gobj->width / 2) + spr_b->GetWidth(0) / 2;
                                cy = (gobj->center_y - gobj->height / 2) + spr_b->GetHeight(0) / 2;
                                draw_x = ((x * 0x20 + 0x10) - cx) - yoff;
                                draw_y = ((y * 0x20 + 0x10) - cy) - hgt2;
                                spr_b->DrawShadowed(draw_x, draw_y, frame, g_DeltaCLR.lit_delta, sun_tanval, 0);
                            }
                            cx = (gobj->center_x - gobj->width / 2) + spr->GetWidth(frame) / 2;
                            cy = (gobj->center_y - gobj->height / 2) + spr->GetHeight(frame) / 2;
                            draw_x = (x * 0x20 + 0x10) - cx;
                            draw_y = ((y * 0x20 + 0x10) - cy) - hgt2;
                            spr->DrawWithPalette(draw_x, draw_y, frame, light2, palette, 0);
                            if (g_settings.Smoothing != 0) {
                                cx = (gobj->center_x - gobj->width / 2) + spr_b->GetWidth(frame) / 2;
                                cy = (gobj->center_y - gobj->height / 2) + spr_b->GetHeight(frame) / 2;
                                draw_x = (x * 0x20 + 0x10) - cx;
                                draw_y = ((y * 0x20 + 0x10) - cy) - hgt2;
                                spr_b->DrawWithPaletteBlend(draw_x, draw_y, frame, light2, palette, 0);
                            }
                        }
                    }
                    if (has_lightning) {
                        uint16_t fkey = (x + this->view_x) | ((y + this->view_y) << 8);
                        uint32_t fval;
                        if (MapLookup(this->lightning_cells, fkey, fval)) {
                            ProjectileInfo* proj = g_ProjectileInfos[0xF];
                            proj->GetSprite()->Draw((x * 0x20 + 0x10) - proj->width / 2,
                                ((y * 0x20 + 0x10) - hgt2) - proj->height / 2, (int32_t)fval / 2, 0, 0);
                        }
                    }
                }
            }
            if (has_light_override && in_inner && in_map_quad) {
                uint16_t tkey = (this->view_x + x) | ((this->view_y + y) << 8);
                uint32_t tval;
                if (MapLookup(this->terrain_light_override_cells, tkey, tval) && tval != 0) {
                    uint16_t lflags = (landscape[cell] & LandscapeTile::FOW_MASK) | (landscape[cell + 1] & LandscapeTile::FOW_MASK) |
                        (landscape[cell + this->map_width] & LandscapeTile::FOW_MASK) | (landscape[cell + this->map_width + 1] & LandscapeTile::FOW_MASK);
                    if (lflags == LandscapeTile::FOW_VISIBLE) {
                        int32_t tidx = x + row6;
                        this->DrawTileOverlayFx(x * 0x20 + 0x10,
                            (int32_t)(this->tile_top_y[tidx] + this->tile_bottom_y[tidx]) / 2, tval, 1);
                    }
                }
            }
        }
    }
    SetClipRect(clip_rect);
    UnlockBackSurface();
    g_mousept.Update();
    LockBackSurface();
    SetClipRect(this->dirty_rect);

    if (g_Shadows != 0) {
        for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
            int32_t row6 = (y + 3) * stride6 + 3;
            int32_t row8 = (y + 4) * stride8 + 4;
            for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
                CGameObject* obj = this->tile_air_units[x + row6];
                if (obj != nullptr && obj->IsBlocked() == 0) {
                    uint32_t hgt = this->height_cells[x + row8];
                    obj->DrawShadow(x, y, (int32_t)hgt);
                }
            }
        }
    }

    auto it = this->projectiles.begin();
    while (it != this->projectiles.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        obj->Draw(0, 0, 0);
    }

    if (has_light_override) {
        for (int32_t y = 0; y < this->view_tiles_y + 4; y++) {
            int32_t tile_y = y + this->view_y;
            if (tile_y < 0 || tile_y + 1 >= this->map_height) {
                continue;
            }
            int32_t row6 = (y + 3) * stride6 + 3;
            int32_t row_cell = this->map_width * tile_y;
            for (int32_t x = this->view_tiles_x - 1; x >= 0; x--) {
                int32_t tile_x = x + this->view_x;
                if (tile_x < 0 || tile_x + 1 >= this->map_width) {
                    continue;
                }
                uint16_t tkey = tile_x | (tile_y << 8);
                uint32_t tval;
                if (MapLookup(this->terrain_light_override_cells, tkey, tval) && tval != 0) {
                    int32_t cell = tile_x + row_cell;
                    uint16_t lflags = (landscape[cell] & LandscapeTile::FOW_MASK) | (landscape[cell + 1] & LandscapeTile::FOW_MASK) |
                        (landscape[cell + this->map_width] & LandscapeTile::FOW_MASK) | (landscape[cell + this->map_width + 1] & LandscapeTile::FOW_MASK);
                    if (lflags == LandscapeTile::FOW_VISIBLE) {
                        int32_t tidx = x + row6;
                        this->DrawTileOverlayFx(x * 0x20 + 0x10,
                            (int32_t)(this->tile_top_y[tidx] + this->tile_bottom_y[tidx]) / 2, tval, 0);
                    }
                }
            }
        }
    }

    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        int32_t row6 = (y + 3) * stride6 + 3;
        for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
            int32_t idx = x + row6;
            CGameObject* obj = this->tile_air_units[idx];
            if (obj != nullptr && obj->IsBlocked() == 0) {
                uint8_t light = this->tile_light[idx];
                UnitVFXInfo* vfx = g_VFX_info[obj->typeId];
                Rect sel = vfx->selection;
                sel.OffsetRect(obj->centerScreenX - vfx->center_x,
                    (obj->centerScreenY - vfx->center_y) - obj->terrainHeightOffset - obj->z_pos);
                if (((CUnit*)obj)->death_state < 2) {
                    this->AddHitRect(&sel, obj->unit_id);
                }
                obj->Draw(x, y, (int32_t)light);
            }
        }
    }

    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        int32_t row6 = (y + 3) * stride6 + 3;
        int32_t row8 = (y + 4) * stride8 + 4;
        for (int32_t x = this->view_tiles_x + 2; x > -4; x--) {
            int32_t idx = x + row6;
            CGameObject* obj8c = this->tile_units[idx];
            CGameObject* obj90 = this->tile_air_units[idx];
            CGameObject* obj94 = this->tile_structures[idx];
            if (obj94 == nullptr && obj8c == nullptr && obj90 == nullptr) {
                continue;
            }
            uint32_t hgt = this->height_cells[x + row8];
            if (obj94 != nullptr && obj94->IsSelected()) {
                obj94->DrawHealthBar(x, y, hgt);
            }
            if (obj8c != nullptr && (obj8c->IsSelected() || (this->show_hp != 0 && obj8c->IsBlocked() == 0))) {
                obj8c->DrawHealthBar(x, y, hgt);
            }
            if (obj90 != nullptr && (obj90->IsSelected() || (this->show_hp != 0 && obj90->IsBlocked() == 0))) {
                obj90->DrawHealthBar(x, y, hgt);
            }
        }
    }
    SetClipRect(clip_rect);
    UnlockBackSurface();
    g_mousept.Update();
    LockBackSurface();
    SetClipRect(this->dirty_rect);

    for (int32_t x = 0; x < this->view_tiles_x; x++) {
        int32_t y = 0;
        while (y < this->view_tiles_y + 4) {
            int32_t stride = this->view_tiles_x + 7;
            int32_t idx = x + 3 + (y + 3) * stride;
            uint32_t t0 = this->corner_tile_kind[idx];
            uint32_t t1 = this->corner_tile_kind[idx + 1];
            uint32_t t2 = this->corner_tile_kind[idx + stride];
            uint32_t t3 = this->corner_tile_kind[idx + 1 + stride];
            uint32_t t4 = this->corner_tile_kind[idx + stride * 2];
            uint32_t t5 = this->corner_tile_kind[idx + 1 + stride * 2];
            uint32_t h0 = this->tile_corner_y[idx];
            uint32_t h1 = this->tile_corner_y[idx + 1];
            uint32_t h2 = this->tile_corner_y[idx + stride];
            uint32_t h3 = this->tile_corner_y[idx + 1 + stride];
            for (; t0 == t2 && t1 == t3 && t2 == t4 && t3 == t5 && y != this->view_tiles_y + 3; y++) {
                idx += stride;
                h2 = this->tile_corner_y[idx + stride];
                h3 = this->tile_corner_y[idx + 1 + stride];
                t4 = this->corner_tile_kind[idx + stride * 2];
                t5 = this->corner_tile_kind[idx + 1 + stride * 2];
            }
            if (t0 == t1 && t1 == t2 && t2 == t3) {
                if (t0 == 0) {
                    y++;
                } else if (t0 == 0x10) {
                    if (h0 == h1 && h2 == h3 && h0 + 0x20 == h2) {
                        FillFlatTerrain(x << 5, h0, h2);
                    } else {
                        FillDeformedTerrain(x << 5, (x + 1) * 0x20, h0, h1, h2, h3);
                    }
                    y++;
                } else {
                    if (t0 != 8) {
                        if (h0 == h1 && h2 == h3 && h0 + 0x20 == h2) {
                            FillFlatLight(x << 5, h0, t0, t1, t2, t3);
                        } else {
                            FillDeformedLight(x << 5, (x + 1) * 0x20, h0, h1, h2, h3, t0, t1, t2, t3);
                        }
                        y++;
                        continue;
                    }
                    if (h0 == h1 && h2 == h3 && h0 + 0x20 == h2) {
                        FillFlatGrey(x << 5, h0, h2);
                    } else {
                        FillDeformedGrey(x << 5, (x + 1) * 0x20, h0, h1, h2, h3);
                    }
                    y++;
                }
            } else {
                if (h0 == h1 && h2 == h3 && h0 + 0x20 == h2) {
                    FillFlatLight(x << 5, h0, t0, t1, t2, t3);
                } else {
                    FillDeformedLight(x << 5, (x + 1) * 0x20, h0, h1, h2, h3, t0, t1, t2, t3);
                }
                y++;
            }
        }
    }
}

// 406f1a (client: 406f89)
void VisPlayingArea::Draw() {
    this->force_full_redraw = 1;
    this->RenderWorldFrame();
}

// 40c60f (client: 40c696)
int32_t VisPlayingArea::OnLButtonDblClk(uint32_t wparam, Point pos) {
    return this->OnLButtonDown(wparam, pos);
}

// 402af6 (client: 402af6) - ( — only the CVisualObject id differs, see MAP_CONTEXT_ID)
VisPlayingArea::VisPlayingArea(int32_t l, int32_t t, int32_t r, int32_t b) : CVisualObject(MAP_CONTEXT_ID, l, t, r, b, nullptr) {
    this->scenario = nullptr;
    this->AllocTileGrids();
    this->view_x = this->MapMinX();
    this->view_y = this->MapMinY();
    this->fps_frames = 0;
    this->fps_time_ms = 0;
    this->fps_last_tick = 0;
    this->fps = 0.0;
    this->hit_rects.resize(0x40);
    this->hit_unit_ids.resize(0x40);
    this->hit_count = 0;
    this->selected_object_count = 0;
    this->order_mode = ORDER_MODE_NONE;
    this->anim_tick = 0;
    this->anim_redraw_tick = 0;
    this->gap_0xa90 = 0;
    this->rbtn_drag = 0;
    this->minimap_dirty = 1;
    this->full_redraw_requested = 1;
    this->next_projectile_id = 0;
    this->ambient_view_x = 40000;
    this->ambient_view_y = 40000;
    this->ambient_sound_deadline = 0;
    this->tile_scroll_x = 0;
    this->tile_scroll_y = 0;
    this->prev_view_x = -1;
    this->prev_view_y = -1;
    this->cached_msg_count = 1;
    this->selected_available_spell_mask = 0;
    this->active_spell_effect_mask = 0;
    this->selected_active_spell_mask = 0;
    this->wimpy = 0;
    this->formation = 1;
    this->show_hp = 0;
    this->flying_hp = 1;
    this->scratch_tile = new CBmp256(0x20, 0x20);
    this->scenario = nullptr;
    this->shadow_shift = 7;
    this->shadow_scale = 1 << this->shadow_shift;
    this->BuildShadowTables();
    MapPlayerData* mpd = new MapPlayerData(0, 0xF);
    this->map_players.push_back(mpd);
    this->map_players[0]->flags |= 1;
    this->my_unit = nullptr;
    this->my_main_unit = nullptr;
    this->hovered_unit = nullptr;
    this->hovered_unit_id = 0;
    this->quest_some_id_2 = 0;
    this->quest_landmark_some_id = 0;
    this->quest_building_some_id = 0;
    this->quest_some_id = 0;
    this->quest_map = new QuestMap();
    for (int32_t i = 0; i < 12; i++) {
        this->hero_equipment[i] = nullptr;
    }
    // client: hat DM predefined item slots 12..31 (raw encoded ids, not pointers)
    this->hat_item_slot12 = 0;
    this->hat_item_slot13 = (int32_t)0xF0000001u;
    this->hat_item_slot14 = (int32_t)0xF0000001u;
    for (int32_t i = 0; i < 16; i++) {
        this->hat_cursor_slots[i] = (int32_t)0xF0000003u;
    }
    this->hat_player_count = (int32_t)0x7fffffffu;
}

// 40afc5 (client: 40b010)
void VisPlayingArea::DrawTileOverlayFx(int32_t x, int32_t y, uint32_t flags, int32_t flag) {
    if ((flags & 8) != 0 && flag != 0) {
        ProjectileInfo* proj = g_ProjectileInfos[0xF];
        int32_t phase = abs(this->anim_tick / 2 + x * y) % 5 + 3;
        proj->GetSprite()->Draw(x - proj->width / 2, y - proj->height / 2, phase, 0, 0);
    }
    if ((flags & 0x40) != 0 && flag == 0) {
        ProjectileInfo* proj = g_ProjectileInfos[0x15];
        int32_t phase = abs(this->anim_tick / 2 + x * y) % proj->phases;
        proj->GetSprite()->Draw(x - proj->width / 2, y - proj->height / 2, phase, 0, 0);
    } else if ((flags & 0x20000) != 0 && flag != 0) {
        ProjectileInfo* proj = g_ProjectileInfos[0x2B];
        int32_t phase = abs(this->anim_tick / 2 + x * y) % proj->phases;
        proj->GetSprite()->Draw(x - proj->width / 2, y - proj->height / 2, phase, 0, 0);
    }
}

// GPU-версия DrawTileOverlayFx: те же спрайты-оверлеи, но через SpriteGL3.
void VisPlayingArea::DrawTileOverlayFxGPU(int32_t x, int32_t y, uint32_t flags, int32_t flag) {
    if ((flags & 8) != 0 && flag != 0) {
        ProjectileInfo* proj = g_ProjectileInfos[0xF];
        int32_t phase = abs(this->anim_tick / 2 + x * y) % 5 + 3;
        GetSpriteGL3().DrawSprite(x - proj->width / 2, y - proj->height / 2, phase,
                                  proj->GetSprite(), nullptr, 0, false);
    }
    if ((flags & 0x40) != 0 && flag == 0) {
        ProjectileInfo* proj = g_ProjectileInfos[0x15];
        int32_t phase = abs(this->anim_tick / 2 + x * y) % proj->phases;
        GetSpriteGL3().DrawSprite(x - proj->width / 2, y - proj->height / 2, phase,
                                  proj->GetSprite(), nullptr, 0, false);
    } else if ((flags & 0x20000) != 0 && flag != 0) {
        ProjectileInfo* proj = g_ProjectileInfos[0x2B];
        int32_t phase = abs(this->anim_tick / 2 + x * y) % proj->phases;
        GetSpriteGL3().DrawSprite(x - proj->width / 2, y - proj->height / 2, phase,
                                  proj->GetSprite(), nullptr, 0, false);
    }
}

// 40b173 (client: 40b1be)
int32_t VisPlayingArea::IsGfxObjectHidden(int32_t gfx_id, int32_t x, int32_t y, int32_t height) {
    if (gfx_id < 0 || gfx_id >= IntSize(g_GfxObjects) || g_GfxObjects[gfx_id] == nullptr) {
        return 1;
    }
    GfxObject* gobj = g_GfxObjects[gfx_id];
    if (gobj->file < 0 || gobj->file >= IntSize(g_GfxFiles) || g_GfxFiles[gobj->file] == nullptr) {
        return 1;
    }
    int32_t min_tx = x - 1;
    int32_t max_tx = x + 2;
    if (min_tx < 0) {
        min_tx = 0;
    }
    if (max_tx > this->view_tiles_x) {
        max_tx = this->view_tiles_x;
    }
    CSprite256* spr = g_GfxFiles[gobj->file]->GetSprite();
    if (spr == nullptr) {
        return 1;
    }
    int32_t spr_h0 = spr->GetHeight(0);
    int32_t cy = (gobj->center_y - gobj->height / 2) + spr_h0 / 2;
    int32_t screen_x = x * 0x20 + 0x10;
    int32_t top_y = ((y * 0x20 + 0x10) - cy) - height;
    int32_t min_ty = this->ScreenToTileRow(screen_x, top_y);
    int32_t max_ty = this->ScreenToTileRow(screen_x, top_y + spr_h0) + 1;
    if (min_ty < 0) {
        min_ty = 0;
    }
    if (max_ty > this->view_tiles_y + 4) {
        max_ty = this->view_tiles_y + 4;
    }
    int32_t stride7 = this->view_tiles_x + 7;
    for (int32_t ty = min_ty; ty <= max_ty; ty++) {
        const uint32_t* row = this->corner_tile_kind + (ty + 3) * stride7 + 3;
        for (int32_t tx = min_tx; tx <= max_tx; tx++) {
            if (row[tx] != 0x10) {
                return 0;
            }
        }
    }
    return 1;
}

// 402fb8 (client: 40303b)
void VisPlayingArea::AllocTileGrids() {
    this->view_tiles_x = (this->rect.Width() + 31) / 32;
    this->view_tiles_y = (this->rect.Height() + 31) / 32;
    if (this->scenario != nullptr) {
        int32_t min_x = this->ScrollMinX();
        int32_t max_x = (std::max)(min_x, this->IsMapEdgeEnabled() ? (this->scenario->GetWidth() - this->view_tiles_x) : ((this->scenario->GetWidth() - 8) - this->view_tiles_x));
        int32_t min_y = this->ScrollMinY();
        int32_t max_y = (std::max)(min_y, this->IsMapEdgeEnabled() ? (this->scenario->GetHeight() - this->view_tiles_y) : ((this->scenario->GetHeight() - 8) - this->view_tiles_y));
        if (this->view_x < min_x) {
            this->view_x = min_x;
        } else if (this->view_x > max_x) {
            this->view_x = max_x;
        }
        if (this->view_y < min_y) {
            this->view_y = min_y;
        } else if (this->view_y > max_y) {
            this->view_y = max_y;
        }
    }
    const int32_t tile_grid_count = (this->view_tiles_x + 6) * (this->view_tiles_y + 0xA);
    this->tile_grid_bytes = tile_grid_count * 4;
    this->corner_grid_bytes = (this->view_tiles_x + 7) * (this->view_tiles_y + 0xB) * 4;
    const size_t tile_ptr_bytes = static_cast<size_t>(tile_grid_count) * sizeof(CGameObject*);
    this->tile_units = (CGameObject**)malloc(tile_ptr_bytes);
    this->tile_air_units = (CGameObject**)malloc(tile_ptr_bytes);
    this->tile_structures = (CGameObject**)malloc(tile_ptr_bytes);
    this->tile_backpacks = (CGameObject**)malloc(tile_ptr_bytes);
    this->tile_special_units = (CGameObject**)malloc(tile_ptr_bytes);
    this->corner_tile_kind = (uint32_t*)malloc(this->corner_grid_bytes);
    this->corner_tile_kind_prev = (uint32_t*)malloc(this->corner_grid_bytes);
    this->corner_light = (uint8_t*)malloc(this->corner_grid_bytes / 4);
    this->corner_light_prev = (uint8_t*)malloc(this->corner_grid_bytes / 4);
    memset(this->corner_light_prev, 0, this->corner_grid_bytes / 4);
    this->tile_light = (uint8_t*)malloc(this->tile_grid_bytes / 4);
    this->tile_corner_y = (int32_t*)malloc(this->corner_grid_bytes);
    this->tile_top_y = (int32_t*)malloc(this->tile_grid_bytes);
    this->tile_bottom_y = (int32_t*)malloc(this->tile_grid_bytes);
    this->height_cells = (uint32_t*)malloc((this->view_tiles_x + 8) * (this->view_tiles_y + 0xC) * 4);
    this->force_full_redraw = 1;
    this->scroll_dx = 0;
    this->scroll_dy = 0;
    this->msglog.SetRect(this->rect);
}

// 403730 (client: 4037d7)
void VisPlayingArea::BuildShadowTables() {
    for (int32_t i = 0; i <= 0x14; i++) {
        for (int32_t j = 0; j <= 0x14; j++) {
            if (j < i / 2) {
                this->shadow_step[i + 0x14][j + 0x14][0] = -1;
                this->shadow_step[i + 0x14][j + 0x14][1] = 0;
                this->shadow_step[0x14 - i][0x14 - j][0] = 1;
                this->shadow_step[0x14 - i][0x14 - j][1] = 0;
                this->shadow_step[i + 0x14][0x14 - j][0] = -1;
                this->shadow_step[i + 0x14][0x14 - j][1] = 0;
                this->shadow_step[0x14 - i][j + 0x14][0] = 1;
                this->shadow_step[0x14 - i][j + 0x14][1] = 0;
            } else if (j > 2 * i) {
                this->shadow_step[i + 0x14][j + 0x14][0] = 0;
                this->shadow_step[i + 0x14][j + 0x14][1] = -1;
                this->shadow_step[0x14 - i][0x14 - j][0] = 0;
                this->shadow_step[0x14 - i][0x14 - j][1] = 1;
                this->shadow_step[i + 0x14][0x14 - j][0] = 0;
                this->shadow_step[i + 0x14][0x14 - j][1] = 1;
                this->shadow_step[0x14 - i][j + 0x14][0] = 0;
                this->shadow_step[0x14 - i][j + 0x14][1] = -1;
            } else {
                this->shadow_step[i + 0x14][j + 0x14][0] = -1;
                this->shadow_step[i + 0x14][j + 0x14][1] = -1;
                this->shadow_step[0x14 - i][0x14 - j][0] = 1;
                this->shadow_step[0x14 - i][0x14 - j][1] = 1;
                this->shadow_step[i + 0x14][0x14 - j][0] = -1;
                this->shadow_step[i + 0x14][0x14 - j][1] = 1;
                this->shadow_step[0x14 - i][j + 0x14][0] = 1;
                this->shadow_step[0x14 - i][j + 0x14][1] = -1;
            }
            uint16_t val = (std::sqrt(i * i + j * j) * (double)this->shadow_scale / (double)(std::max)(i, j));
            this->shadow_ray_len[i + 0x14][j + 0x14] = val;
            this->shadow_ray_len[0x14 - i][0x14 - j] = val;
            this->shadow_ray_len[i + 0x14][0x14 - j] = val;
            this->shadow_ray_len[0x14 - i][j + 0x14] = val;
        }
    }
    this->shadow_step[0x15][0x14][0] = -1;
    this->shadow_step[0x15][0x14][1] = 0;
    this->shadow_step[0x13][0x14][0] = 1;
    this->shadow_step[0x13][0x14][1] = 0;
}

// 403ca0 (client: 403d47)
void VisPlayingArea::BuildShadowField(CGameObject* obj) {
    static Visibility visibility;
    visibility.ScanShadowField(obj->tileX, obj->tileY, obj->scan_range, this->scenario->GetMapHeights(), this->scenario->GetWidth(), this->scenario->GetHeight(), this->shadow_light);
}

// 41c74b (client: 41dfd3)
void VisPlayingArea::ApplyTileLightMask(int32_t x, int32_t y, int32_t w, int32_t h, int32_t unk1, uint8_t* dat, int32_t unk2) {
    uint8_t* overlay = this->scenario->GetOverlayMap();
    for (int32_t i = 0; i < w; i++) {
        for (int32_t j = 0; j < h; j++) {
            int32_t bit_index = j * w + i;
            if (bit_index < 0 || (bit_index >> 3) >= 12) {
                continue;
            }
            if ((dat[bit_index >> 3] & (1 << (bit_index & 7))) == 0) {
                continue;
            }
            int32_t tx = x + i;
            int32_t ty = y + j;
            if (tx < 0 || tx + 1 >= this->map_width || ty < 0 || ty + 1 >= this->map_height) {
                continue;
            }
            uint16_t packed = tx | (ty << 8);
            uint32_t value;
            if (MapLookup(this->terrain_light_override_cells, packed, value) == 0) {
                value = 0;
            }
            if (unk2 != 0) {
                value |= 1 << unk1;
                this->terrain_light_override_cells[packed] = value;
                int32_t idx = tx + ty * this->map_width;
                if (unk1 == 0xF) {
                    overlay[idx] = 0;
                    overlay[idx + 1] = 0;
                    overlay[idx + this->map_width] = 0;
                    overlay[idx + this->map_width + 1] = 0;
                } else if (unk1 == 0xE) {
                    overlay[idx] = 0x50;
                    overlay[idx + 1] = 0x50;
                    overlay[idx + this->map_width] = 0x50;
                    overlay[idx + this->map_width + 1] = 0x50;
                } else if (unk1 == 3) {
                    uint32_t zero_val = 0;
                    uint16_t* land = this->scenario->GetLandscape();
                    if ((land[idx] & LandscapeTile::SCORCHED_OR_IMP_FLAG) == 0) {
                        uint8_t gfx_id = this->scenario->GetObjectMap()[idx];
                        if (gfx_id != 0 && gfx_id - 1 < IntSize(g_GfxObjects) && g_GfxObjects[gfx_id - 1]->dead_object != -1) {
                            this->lightning_cells[packed] = zero_val;
                        }
                    }
                    this->ambient_view_x++;
                    land[idx] |= LandscapeTile::SCORCHED_OR_IMP_FLAG;
                }
            } else {
                value &= ~(1 << unk1);
                if (value != 0) {
                    this->terrain_light_override_cells[packed] = value;
                } else {
                    this->terrain_light_override_cells.erase(packed);
                }
                if (unk1 == 3) {
                    this->ambient_view_x++;
                } else if (unk1 == 0xE || unk1 == 0xF) {
                    this->scenario->UpdateTerrainShading(tx, ty, 2, 2);
                }
            }
            this->force_full_redraw = 1;
        }
    }
}

// 41cb21 (client: 41e3a5)
void VisPlayingArea::SendRequestMapInfo() {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = REQUEST_MAP_INFO;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 40c56c (client: 40c5f3)
int32_t VisPlayingArea::OnRButtonDown(uint32_t wparam, Point pos) {
    if (this->TestFlags(FLAG_OVERCURSOR) == 0) {
        this->SetCursorOver(true);
    }
    return 1;
}

// 40d4b2 (client: 40d539)
int32_t VisPlayingArea::OnChar(uint32_t wparam) {
    MainWindow* wnd = GetMainWindow();
    if ((wnd->dialogsMask & DIALOG_MASK_POPUP) != 0) {
        return 0;
    }
    return 1;
}

// 41cb67 (client: 41e3eb)
void VisPlayingArea::SendRequestFileChunk(int32_t val) {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    pkt->id = REQUEST_FILE_CHUNK;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->param1 = val;
    g_Director->net_local.QueuePacketSend(pkt);
}

Rect VisPlayingArea::GetCampaignDialogIconRect() {
    MainWindow* wnd = GetMainWindow();
    if (wnd == nullptr || wnd->dialogsMask != DIALOG_MASK_INGAME) {
        return Rect(0, 0, 0, 0);
    }
    if (!ActiveCampaign().client_synced || ActiveCampaign().client_is_city) {
        return Rect(0, 0, 0, 0);
    }
    if (!tangar_cfg::mission_dialogs || ActiveCampaign().client_mission_dialogs.empty()) {
        return Rect(0, 0, 0, 0);
    }
    Rect local_rect;
    this->ClientRectToScreen(&local_rect, this->rect);
    int32_t info_top = local_rect.top + 16;
    if (tangar_cfg::r_fps) {
        info_top += 16;
    }
    if (tangar_cfg::r_time) {
        info_top += 16;
    }
    int32_t top = info_top + 6;
    int32_t right = local_rect.right - 12;
    return Rect(right - 36, top, right, top + 36);
}

// 40c510 (client: 40c597)
int32_t VisPlayingArea::OnLButtonDown(uint32_t wparam, Point pos) {
    MainWindow* wnd = GetMainWindow();
    if (wnd->dialogsMask != DIALOG_MASK_INGAME) {
        return 0;
    }
    Rect dlg_icon_rc = this->GetCampaignDialogIconRect();
    if (!dlg_icon_rc.IsRectEmpty() && dlg_icon_rc.PtInRect(pos)) {
        this->campaign_dialog_icon_pressed = 1;
        return 1;
    }
    if (g_mousept.GetSelectState() == 0 && this->scenario != nullptr) {
        wnd->UpdateMapRect();
        g_mousept.StartSelect(pos);
    }
    return 1;
}

// 40c59c (client: 40c623)
int32_t VisPlayingArea::OnRButtonUp(uint32_t wparam, Point pos) {
    MainWindow* wnd = GetMainWindow();
    if (this->rbtn_drag == 0 && wnd->dialogsMask == DIALOG_MASK_INGAME) {
        if (this->order_mode != ORDER_MODE_NONE || tangar_cfg::rclick_deselect) {
            this->MsgProc(VIS_MSG_CANCEL_ORDER, 0, 0);
        }
    }
    this->rbtn_drag = 0;
    if (this->TestFlags(FLAG_OVERCURSOR) != 0) {
        this->SetCursorOver(false);
    }
    return 1;
}

// 41da52 (client: 41f2d4)
CGameBitmap* VisPlayingArea::BuildUnitPortrait(int32_t serv_id) {
    // Композиция портрета идёт CPU-примитивами в CBmp64/CBmp256, а не в
    // активный GPU-таргет; скоуп сохраняет/восстанавливает цель и пайплайн.
    RenderCpuOffscreenScope cpu_offscreen;
    // 630e28: portrait top-left inside the 0xa0*0xf0 infowindow picture, indexed by typeId - 0x40
    static const POINT projectile_portrait_pos[39] = {
        { 0x1e, 0x48 }, { 0x1a, 0x17 }, { 0x0a, 0x2c }, { -1, -1 },     { 0x0f, 0x15 },
        { 0x20, 0x15 }, { -1, -1 },     { 0x07, 0x31 }, { -1, -1 },     { -1, -1 },
        { 0x08, 0x48 }, { -1, -1 },     { -1, -1 },     { -1, -1 },     { -1, -1 },
        { 0x1e, 0x48 }, { 0x17, 0x1f }, { 0x2b, 0x07 }, { 0x25, 0x1c }, { 0x25, 0x1c },
        { 0x25, 0x1c }, { 0x25, 0x1c }, { 0x25, 0x1c }, { 0x25, 0x1c }, { 0x25, 0x1c },
        { 0x25, 0x18 }, { 0x25, 0x18 }, { 0x25, 0x18 }, { 0x25, 0x18 }, { 0x25, 0x0f },
        { 0x25, 0x0f }, { 0x25, 0x0f }, { 0x25, 0x0f }, { 0x23, 0x0f }, { 0x23, 0x0f },
        { 0x23, 0x0e }, { 0x23, 0x15 }, { 0x20, 0x12 }, { 0x0f, 0x15 },
    };

    CBmp64* result = nullptr;
    CUnit* unit = this->FindOrCreateUnitByServerId(serv_id);
    if (unit == nullptr) {
        result = new CBmp64(0x58, 0x6c);
    } else {
        result = new CBmp64(0x58, 0x6c);
        CBmp64* pic = new CBmp64(0xa0, 0xf0);
        if ((unit->unitFlags & (UNIT_FLAG_PLAYER_CLASS | UNIT_FLAG_CREATURE)) == 0) {
            char buf[257];
            UnitVFXInfo* info = g_VFX_info[unit->typeId];
            sprintf(buf, "graphics\\infowindow\\%s%d", info->info_picture, unit->face);
            if (unit->face == 1) {
                buf[strlen(buf) - 1] = '\0';
            }
            strcat(buf, ".bmp");
            pic->LoadFile(buf);
            pic->FlipVertical();
        } else {
            unit->RenderHeroPortrait(nullptr, pic, nullptr);
        }
        result->SelectBitmapForDraw();
        memset(g_selDrawBitmap.lpSurface, 0, 0x4a40);
        Rect rect(-1, -1, -1, -1);
        if (unit->typeId >= unit_type::monster_first && unit->typeId <= unit_type::merc_troll) {
            Point p = projectile_portrait_pos[unit->typeId - unit_type::monster_first];
            rect.left = p.x;
            rect.top = p.y;
        }
        g_bmp_t_back->FlipVertical();
        if (rect.top == -1) {
            g_bmp_t_back->DrawSubRect(8, 7, 0x24, 0x8c, 0x6c, 0xe8);
            pic->DrawSubRectMasked(8, 7, 0x24, 0x8c, 0x6c, 0xe8);
        } else {
            g_bmp_t_back->DrawSubRect(8, 7, rect.left, 0x90 - rect.top, rect.left + 0x48, 0xf0 - rect.top);
            pic->DrawSubRectMasked(8, 7, rect.left, 0x90 - rect.top, rect.left + 0x48, 0xf0 - rect.top);
        }
        g_bmp_t_back->FlipVertical();
        g_spr_t_border->Draw(0, 0, 0, 0, 0);
        delete pic;
        if (unit->unitFlags & UNIT_FLAG_REMOTE_HERO) {
            delete unit;
        }
    }
    return result;
}

// 41df23 (client: 41f7a5)
CUnit* VisPlayingArea::FindUnitByServerId(int32_t serv_id) {
    CUnit* result = nullptr;
    auto it = this->objects.begin();
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (dynamic_cast<const CUnit*>(obj) != nullptr) {
            CUnit* unit = (CUnit*)obj;
            if (unit->serverId == serv_id) {
                result = unit;
                break;
            }
        }
    }
    return result;
}

// 41dfdb (client: 41f85d)
CUnit* VisPlayingArea::PickVoiceUnit() {
    MainWindow* wnd = GetMainWindow();
    const bool is_campaign = ActiveCampaign().client_synced ||
        (wnd->net_session.internet_game != 0 && wnd->hat_settings.ishat != 0 &&
         wnd->hat_settings.deathmatch == GAME_TYPE_CAMPAIGN);
    if (wnd->sessionMode != SESSION_LOCAL_BATTLE && !is_campaign) {
        return nullptr;
    }
    if (g_settings.Acknowledgement == 0) {
        return nullptr;
    }
    std::vector<CUnit*> primary;
    std::vector<CUnit*> secondary;
    std::vector<CUnit*> tertiary;
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (!obj->IsSelected() || obj->hp <= 0) {
            continue;
        }
        CUnit* unit = dynamic_cast<CUnit*>(obj);
        if (unit == nullptr) {
            continue;
        }
        if ((unit->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
            primary.push_back(unit);
        } else if (primary.empty() && (unit->unitFlags & UNIT_FLAG_CREATURE) != 0) {
            if (unit->equipmentTokens[0] != nullptr) {
                secondary.push_back(unit);
            } else if (secondary.empty()) {
                tertiary.push_back(unit);
            }
        } else if (unit->serverId != 0 && unit->serverId < 0x15) {
            secondary.push_back(unit);
        }
    }
    if (!primary.empty()) {
        return primary[rand() % IntSize(primary)];
    }
    if (!secondary.empty()) {
        return secondary[rand() % IntSize(secondary)];
    }
    if (!tertiary.empty()) {
        return tertiary[rand() % IntSize(tertiary)];
    }
    return nullptr;
}

// 41d97e (client: 41f200)
void VisPlayingArea::UpdateDayNightCycle(int32_t arg) {
    MainWindow* wnd = GetMainWindow();
    if ((wnd->dialogsMask & DIALOG_MASK_INGAME) == 0) {
        return;
    }
    int32_t time_of_day = ((uint32_t)wnd->serverLoopCounter >> 4) + 0x168;
    if (((wnd->serverLoopCounter & 0xF) == 0 && time_of_day % 20 == 0 && g_settings.ShowTimeFlow != 0) || arg != 0) {
        UpdateDayNightLighting(time_of_day);
        this->scenario->UpdateTerrainShading(1, 1, 0, 0);
        this->ApplyTerrainLightOverrides();
        ReloadPalettes();
        this->minimap_dirty = 1;
        this->force_full_redraw = 1;
        wnd->vis_minimap->MsgProc(VIS_MSG_MINIMAP_REBUILD, 0, 0);
    }
}

// 40c83f (client: 40c8c6)
int32_t VisPlayingArea::OnMouseMove(uint32_t wparam, Point pos) {
    if ((wparam & 2) != 0) {
        int32_t dx = pos.x - g_mousept.GetX();
        int32_t dy = pos.y - g_mousept.GetY();
        int32_t cell_dx = dx / 8;
        int32_t cell_dy = dy / 8;
        if (dx != 0 || dy != 0) {
            if (cell_dx != 0 || cell_dy != 0) {
                this->MsgProc(VIS_MSG_SCROLL_VIEW, this->view_x + cell_dx, this->view_y + cell_dy);
                this->rbtn_drag = 1;
            }
            return 1;
        }
    }
    return CVisualObject::OnMouseMove(wparam, pos);
}

// 41b7b7 (client: 41d03f)
void VisPlayingArea::ComputeSoundVolumePan(int32_t xpos, int32_t ypos, int32_t* pvol, int32_t* ppan) {
    int32_t center_x = (this->view_x << 8) + (this->view_tiles_x << 7);
    int32_t center_y = (this->view_y << 8) + (this->view_tiles_y << 7);
    double dx = xpos - center_x;
    double half_x = (this->view_tiles_x > 0) ? (double)(this->view_tiles_x << 7) : 2048.0;
    double half_y = (this->view_tiles_y > 0) ? (double)(this->view_tiles_y << 7) : 2048.0;
    *ppan = (int32_t)(dx * 2000.0 / half_x);
    if (*ppan < -10000) {
        *ppan = -10000;
    }
    if (*ppan > 10000) {
        *ppan = 10000;
    }
    double dy = ypos - center_y;
    double nx = dx / half_x;
    double ny = dy / half_y;
    double norm_dist = std::sqrt(nx * nx + ny * ny);
    double vol = (1.0 - std::exp(norm_dist)) * 100.0;
    if (vol < -10000.0) {
        vol = -10000.0;
    }
    *pvol = (int32_t)vol;
}

// Tangar f_key_handler (patch hook 40caff): the retail F4-F12 case body, driven
// by the custom-hotkey map instead of the retail shortcut slots. With Shift or
// Ctrl held the keypress binds the item/spell under the cursor instead.
void VisPlayingArea::TangarHandleHotkey(uint32_t key) {
    MainWindow* wnd = GetMainWindow();

    UserShortcut* shortcut = tangar_hotkeys::LookupHotkey((int32_t)key);
    if (shortcut == nullptr && g_kbShiftState == 0 && g_kbControlState == 0) {
        return;
    }

    uint16_t kind = shortcut != nullptr ? shortcut->kind : 0;
    if ((kind != 2 || g_kbControlState != 0) && g_kbShiftState == 0) {
        wnd->vis_spellbook->MsgProc(VIS_MSG_SHORTCUT_KEY, key, g_kbControlState);
    }
    if ((kind != 1 || g_kbShiftState != 0) && g_kbControlState == 0) {
        wnd->vis_invtype1->MsgProc(VIS_MSG_SHORTCUT_KEY, key, g_kbShiftState);
    }

    // Re-lookup because ItemHotkeySet may erase the binding on toggle.
    shortcut = tangar_hotkeys::LookupHotkey((int32_t)key);
    if (shortcut != nullptr && shortcut->kind == 1) {
        if (this->IsBookOpen() == 0 && wnd->vis_spellbook->IsSpellAvailable(shortcut->item_id) != 0) {
            this->SetOrderMode(ORDER_MODE_SHORTCUT_CAST);
        } else if (this->IsBookOpen() == 0 && wnd->vis_spellbook->IsSpellEffectActive(shortcut->item_id) != 0) {
            this->SetOrderMode(ORDER_MODE_SCROLL_CAST);
        }
    }
}

// 40c902 (client: 40c989)
int32_t VisPlayingArea::OnKeyDown(uint32_t wparam) {
    MainWindow* wnd = GetMainWindow();
    // Tangar hotkey_handler (40c997): route bound item/spell keys straight into
    // the F-key logic.
    if (tangar_hotkeys::ShouldHandleHotkey(wparam)) {
        this->TangarHandleHotkey(wparam);
        return 1;
    }
    // The retail action keys (A, C, Ctrl+U, Space, ...) are configurable: the
    // switch below runs on the bound action instead of the raw key.
    const bool is_dead = this->my_unit != nullptr && this->my_unit->hp <= -40;
    tangar_keys::KeyAction action = tangar_keys::LookupPressed(wparam, is_dead);
    if (wnd->dialogsMask == DIALOG_MASK_INGAME && this->scenario != nullptr) {
        if (wnd->console_active != 0 && (action == tangar_keys::KeyAction::NONE || !tangar_keys::AllowedWhileTyping(wparam))) {
            wnd->vis_1200->OnKeyDown(wparam);
            return 0;
        }
        if (wparam >= '0' && wparam <= '9') {
            if (g_kbControlState == 0) {
                if (g_kbMenuState == 0) {
                    this->SelectControlGroup(wparam - '0');
                } else {
                    this->SelectControlGroupAndCenter(wparam - '0');
                }
            } else if (g_kbShiftState == 0) {
                this->AssignControlGroup(wparam - '0');
            } else {
                this->AddToControlGroup(wparam - '0');
            }
            return 1;
        }
        if (action == tangar_keys::KeyAction::NONE) {
            if (wparam >= VK_F4 && wparam <= VK_F12) {
                // Tangar f_key_handler (40caff): the custom-hotkey map replaces the
                // retail F4-F12 shortcut slots.
                this->TangarHandleHotkey(wparam);
            }
            return 0;
        }
        const bool can_order = this->selected_object_count != 0 && (this->selection_flags & SEL_NON_CONTROLLABLE) == 0;
        switch (action) {
        // Unit orders: the retail handler required a controllable selection (and
        // no Ctrl, which the binding's modifiers now express).
        case tangar_keys::KeyAction::ORDER_ATTACK:
            if (!can_order) {
                return 0;
            }
            this->SetOrderMode(ORDER_MODE_ATTACK);
            return 1;
        case tangar_keys::KeyAction::ORDER_CAST:
            if (!can_order) {
                return 0;
            }
            if (this->IsBookOpen() == 0) {
                this->SetOrderMode(ORDER_MODE_CAST);
            }
            return 1;
        case tangar_keys::KeyAction::ORDER_DEFEND:
            if (!can_order) {
                return 0;
            }
            this->SetOrderMode(ORDER_MODE_DEFEND);
            return 1;
        case tangar_keys::KeyAction::ORDER_GUARD:
            if (!can_order) {
                return 0;
            }
            this->SetOrderMode(ORDER_MODE_GUARD);
            return 1;
        case tangar_keys::KeyAction::ORDER_STOP:
            if (!can_order) {
                return 0;
            }
            this->SendGroupStop();
            return 1;
        case tangar_keys::KeyAction::ORDER_MOVE:
            if (!can_order) {
                return 0;
            }
            this->SetOrderMode(ORDER_MODE_MOVE);
            return 1;
        case tangar_keys::KeyAction::ORDER_PICKUP:
            if (!can_order) {
                return 0;
            }
            this->SendGroupGather();
            return 1;
        case tangar_keys::KeyAction::ORDER_RETREAT:
            if (!can_order) {
                return 0;
            }
            this->SetOrderMode(ORDER_MODE_RETREAT);
            return 1;
        case tangar_keys::KeyAction::ORDER_SWARM:
            if (!can_order) {
                return 0;
            }
            this->SetOrderMode(ORDER_MODE_SWARM);
            return 1;
        case tangar_keys::KeyAction::ORDER_STAND:
            if (!can_order) {
                return 0;
            }
            this->SetOrderMode(ORDER_MODE_AGGRESSIVE);
            return 1;

        case tangar_keys::KeyAction::CLEAR_MESSAGES:
            this->msglog.Clear();
            break;
        case tangar_keys::KeyAction::OPEN_CHAT:
            wnd->OpenConsoleInput();
            break;
        case tangar_keys::KeyAction::SCROLL_LEFT:
            this->ScrollMapX(-1);
            break;
        case tangar_keys::KeyAction::SCROLL_UP:
            this->ScrollMapY(-1);
            break;
        case tangar_keys::KeyAction::SCROLL_RIGHT:
            this->ScrollMapX(1);
            break;
        case tangar_keys::KeyAction::SCROLL_DOWN:
            this->ScrollMapY(1);
            break;
        case tangar_keys::KeyAction::TOGGLE_PANELS:
            if (this->IsBagOpen() == 0 && this->IsBookOpen() == 0) {
                wnd->vis_right_panel->MsgProc(VIS_MSG_TOGGLE_SELECT_PANEL, 0, 0);
                this->MsgProc(VIS_MSG_TOGGLE_SELECT_PANEL, 0, 0);
                wnd->vis_right_panel->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
                this->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
            } else {
                if (this->IsBagOpen() != 0) {
                    wnd->vis_right_panel->MsgProc(VIS_MSG_TOGGLE_SELECT_PANEL, 0, 0);
                    this->MsgProc(VIS_MSG_TOGGLE_SELECT_PANEL, 0, 0);
                }
                if (this->IsBookOpen() != 0) {
                    wnd->vis_right_panel->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
                    this->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
                }
            }
            break;
        case tangar_keys::KeyAction::RESPAWN:
            if (is_dead) {
                this->SendRequestRespawn();
            }
            break;
        case tangar_keys::KeyAction::TOGGLE_SPELLBOOK:
            wnd->vis_right_panel->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
            this->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
            break;
        case tangar_keys::KeyAction::TOGGLE_MSG_COLORS:
            SetMessageColors(g_MessageColors == 0);
            this->msglog.Add(txt_patch.GetLine(g_MessageColors + 0x55), clr_log_sblack, 2000);
            break;
        case tangar_keys::KeyAction::SELECT_ALL:
            this->SelectAllOwnUnits();
            break;
        case tangar_keys::KeyAction::CYCLE_FORMATION:
            this->CycleFormation();
            this->msglog.Add(TxtFile::AllLines[this->GetFormation() + 0x61], clr_log_sblack, 2000);
            break;
        case tangar_keys::KeyAction::TOGGLE_HEALTH:
            this->ToggleShowHp();
            this->msglog.Add(TxtFile::AllLines[this->show_hp + 0x64], clr_log_sblack, 2000);
            break;
        case tangar_keys::KeyAction::TOGGLE_INVENTORY:
            wnd->vis_right_panel->MsgProc(VIS_MSG_TOGGLE_SELECT_PANEL, 0, 0);
            this->MsgProc(VIS_MSG_TOGGLE_SELECT_PANEL, 0, 0);
            break;
        case tangar_keys::KeyAction::TOGGLE_CLAN_NAMES:
            if (wnd->sessionMode != SESSION_LOCAL_BATTLE) {
                g_settings.ClanNames = g_settings.ClanNames == 0;
                this->msglog.Add(TxtFile::AllLines[g_settings.ClanNames + 0x16F], clr_log_sblack, 2000);
            }
            break;
        case tangar_keys::KeyAction::TOGGLE_FLYING_HP:
            this->ToggleFlyingHp();
            this->msglog.Add(TxtFile::AllLines[this->flying_hp + 0x66], clr_log_sblack, 2000);
            break;
        case tangar_keys::KeyAction::TOGGLE_DAY_NIGHT:
            g_settings.ShowTimeFlow = g_settings.ShowTimeFlow == 0;
            this->msglog.Add(TxtFile::AllLines[g_settings.ShowTimeFlow + 0x68], clr_log_sblack, 2000);
            this->UpdateDayNightCycle(1);
            break;
        case tangar_keys::KeyAction::TOGGLE_SMOOTHING:
            g_settings.Smoothing = g_settings.Smoothing == 0;
            this->msglog.Add(TxtFile::AllLines[g_settings.Smoothing + 0x6A], clr_log_sblack, 2000);
            break;
        case tangar_keys::KeyAction::TOGGLE_NET_STATS:
            g_ShowNetStats = g_ShowNetStats == 0;
            break;
        case tangar_keys::KeyAction::HURT_SELF:
            this->SendHurtSelf();
            break;
        case tangar_keys::KeyAction::CYCLE_AUTOCAST: {
            this->CycleAutoCastGroup();
            AutoCastSettings acast_cfg(static_cast<uint8_t>(g_settings.AutoCasting));
            int32_t cast_state = acast_cfg.tier_medium != 0;
            if (acast_cfg.tier_high != 0) {
                cast_state = 2;
            }
            this->msglog.Add(txt_patch.GetLine(cast_state + 0x73), clr_log_sblack, 2000);
            break;
        }
        case tangar_keys::KeyAction::QUEST_LOG:
            if (wnd->sessionMode != SESSION_LOCAL_BATTLE) {
                wnd->PostMessage(MAIN_MSG_TOGGLE_QUEST_STATUS, 0, 0);
            }
            break;
        case tangar_keys::KeyAction::CYCLE_RETREAT:
            this->CycleWimpyMode();
            this->msglog.Add(TxtFile::AllLines[this->GetWimpyMode() + 0x5E], clr_log_sblack, 2000);
            break;
        default:
            break;
        }
    } else if ((wnd->dialogsMask & DIALOG_MASK_SHOP) != 0 && action == tangar_keys::KeyAction::TOGGLE_SPELLBOOK) {
        CVisualObject* shop = wnd->vis_root->FindChild(1000);
        if (shop != nullptr) {
            wnd->vis_right_panel->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
            this->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
            shop->MsgProc(VIS_MSG_TOGGLE_SPELL_PANEL, 0, 0);
        }
    }
    return 0;
}

// 40bd34 (client: 40bdc1)
void VisPlayingArea::UpdateWorld() {
    MainWindow* wnd = GetMainWindow();
    uint32_t update_selection = 0;

    this->anim_tick++;
    TakeDamage::UpdateDamages(&this->damage_labels);
    // Tangar showmap.xck (40BE1B): the occupancy rebuild also runs while the
    // map is revealed.
    if ((this->anim_tick & 0x1F) == 0) {
        this->RebuildLandscapeOccupancy();
    }
    if ((this->anim_tick & 0xF) == 0 && g_SoundSettings.music_allowed != 0 && this->my_unit != nullptr) {
        UpdatePositionalMusic(this->my_unit->x_pos, this->my_unit->y_pos);
    }

    std::vector<uint32_t> arr;
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->Update() == 0) {
            arr.push_back(key);
        }
    }
    for (int32_t i = 0; i < IntSize(arr); i++) {
        CGameObject* obj;
        MapLookup(this->objects, arr[i], obj);
        this->objects.erase(arr[i]);
        TakeDamage::RemoveDamagesFor(&this->damage_labels, (CUnit*)obj);
        if (obj->IsSelected() != 0) {
            this->order_mode = ORDER_MODE_NONE;
            wnd->vis_spellbook->ClearSpellSelection();
            wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
        }
        if (this->hovered_unit == (CUnit*)obj) {
            this->hovered_unit = nullptr;
            this->hovered_unit_id = 0;
        }
        if (this->primary_selected_object == obj) {
            this->primary_selected_object = nullptr;
        }
        delete obj;
    }
    if (!arr.empty()) {
        update_selection = 1;
    }

    this->TickLightningCells();
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        update_selection = update_selection | obj->UpdateBlockedState();
    }
    if (update_selection != 0) {
        this->UpdateSelectionState();
    }

    arr.clear();
    for (auto it = this->projectiles.begin(); it != this->projectiles.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->Update() == 0) {
            arr.push_back(key);
        }
    }
    for (int32_t i = 0; i < IntSize(arr); i++) {
        CGameObject* obj;
        MapLookup(this->projectiles, arr[i], obj);
        this->projectiles.erase(arr[i]);
        delete obj;
    }
}

// 417b42 (client: 419313)
void VisPlayingArea::IssueOrderAtCursor(Point* pt) {
    MainWindow* wnd = GetMainWindow();
    Rect select_rect = g_mousept.GetSelectFrame();
    select_rect.right = pt->x;
    select_rect.bottom = pt->y;
    select_rect.NormalizeRect();
    int32_t min_size = g_ScreenSize.right * 10 / 0x280;
    if (select_rect.IsRectEmpty()) {
        select_rect.InflateRect(1, 1);
    }
    if (select_rect.Width() > min_size || select_rect.Height() > min_size) {
        this->SelectUnitsInRect(&select_rect);
        return;
    }
    CSprite256* cursor_sprite = g_mousept.GetCursorSprite();
    if (this->selected_object_count == 0) {
        this->SelectUnitsInRect(&select_rect);
        return;
    }
    uint16_t target_id = (uint16_t)this->hovered_unit_id;
    if (cursor_sprite == g_Cursors[CURSOR_ATTACK]->GetSprite()) {
        if (target_id != 0 && dynamic_cast<const CUnit*>(static_cast<const CGameObject*>(this->hovered_unit)) != nullptr) {
            this->SendGroupAttack(target_id);
        } else {
            this->SendGroupMove(this->last_mouse_tile_x, this->last_mouse_tile_y);
        }
    } else if (cursor_sprite == g_Cursors[CURSOR_SWARM]->GetSprite()) {
        this->SendGroupAttackMove(this->last_mouse_tile_x, this->last_mouse_tile_y);
    } else if (cursor_sprite == g_Cursors[CURSOR_MOVE]->GetSprite()) {
        this->SendGroupMove(this->last_mouse_tile_x, this->last_mouse_tile_y);
    } else if (cursor_sprite == g_Cursors[CURSOR_PATROL]->GetSprite()) {
        this->SendGroupPatrol(this->last_mouse_tile_x, this->last_mouse_tile_y);
    } else if (cursor_sprite == g_Cursors[CURSOR_DEFEND]->GetSprite()) {
        if (target_id != 0) {
            this->SendGroupAttackTarget(target_id);
        }
    } else if (cursor_sprite == g_Cursors[CURSOR_SELECT]->GetSprite()) {
        this->SelectUnitsInRect(&select_rect);
    } else if (cursor_sprite == g_Cursors[CURSOR_PICKUP]->GetSprite()) {
        this->SendGroupPickup(this->last_mouse_tile_x, this->last_mouse_tile_y);
    } else if (cursor_sprite == g_Cursors[CURSOR_TOWN]->GetSprite()) {
        this->SendGroupEnterBuilding(target_id);
    } else if (cursor_sprite == g_Cursors[CURSOR_CAST]->GetSprite()) {
        int32_t spell_pos = wnd->vis_spellbook->GetActiveSlot();
        if (spell_pos >= 0) {
            if (target_id != 0) {
                if (dynamic_cast<const CUnit*>(static_cast<const CGameObject*>(this->hovered_unit)) != nullptr && wnd->vis_spellbook->NeedsUnitTarget() != 0) {
                    this->SendGroupCastAtUnit(target_id, spell_pos + 1);
                } else {
                    this->SendGroupCastAtPosition(this->last_mouse_tile_x, this->last_mouse_tile_y, spell_pos + 1);
                }
            } else if (wnd->vis_spellbook->NeedsUnitTarget() == 0) {
                this->SendGroupCastAtPosition(this->last_mouse_tile_x, this->last_mouse_tile_y, spell_pos + 1);
            }
            if (this->order_mode == ORDER_MODE_CAST && this->IsBookOpen() != 0) {
                this->CloseSpellBook();
            }
        }
    }
    if (this->order_mode != ORDER_MODE_NONE) {
        this->order_mode = ORDER_MODE_NONE;
        wnd->vis_spellbook->ClearSpellSelection();
        wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
    }
}

// 417f09 (client: 4196d2)
void VisPlayingArea::SelectUnitsInRect(Rect* rect) {
    MainWindow* wnd = GetMainWindow();
    int32_t min_size = g_ScreenSize.right * 10 / 0x280;
    int32_t small_rect = rect->Width() < min_size && rect->Height() < min_size;
    int32_t selected = g_kbShiftState == 0;
    if (small_rect == 0 && g_kbShiftState == 0) {
        selected = 0;
        for (int32_t i = this->hit_count - 1; i >= 0; i--) {
            Rect unit_rect = this->hit_rects[i];
            Rect intersection;
            unit_rect.NormalizeRect();
            intersection.IntersectRect(&unit_rect, rect);
            if (intersection.Width() * intersection.Height() > 10) {
                CGameObject* obj;
                if (MapLookup(this->objects, this->hit_unit_ids[i], obj) &&
                    obj->map_player == this->my_main_unit && dynamic_cast<const CStructure*>(obj) == nullptr) {
                    selected = 1;
                }
            }
        }
        if (selected == 0) {
            return;
        }
    }
    CGameObject* click_obj = nullptr;
    if (small_rect != 0) {
        // Prefer units over structures on single clicks so a structure's selection box
        // neither blocks selecting a nearby unit nor suppresses deselecting the old selection.
        for (int32_t i = this->hit_count - 1; i >= 0; i--) {
            Rect unit_rect = this->hit_rects[i];
            Rect intersection;
            unit_rect.NormalizeRect();
            if (!intersection.IntersectRect(&unit_rect, rect)) {
                continue;
            }
            CGameObject* obj;
            if (!MapLookup(this->objects, this->hit_unit_ids[i], obj)) {
                continue;
            }
            if (dynamic_cast<const CStructure*>(obj) != nullptr) {
                if (click_obj == nullptr) {
                    click_obj = obj;
                }
                continue;
            }
            click_obj = obj;
            break;
        }
        if (g_kbShiftState == 0 && click_obj != nullptr && dynamic_cast<const CStructure*>(click_obj) != nullptr) {
            selected = 0;
        }
    }
    if (selected != 0) {
        for (auto it = this->objects.begin(); it != this->objects.end(); ) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
            obj->SetSelected(0);
        }
    }
    if (small_rect != 0) {
        if (click_obj != nullptr) {
            if (g_kbShiftState != 0) {
                if (click_obj->map_player == this->my_main_unit && (this->selection_flags & SEL_FOREIGN) == 0) {
                    click_obj->SetSelected(click_obj->IsSelected() == 0);
                }
            } else if (dynamic_cast<const CStructure*>(click_obj) == nullptr) {
                click_obj->SetSelected(1);
            }
        }
    } else {
        for (int32_t i = this->hit_count - 1; i >= 0; i--) {
            Rect unit_rect = this->hit_rects[i];
            Rect intersection;
            unit_rect.NormalizeRect();
            intersection.IntersectRect(&unit_rect, rect);
            if (intersection.Width() * intersection.Height() <= 10) {
                continue;
            }
            CGameObject* obj;
            if (!MapLookup(this->objects, this->hit_unit_ids[i], obj)) {
                continue;
            }
            if (g_kbShiftState != 0) {
                if (obj->map_player == this->my_main_unit && (this->selection_flags & SEL_FOREIGN) == 0) {
                    obj->SetSelected(obj->IsSelected() == 0);
                }
            } else if (obj->map_player == this->my_main_unit && dynamic_cast<const CStructure*>(obj) == nullptr) {
                obj->SetSelected(1);
            }
        }
    }
    this->UpdateSelectionState();
    if (g_kbMenuState != 0 && this->selected_object_count == 1 && this->primary_selected_object->GetControlGroup() >= 0) {
        this->SelectControlGroup(this->primary_selected_object->GetControlGroup());
    }
    this->order_mode = ORDER_MODE_NONE;
    wnd->vis_spellbook->ClearSpellSelection();
    wnd->vis_ordertoolbar->MsgProc(VIS_MSG_ORDERS_CLEAR, 0, 0);
    if (g_kbShiftState == 0 && this->selected_object_count != 0 && (this->selection_flags & SEL_GROUND_UNIT) != 0 && (this->selection_flags & SEL_FOREIGN) == 0) {
        CUnit* unit = this->PickVoiceUnit();
        if (unit != nullptr) {
            unit->PlaySelectVoice();
        }
    }
}

// 40c112 (client: 40c199)
void VisPlayingArea::TickLightningCells() {
    for (auto it = this->lightning_cells.begin(); it != this->lightning_cells.end(); ) {
        uint16_t key;
        uint32_t value;
        auto _cur_it = it++; key = _cur_it->first; value = _cur_it->second;
        value++;
        if (value < 0x16) {
            this->lightning_cells[key] = value;
        } else {
            this->lightning_cells.erase(key);
        }
    }
}

// 40c18b (client: 40c212)
void VisPlayingArea::RebuildLandscapeOccupancy() {
    this->minimap_dirty = 1;
    this->full_redraw_requested = 1;
    uint16_t* landscape = this->scenario->GetLandscape();
    int32_t count = this->map_width * this->map_height;
    for (int32_t i = 0; i < count; i++) {
        landscape[i] &= ~LandscapeTile::FOW_VISIBLE_NOW_BIT;
    }
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        obj->MarkOccupancy();
    }
}

// 40c232 (client: 40c2b9)
int32_t VisPlayingArea::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    MainWindow* wnd = GetMainWindow();
    int32_t result = CVisualObject::MsgProc(msg, wparam, lparam);
    if (result != 0) {
        return result;
    }
    switch (msg) {
    case VIS_MSG_WORLD_TICK:
        this->UpdateWorld();
        this->msglog.Update();
        this->UpdateDayNightCycle(0);
        break;
    case VIS_MSG_FRAME_TICK:
        this->RenderWorldFrame();
        break;
    case VIS_MSG_CANCEL_ORDER:
        this->CancelOrderMode();
        result = 1;
        break;
    case VIS_MSG_SCROLL_VIEW:
        this->ScrollViewTo(wparam, lparam);
        result = 1;
        break;
    case VIS_MSG_ORDER_MODE_CHANGED:
        g_SfxArray[sfx_id::order_select]->Play(g_SoundSettings.sfx_pos, 0, 0, 0xDC, 0);
        this->SetOrderMode(wparam + 1);
        result = 1;
        break;
    case VIS_MSG_TOGGLE_SELECT_PANEL:
        if (this->IsBagOpen()) {
            this->CloseBag();
        } else {
            this->OpenBag();
        }
        if (g_mousept.GetSelectState() != 0) {
            g_mousept.ResetStates();
            wnd->ApplyCursorClip();
            this->UpdateMapCursor();
            Point pt(g_mousept.GetX(), g_mousept.GetY());
            this->IssueOrderAtCursor(&pt);
        }
        result = 1;
        break;
    case VIS_MSG_TOGGLE_SPELL_PANEL:
        if (this->IsBookOpen()) {
            this->CloseSpellBook();
        } else {
            this->OpenSpellBook();
        }
        if (g_mousept.GetSelectState() != 0) {
            g_mousept.ResetStates();
            wnd->ApplyCursorClip();
            this->UpdateMapCursor();
            Point pt(g_mousept.GetX(), g_mousept.GetY());
            this->IssueOrderAtCursor(&pt);
        }
        result = 1;
        break;
    case VIS_MSG_AMBIENT_STOP:
        if ((wnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
            this->ambient_view_x = -1;
            this->ambient_view_y = -1;
            this->UpdateAmbientSounds();
            result = 0;
        }
        break;
    }
    return result;
}

// 40c633 (client: 40c6ba)
int32_t VisPlayingArea::OnLButtonUp(uint32_t wparam, Point pos) {
    MainWindow* wnd = GetMainWindow();
    if (wnd->dialogsMask != DIALOG_MASK_INGAME) {
        this->campaign_dialog_icon_pressed = 0;
        return 0;
    }
    if (this->campaign_dialog_icon_pressed != 0) {
        this->campaign_dialog_icon_pressed = 0;
        Rect dlg_icon_rc = this->GetCampaignDialogIconRect();
        if (!dlg_icon_rc.IsRectEmpty() && dlg_icon_rc.PtInRect(pos)) {
            const auto& dialogs = ActiveCampaign().client_mission_dialogs;
            int32_t unread_count = 0;
            uint32_t single_unread_id = 0;
            for (const CampaignMissionDialogEntry& entry : dialogs) {
                if (entry.unread) {
                    unread_count++;
                    single_unread_id = entry.event_id;
                }
            }
            if (unread_count == 1) {
                wnd->PostMessage(MAIN_MSG_OPEN_MISSION_DIALOG, single_unread_id, 0);
            } else {
                wnd->PostMessage(MAIN_MSG_SHOW_MISSION_DIALOGS, 0, 0);
            }
        }
        return 1;
    }
    if (g_mousept.GetSelectState() != 0) {
        g_mousept.ResetStates();
        wnd->ApplyCursorClip();
        this->UpdateMapCursor();
        this->IssueOrderAtCursor(&pos);
    }
    if (wnd->drag_entry != nullptr) {
        if (this->selected_object_count == 1 && this->primary_selected_object != nullptr) {
            int32_t tile_x = this->primary_selected_object->tileX;
            int32_t tile_y = this->primary_selected_object->tileY;
            if (this->hovered_unit != nullptr && dynamic_cast<const CUnit*>(static_cast<const CGameObject*>(this->hovered_unit)) != nullptr && (this->hovered_unit->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0 &&
                abs(this->hovered_unit->tileX - this->primary_selected_object->tileX) <= 2 && abs(this->hovered_unit->tileY - this->primary_selected_object->tileY) <= 2) {
                tile_x = this->hovered_unit->tileX;
                tile_y = this->hovered_unit->tileY;
            }
            if (wnd->drag_entry->IsEmpty() != 0) {
                this->SendDropGold(wnd->drag_entry->count, tile_x | (tile_y << 8));
            } else {
                this->SendItemOperation(wnd->drag_src_tab, wnd->drag_src_slot, TRANSFER_DST_GROUND, tile_x | (tile_y << 8), wnd->drag_entry->count);
            }
        }
        delete wnd->drag_entry;
        g_Cursors[0]->Use();
        wnd->ResetItemCursor();
    }
    return 1;
}

// 41c630 (client: 41deb8)
void VisPlayingArea::ApplyLandscapeFlags(std::vector<uint16_t>* data) {
    if (data->empty()) {
        return;
    }
    uint16_t flag = (*data)[0];
    if (flag != 0) {
        flag = LandscapeTile::SCORCHED_OR_IMP_FLAG;
    }
    if (this->map_width <= 16 || this->map_height <= 8) {
        data->clear();
        return;
    }
    uint16_t* land = this->scenario->GetLandscape();
    int32_t x = 8;
    int32_t y = 8;
    for (size_t run_idx = 1; run_idx < data->size() && y < this->map_height; ++run_idx) {
        uint16_t count = (*data)[run_idx];
        for (int32_t i = 0; i < count && y < this->map_height; i++) {
            uint16_t* cell = land + x + y * this->map_width;
            *cell = (*cell & ~LandscapeTile::SCORCHED_OR_IMP_FLAG) | flag;
            x++;
            if (x == this->map_width - 8) {
                x = 8;
                y++;
            }
        }
        flag ^= LandscapeTile::SCORCHED_OR_IMP_FLAG;
    }
    data->clear();
}

// 41c4a1 (client: 41dd29)
void VisPlayingArea::LoadScenario(const char* name) {
    MainWindow* wnd = GetMainWindow();
    delete this->scenario;
    std::string str(name);
    if (wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        str = "scenario\\" + str;
    }
    this->scenario = new Scenario(str.c_str());
    this->minimap_dirty = 1;
    this->SetScenario(this->scenario);
    if (!g_StructuresInfo.empty()) {
        for (auto it = this->objects.begin(); it != this->objects.end(); ) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
            obj->UpdateMapPosition();
        }
    }
    wnd->vis_right_panel->MsgProc(VIS_MSG_SET_MAP_CONTEXT, reinterpret_cast<uintptr_t>(this), 0);
    this->UpdateDayNightCycle(1);
    LoadTerrainTiles(this->scenario->terrain_tile_mask);
    this->quest_map->RemovePlayerQuests(0);
}

// 403395 (client: 403418)
VisPlayingArea::~VisPlayingArea() {
    delete this->campaign_dialog_icon_sprite;
    this->campaign_dialog_icon_sprite = nullptr;
    delete this->scratch_tile;
    this->FreeTileGrids();
    delete this->scenario;

    auto it = this->objects.begin();
    while (it != this->objects.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        delete obj;
    }

    it = this->projectiles.begin();
    while (it != this->projectiles.end()) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        delete obj;
    }

    for (MapPlayerData* data : this->map_players) {
        delete data;
    }

    delete this->quest_map;

    while (!this->hero_inventory.empty()) {
        Item* item = this->hero_inventory[0];
        delete item;
        VecRemoveAt(this->hero_inventory, 0);
    }

    for (int32_t i = 0; i < 12; i++) {
        delete this->hero_equipment[i];
    }
}

// 4764bc (client: 47a208)
uint8_t* __cdecl UpdateDayNightLighting(int32_t val) {
    if (g_settings.ShowTimeFlow == 0) {
        g_DeltaCLR.r = 0;
        g_DeltaCLR.g = 0;
        g_DeltaCLR.b = 0;
        g_DeltaCLR.brightness = 0xE;
        g_DeltaCLR.contrast = 0x20;
        g_DeltaCLR.shade_delta = 4;
        g_DeltaCLR.lit_delta = 2;
        g_DeltaCLR.sun_angle = kPi / 4.0;
        return &g_DeltaCLR.r;
    }

    int32_t hour = (val / 60) % 24;
    if (hour >= 6 && hour < 18) {
        g_DeltaCLR.r = 0;
        g_DeltaCLR.g = 0;
        g_DeltaCLR.b = 0;
        g_DeltaCLR.brightness = 0xE;
        g_DeltaCLR.contrast = 0x20;
        g_DeltaCLR.shade_delta = 4;
        g_DeltaCLR.lit_delta = 2;
        g_DeltaCLR.sun_angle = ((double)((val + 0x168) % 0x2D0) * kPi) / 2.0 / 720.0 - kPi / 4.0;
    } else if (hour < 2 || hour >= 22) {
        g_DeltaCLR.r = 0;
        g_DeltaCLR.g = 12;
        g_DeltaCLR.b = 48;
        g_DeltaCLR.brightness = 0x20;
        g_DeltaCLR.contrast = 8;
        g_DeltaCLR.shade_delta = 8;
        g_DeltaCLR.lit_delta = 4;
        g_DeltaCLR.sun_angle = kPi / 4.0 - (((double)((val + 0x78) % 0xF0) * kPi) / 2.0) / 240.0;
    } else {
        int32_t delta = val % 0x78;
        if (hour < 4) {
            g_DeltaCLR.r = (uint8_t)((delta * 0x18) / 0x78);
            g_DeltaCLR.g = 12;
            g_DeltaCLR.b = (uint8_t)(0x30 - (delta * 0x30) / 0x78);
            g_DeltaCLR.brightness = 0x20 - (delta * 4) / 0x78;
            g_DeltaCLR.contrast = (delta * 0xC) / 0x78 + 8;
            g_DeltaCLR.shade_delta = 6;
            g_DeltaCLR.lit_delta = 3;
            g_DeltaCLR.sun_angle = -(kPi / 4.0);
        } else if (hour < 6) {
            g_DeltaCLR.r = (uint8_t)(0x18 - (delta * 0x18) / 0x78);
            g_DeltaCLR.g = (uint8_t)(12 - (delta * 0xC) / 0x78);
            g_DeltaCLR.b = 0;
            g_DeltaCLR.brightness = 0x1C - (delta * 0xE) / 0x78;
            g_DeltaCLR.contrast = (delta * 0xC) / 0x78 + 0x14;
            g_DeltaCLR.shade_delta = 6;
            g_DeltaCLR.lit_delta = 3;
            g_DeltaCLR.sun_angle = -(kPi / 4.0);
        } else if (hour < 20) {
            g_DeltaCLR.r = (uint8_t)((delta * 0x18) / 0x78);
            g_DeltaCLR.g = 0;
            g_DeltaCLR.b = (uint8_t)((delta * 8) / 0x78);
            g_DeltaCLR.brightness = (delta * 10) / 0x78 + 0xE;
            g_DeltaCLR.contrast = 0x20 - (delta * 0xC) / 0x78;
            g_DeltaCLR.shade_delta = 6;
            g_DeltaCLR.lit_delta = 3;
            g_DeltaCLR.sun_angle = kPi / 4.0;
        } else {
            g_DeltaCLR.r = (uint8_t)(0x18 - (delta * 0x18) / 0x78);
            g_DeltaCLR.g = (uint8_t)((delta * 0xC) / 0x78);
            g_DeltaCLR.b = (uint8_t)((delta * 0x28) / 0x78 + 8);
            g_DeltaCLR.brightness = ((delta * 8) / 0x78) + 0x18;
            g_DeltaCLR.contrast = 0x14 - (delta * 0xC) / 0x78;
            g_DeltaCLR.shade_delta = 6;
            g_DeltaCLR.lit_delta = 3;
            g_DeltaCLR.sun_angle = kPi / 4.0;
        }
    }
    return &g_DeltaCLR.r;
}

// 47fa75 (client: 48392f)
void ReloadPalettes() {
    g_mousept.Update();
    for (UnitVFXInfo* vfx : g_VFX_info) {
        if (vfx != nullptr) {
            for (int32_t j = 0; j < vfx->palette; j++) {
                if (vfx->palettes[j] != nullptr) {
                    vfx->palettes[j]->Free();
                }
            }
        }
    }
    g_mousept.Update();
    for (int32_t i = 0; i < 16; i++) {
        CGamePalette* pal = new CGamePalette();
        pal->SetPalette(g_human_pals_data[i], 0x10, 2, 1);
        if (g_Human_palettes[i] != nullptr) {
            delete g_Human_palettes[i];
        }
        g_Human_palettes[i] = pal;
        for (int32_t j = 0; j < 8; j++) {
            uint16_t clr = pal->GetPalette(15 - j)[0xa4];
            g_colors_human_pals[i][j * 2] = clr;
            g_colors_human_pals[i][j * 2 + 1] = clr;
        }
    }
    g_mousept.Update();
    for (int32_t i = 0; i < 32; i++) {
        if (g_ter_tiles(0, i) != nullptr) {
            g_ter_tiles(0, i)->ResetPalette(0x60, 3, 1);
            g_TerPalettes[i] = &g_ter_tiles(0, i)->palette;
        }
    }
    g_mousept.Update();
    for (GfxFile* gfx : g_GfxFiles) {
        if (gfx != nullptr && gfx->inited != 0 && gfx->spr != nullptr) {
            gfx->spr->palette.Free();
            gfx->spr->ResetPalette(0x10, 2, 1);
        }
    }
    g_mousept.Update();
    for (StructureInfo* structure : g_StructuresInfo) {
        if (structure != nullptr && structure->inited != 0) {
            structure->spr->palette.Free();
            structure->spr->ResetPalette(0x10, 2, 1);
        }
    }
    g_mousept.Update();
    for (ProjectileInfo* projectile : g_ProjectileInfos) {
        if (projectile != nullptr && projectile->inited != 0 && projectile->palette != 0 && projectile->a16 == 0) {
            projectile->sprite1->palette.Free();
            projectile->sprite1->ResetPalette(0x10, 2, 1);
        }
    }
    g_mousept.Update();
    g_spr_backpack->palette.Free();
    g_spr_backpack->ResetPalette(0x10, 2, 1);

    // terreno-палитры перестроены под новый g_DeltaCLR (цикл день/ночь).
    // GPU-рендер (TerrainGL3) ничего не перестраивает: он хранит в атласе
    // исходные RGB пикселей, а затемнение считает в шейдере формулой
    // (rgb + delta) * j / 32, где delta = g_DeltaCLR приходит юниформом
    // каждый кадр.  SpriteGL3 запекает палитру в атлас, поэтому сбрасываем кэш.
    GetSpriteGL3().MarkCacheDirty();
}

// 477b59 (client: 47b899)
void __cdecl LoadTerrainTiles(uint32_t val) {
    if ((g_VideoOptionFlags & 2) != 0) {
        if (val != 0) {
            delete g_TerDirtBmp;
            g_TerDirtBmp = new CBmp256("graphics\\terrain.3d\\dirt.bmp");
        }
        for (int32_t i = 0; i < 32; i++) {
            if ((val & (1 << i)) == 0) {
                for (int32_t j = 0; j < 4; j++) {
                    if (g_ter_tiles(j, i) != nullptr) {
                        delete g_ter_tiles(j, i);
                        g_ter_tiles(j, i) = nullptr;
                    }
                }
            } else {
                for (int32_t j = 0; j < 4; j++) {
                    if (g_ter_tiles(j, i) != nullptr) {
                        delete g_ter_tiles(j, i);
                    }
                    int32_t tile_group = (i >> 2) + 1;
                    int32_t tile_num = j + (i & 3) * 4;
                    char name[256];
                    if (tile_num < 10) {
                        sprintf(name, "graphics\\terrain.3d\\tile%d-0%d.bmp", tile_group, tile_num);
                    } else {
                        sprintf(name, "graphics\\terrain.3d\\tile%d-%d.bmp", tile_group, tile_num);
                    }
                    g_ter_tiles(j, i) = new CBmp256(name);
                    g_mousept.Update();
                }
            }
        }
        return;
    }
    if (val != 0) {
        delete g_TerDirtBmp;
        g_TerDirtBmp = new CBmp256("graphics\\terrain\\dirt.bmp");
    }
    for (int32_t i = 0; i < 32; i++) {
        if ((val & (1 << i)) == 0) {
            for (int32_t j = 0; j < 4; j++) {
                if (g_ter_tiles(j, i) != nullptr) {
                    delete g_ter_tiles(j, i);
                    g_ter_tiles(j, i) = nullptr;
                }
            }
        } else {
            for (int32_t j = 0; j < 4; j++) {
                if (g_ter_tiles(j, i) != nullptr) {
                    delete g_ter_tiles(j, i);
                }
                int32_t tile_group = (i >> 2) + 1;
                int32_t tile_num = j + (i & 3) * 4;
                char name[256];
                if (tile_num < 10) {
                    sprintf(name, "graphics\\terrain\\tile%d-0%d.bmp", tile_group, tile_num);
                } else {
                    sprintf(name, "graphics\\terrain\\tile%d-%d.bmp", tile_group, tile_num);
                }
                g_ter_tiles(j, i) = new CBmp256(name);
                g_mousept.Update();
            }
        }
    }
    for (int32_t i = 0; i < 32; i++) {
        if (g_ter_tiles(0, i) != nullptr) {
            g_ter_tiles(0, i)->ResetPalette(0x60, 3, 1);
            g_TerPalettes[i] = &g_ter_tiles(0, i)->palette;
        }
    }

#ifndef A2TANGAR_HAT
    SyncEdgeTerrainTiles(val != 0 && tangar_cfg::map_edge);
#endif
    // Тайлы перезагружены (индексы пикселей и palette_data изменились).
    // GPU-рендер должен перестроить атлас с исходными RGB — лениво, в BeginFrame.
    GetTerrainGL3().MarkAtlasDirty();
    GetSpriteGL3().MarkCacheDirty();
}

// 47b24e (client: 47f108)
void LoadVfxData() {

    RegFile reg("graphics\\units\\units.reg");

    int32_t file_count = reg.GetInt("Global", "FileCount", 0);
    int32_t unit_count = reg.GetInt("Global", "UnitCount", 0);

    std::string tmp;
    for (int32_t i = 0; i < file_count; i++) {
        tmp = StrFormat("File%d", i);
        char buf[256];
        buf[0] = 0;

        reg.GetSizedString("Files", tmp.c_str(), "", buf, sizeof(buf));
        if (buf[0] == '\0') {
            tmp = StrFormat("File%d ", i);
            reg.GetSizedString("Files", tmp.c_str(), "", buf, sizeof(buf));
        }
        g_UnitGfxFiles.push_back(new UnitGfxFile(buf));
    }

    for (int32_t i = 0; i < unit_count; i++) {
        g_mousept.Update();

        tmp = StrFormat("Unit%d", i);

        UnitVFXInfo* inf = new UnitVFXInfo();
        inf->ID = reg.GetInt(tmp.c_str(), "ID", -1);
        inf->N = i;

        int32_t parentid = reg.GetInt(tmp.c_str(), "Parent", -1);

        UnitVFXInfo* pinfo = nullptr;
        std::string ptmp;
        if (parentid != -1) {
            pinfo = g_VFX_info[parentid];
            ptmp = StrFormat("Unit%d", pinfo->N);
        }

        int32_t t = -1;
        if (pinfo) {
            t = pinfo->file;
        }

        inf->file = reg.GetInt(tmp.c_str(), "File", pinfo != nullptr ? pinfo->file : -1);
        inf->index = reg.GetInt(tmp.c_str(), "Index", pinfo != nullptr ? pinfo->index : -1);
        inf->move_phases = reg.GetInt(tmp.c_str(), "MovePhases", pinfo != nullptr ? pinfo->move_phases : -1);
        inf->move_begin_phases = reg.GetInt(tmp.c_str(), "MoveBeginPhases", pinfo != nullptr ? pinfo->move_begin_phases : -1);
        inf->attack_phases = reg.GetInt(tmp.c_str(), "AttackPhases", pinfo != nullptr ? pinfo->attack_phases : -1);
        inf->dying_phases = reg.GetInt(tmp.c_str(), "DyingPhases", pinfo != nullptr ? pinfo->dying_phases : -1);
        inf->bone_phases = reg.GetInt(tmp.c_str(), "BonePhases", pinfo != nullptr ? pinfo->bone_phases : -1);
        inf->idle_phases = reg.GetInt(tmp.c_str(), "IdlePhases", pinfo != nullptr ? pinfo->idle_phases : 0);
        inf->width = reg.GetInt(tmp.c_str(), "Width", pinfo != nullptr ? pinfo->width : -1);
        inf->height = reg.GetInt(tmp.c_str(), "Height", pinfo != nullptr ? pinfo->height : -1);
        inf->center_x = reg.GetInt(tmp.c_str(), "CenterX", pinfo != nullptr ? pinfo->center_x : -1);
        inf->center_y = reg.GetInt(tmp.c_str(), "CenterY", pinfo != nullptr ? pinfo->center_y : -1);
        inf->selection.left = reg.GetInt(tmp.c_str(), "SelectionX1", pinfo != nullptr ? pinfo->selection.left : -1);
        inf->selection.top = reg.GetInt(tmp.c_str(), "SelectionY1", pinfo != nullptr ? pinfo->selection.top : -1);
        inf->selection.right = reg.GetInt(tmp.c_str(), "SelectionX2", pinfo != nullptr ? pinfo->selection.right : -1);
        inf->selection.bottom = reg.GetInt(tmp.c_str(), "SelectionY2", pinfo != nullptr ? pinfo->selection.bottom : -1);
        inf->dying = reg.GetInt(tmp.c_str(), "Dying", pinfo != nullptr ? pinfo->dying : 0);
        inf->palette = reg.GetInt(tmp.c_str(), "Palette", pinfo != nullptr ? pinfo->palette : 0);

        reg.GetSizedString(tmp.c_str(), "DescText", "", inf->desc_text, sizeof(inf->desc_text));

        for (int j = 0; j < inf->palette; j++) {
            inf->palettes[j] = new CGamePalette();

            std::string pfile = g_UnitGfxFiles[inf->file]->fname;
            pfile = StrLeft(pfile, StrReverseFind(pfile, '\\'));
            if (j == 0) {
                pfile += "\\palette.pal";
            } else {
                std::string pf;
                pf = StrFormat("\\palette%d.pal", j + 1);
                pfile += pf;
            }

            ResArchiveFile f;
            f.Open(pfile.c_str(), BinaryFile::kRead);
            f.Seek(0x36, BinaryFile::kBegin);

            inf->palette_datas[j] = new uint8_t[256 * 4];
            f.Read(inf->palette_datas[j], 256 * 4);
            f.Close();
        }
        
        inf->flip = reg.GetInt(tmp.c_str(), "Flip", pinfo != nullptr ? pinfo->flip : 0);

        reg.GetInt32Array(tmp.c_str(), "Sound", &inf->sound);
        if (inf->sound.empty() && pinfo) {
            inf->sound = pinfo->sound;
        }

        inf->tile_size = reg.GetInt(tmp.c_str(), "TileSize", pinfo != nullptr ? pinfo->tile_size : 1);
        inf->projectile = reg.GetInt(tmp.c_str(), "Projectile", pinfo != nullptr ? pinfo->projectile : 0);

        reg.GetSizedString(tmp.c_str(), "InfoPicture", "", inf->info_picture, sizeof(inf->info_picture));
        if (strlen(inf->info_picture) == 0 && pinfo) {
            strcpy(inf->info_picture, pinfo->info_picture);
        }

        inf->shoot_delay = reg.GetInt(tmp.c_str(), "ShootDelay", pinfo != nullptr ? pinfo->shoot_delay : 0);
        inf->attack_delay = reg.GetInt(tmp.c_str(), "AttackDelay", pinfo != nullptr ? pinfo->attack_delay : 0);
        inf->z = reg.GetInt(tmp.c_str(), "Z", pinfo != nullptr ? pinfo->z : 0);

        reg.GetInt32Array(tmp.c_str(), "ShootOffset", &inf->shoot_offset);
        if (inf->shoot_offset.empty() && pinfo) {
            inf->shoot_offset = pinfo->shoot_offset;
        }

        std::vector<uint32_t> local_2b4;
        std::vector<uint32_t> local_4d0;

        reg.GetInt32Array(tmp.c_str(), "MoveAnimTime", &local_2b4);
        if (local_2b4.empty() && pinfo) {
            reg.GetInt32Array(ptmp.c_str(), "MoveAnimTime", &local_2b4);
        }

        reg.GetInt32Array(tmp.c_str(), "MoveAnimFrame", &local_4d0);
        if (local_4d0.empty() && pinfo) {
            reg.GetInt32Array(ptmp.c_str(), "MoveAnimFrame", &local_4d0);
        }

        while (!local_2b4.empty() && !local_4d0.empty()) {
            for (uint32_t j = 0; j < local_2b4[0]; j++) {
                inf->move_anim_frames.push_back(local_4d0[0]);
            }
            VecRemoveAt(local_2b4, 0);
            VecRemoveAt(local_4d0, 0);
        }
        inf->move_anim_frame_cnt = IntSize(inf->move_anim_frames);

        reg.GetInt32Array(tmp.c_str(), "IdleAnimTime", &local_2b4);
        if (local_2b4.empty() && pinfo) {
            reg.GetInt32Array(ptmp.c_str(), "IdleAnimTime", &local_2b4);
        }

        reg.GetInt32Array(tmp.c_str(), "IdleAnimFrame", &local_4d0);
        if (local_4d0.empty() && pinfo) {
            reg.GetInt32Array(ptmp.c_str(), "IdleAnimFrame", &local_4d0);
        }

        while (!local_2b4.empty() && !local_4d0.empty()) {
            for (uint32_t j = 0; j < local_2b4[0]; j++) {
                inf->idle_anim_frames.push_back(local_4d0[0]);
            }
            VecRemoveAt(local_2b4, 0);
            VecRemoveAt(local_4d0, 0);
        }
        inf->idle_anim_frame_cnt = IntSize(inf->idle_anim_frames);

        reg.GetInt32Array(tmp.c_str(), "AttackAnimTime", &local_2b4);
        if (local_2b4.empty() && pinfo) {
            reg.GetInt32Array(ptmp.c_str(), "AttackAnimTime", &local_2b4);
        }

        reg.GetInt32Array(tmp.c_str(), "AttackAnimFrame", &local_4d0);
        if (local_4d0.empty() && pinfo) {
            reg.GetInt32Array(ptmp.c_str(), "AttackAnimFrame", &local_4d0);
        }

        while (!local_2b4.empty() && !local_4d0.empty()) {
            for (uint32_t j = 0; j < local_2b4[0]; j++) {
                inf->attack_anim_frames.push_back(local_4d0[0]);
            }
            VecRemoveAt(local_2b4, 0);
            VecRemoveAt(local_4d0, 0);
        }
        inf->attack_anim_frame_cnt = IntSize(inf->attack_anim_frames);

        VecSetAtGrow(g_VFX_info, inf->ID, inf);
    }

    ResArchiveFile f;
    f.Open("graphics\\units\\humans\\human.pal", BinaryFile::kRead);
    f.Read(g_human_pals_data, 16 * 4 * 256);
    f.Close();

    for (int i = 0; i < 16; i++) {
        CGamePalette* pal = new CGamePalette();

        pal->SetPalette(g_human_pals_data[i], 16, 2, 1);
        g_Human_palettes.push_back(pal);

        for (int j = 0; j < 8; j++) {
            g_colors_human_pals[i][j * 2] = pal->GetPalette(15 - j)[164];
            g_colors_human_pals[i][j * 2 + 1] = pal->GetPalette(15 - j)[164];
        }

        if (i == 15) {
            pal = new CGamePalette();
            pal->SetPalette(g_human_pals_data[0], 16, 5, 0);
            g_Human_palettes.push_back(pal);
        }
    }
}

// 41b8d0 (client: 41d158)
void VisPlayingArea::UpdateAmbientSounds() {
    MainWindow* mwnd = GetMainWindow();

    bool local_d8;
    if (this->view_x == this->ambient_view_x && view_y == this->ambient_view_y) {
        local_d8 = false;
    } else {
        local_d8 = true;
    }

    bool local_10 = GetTicksMs() > this->ambient_sound_deadline;
    if (local_d8 || local_10) {
        if (local_d8) {
            this->ambient_view_x = this->view_x;
            this->ambient_view_y = view_y;
        }

        SfxSample* smpl_50 = g_SfxArray[sfx_id::water_loop];
        SfxSample* smpl_90 = g_SfxArray[sfx_id::fire_loop];
        SoundChannel* channel_50 = smpl_50->FindPlayingChannel();
        SoundChannel* channel_90 = smpl_90->FindPlayingChannel();

        int32_t vol_50 = -10000;
        int32_t vol_90 = -10000;
        int32_t pan_50 = 0;
        int32_t pan_90 = 0;
        int32_t local_28 = 0;
        int32_t local_2c = 0;

        int32_t minX = this->view_x - this->view_tiles_x;
        if (minX < 8) {
            minX = 8;
        }
        
        int32_t maxX = this->view_x + this->view_tiles_x * 2;
        if (maxX > this->map_width - 8) {
            maxX = this->map_width - 8;
        }
        
        int32_t minY = view_y - this->view_tiles_y;
        if (minY < 8) {
            minY = 8;
        }
        
        int32_t maxY = view_y + this->view_tiles_y * 2;
        if (maxY > this->map_height - 8) {
            maxY = this->map_height - 8;
        }
        
        uint16_t* landscape = this->scenario->GetLandscape();
        uint8_t* local_78 = this->scenario->GetObjectMap();
        int32_t count_50 = 0;
        int32_t count_90 = 0;
        int32_t local_34 = 0;
        int32_t local_58 = 0;
        int32_t local_44 = 0;
        int32_t centerX = this->view_x + (this->view_tiles_x / 2);
        int32_t centerY = view_y + (this->view_tiles_y / 2);

        for (int32_t yy = minY; yy <= maxY; yy++) {
            int32_t land_idx = minX + yy * this->map_width;
            int32_t dy = yy - centerY;

            for (int32_t xx = minX; xx <= maxX; xx++) {
                int32_t dx = xx - centerX;

                uint16_t tmp = LandscapeTile(landscape[land_idx]).terrain_group;
                if (tmp > 7 && tmp < 12) {
                    int32_t scale = (dx * 2000) / this->view_tiles_x;
                    if (scale < -2000) {
                        scale = -2000;
                    }
                    
                    if (scale > 2000) {
                        scale = 2000;
                    }
                
                    int32_t dist = static_cast<int32_t>(sqrt(static_cast<double>(dx * dx + dy * dy)));
                    int32_t vol = static_cast<int32_t>(10000.0 - (exp(static_cast<double>(dist / 8)) - 1.0) * 100.0);
                    if (vol < 0) {
                        vol = 0;
                    }
                    
                    if (vol_50 < vol - 10000) {
                        vol_50 = vol - 10000;
                    }
                    
                    pan_50 += (scale * vol) / 10000;
                    count_50++;
                }

                uint32_t local_88;
                if (MapLookup(this->terrain_light_override_cells, PosYX(xx, yy).val, local_88) != 0 && (local_88 & 8) != 0) {
                    int32_t scale = (dx * 2000) / this->view_tiles_x;
                    if (scale < -2000) {
                        scale = -2000;
                    }
                    
                    if (scale > 2000) {
                        scale = 2000;
                    }

                    int32_t dist = static_cast<int32_t>(sqrt(static_cast<double>(dx * dx + dy * dy)));
                    int32_t vol = static_cast<int32_t>(10000.0 - (exp(static_cast<double>(dist / 8)) - 1.0) * 100.0);

                    if (vol < 0) {
                        vol = 0;
                    }

                    if (vol_90 < vol - 10000) {
                        vol_90 = vol - 10000;
                    }
                    
                    pan_90 += (scale * vol) / 10000;
                    count_90++;
                }

                if (local_10 && local_78[land_idx] != 0) {
                    uint8_t objid = local_78[land_idx] - 1;
                    if (objid < IntSize(g_GfxObjects) && g_GfxObjects[objid] != nullptr) {
                        GfxObject* gobj = g_GfxObjects[objid];

                        if (gobj->dead_object < 0) {
                            if (gobj->fire_object == -2) {
                                local_44++;

                                int32_t scale = (dx * 2000) / this->view_tiles_x;
                                if (scale < -2000) {
                                    scale = -2000;
                                }
                                if (scale > 2000) {
                                    scale = 2000;
                                }

                                int32_t dist = static_cast<int32_t>(sqrt(static_cast<double>(dx * dx + dy * dy)));
                                int32_t vol = static_cast<int32_t>(10000.0 - (exp(static_cast<double>(dist / 8)) - 1.0) * 100.0);
                                if (vol < 0) {
                                    vol = 0;
                                }

                                local_28 += (scale * vol) / 10000;
                            }
                        } else {
                            if (gobj->phases < 2) {
                                local_58++;
                            } else {
                                local_34++;
                            }

                            int32_t scale = (dx * 2000) / this->view_tiles_x;
                            if (scale < -2000) {
                                scale = -2000;
                            }
                            if (scale > 2000) {
                                scale = 2000;
                            }

                            int32_t dist = static_cast<int32_t>(sqrt(static_cast<double>(dx * dx + dy * dy)));
                            int32_t vol = static_cast<int32_t>(10000.0 - (exp(static_cast<double>(dist / 8)) - 1.0) * 100.0);
                            if (vol < 0) {
                                vol = 0;
                            }

                            local_28 += (scale * vol) / 10000;
                        }
                    }
                }
                land_idx++;
            }
        }
        if (count_50 != 0) {
            pan_50 /= count_50;
        }

        if (count_90 != 0) {
            pan_90 /= count_90;
        }

        if (!channel_50) {
            if (count_50) {
                smpl_50->Play(vol_50 + g_SoundSettings.sfx_pos, pan_50, 1, 220, 0);
            }
        } else if (count_50 == 0) {
            channel_50->Stop();
        } else {
            channel_50->SetVolume(vol_50 + g_SoundSettings.sfx_pos);
            channel_50->SetPan(pan_50);
        }

        if (!channel_90) {
            if (count_90) {
                smpl_90->Play(vol_90 + g_SoundSettings.sfx_pos, pan_90, 1, 0xdc, 0);
            }
        } else if (count_90 == 0) {
            channel_90->Stop();
        } else {
            channel_90->SetVolume(vol_90 + g_SoundSettings.sfx_pos);
            channel_90->SetPan(pan_90);
        }

        if (local_34 + local_58 + local_44 != 0) {
            local_28 /= local_34 + local_58 + local_44;
            int32_t iVar4 = Random0N(local_34 + local_58 + local_44 - 1);
            
            int32_t base_idx = sfx_id::ambient_prop_base;

            if (local_34 <= iVar4) {
                base_idx += 20;
            }
            
            if (local_34 + local_58 <= iVar4) {
                base_idx += 20;
            }
            

            int32_t tmp = (((mwnd->serverLoopCounter / 16) + 360) / 60) % 24;
            if (tmp < 4 || tmp > 19) {
                base_idx += 10;
            }

            SfxSample* smpl = nullptr;
            while(!smpl) {
                smpl = g_SfxArray[base_idx + Random0N(10)];
            }

            smpl->Play(g_SoundSettings.sfx_pos, local_28, 0, 220);
            this->ambient_sound_deadline = GetTicksMs() + 5000 + rand() / 7;
        }
    }
}

// 4065d3 (client: 406658)
void VisPlayingArea::MakeHeightCells() {
    int8_t* hmap = this->scenario->GetMapHeights();
    const bool has_border = this->IsMapEdgeEnabled();
    int32_t min_mx = has_border ? 8 : 0;
    int32_t min_my = has_border ? 8 : 0;
    int32_t max_mx = has_border ? (this->map_width - 8) : (this->map_width - 1);
    int32_t max_my = has_border ? (this->map_height - 8) : (this->map_height - 1);
    for (int32_t y = -3; y <= this->view_tiles_y + 7; y++) {
        int32_t my = (std::max)(min_my, (std::min)(y + this->view_y, max_my));
        for (int32_t x = -3; x <= this->view_tiles_x + 3; x++) {
            int32_t mx = (std::max)(min_mx, (std::min)(x + this->view_x, max_mx));
            this->tile_corner_y[x + 3 + (y + 3) * (this->view_tiles_x + 7)] = y * 32 - hmap[mx + my * this->map_width];
        }
    }

    for (int32_t y = -3; y < this->view_tiles_y + 7; y++) {
        for (int32_t x = -3; x < this->view_tiles_x + 3; x++) {
            const int32_t idx = x + 3 + (y + 3) * (this->view_tiles_x + 7);
            const int32_t out_idx = x + 3 + (y + 3) * (this->view_tiles_x + 6);
            if (this->tile_corner_y[idx] < this->tile_corner_y[idx + 1]) {
                this->tile_top_y[out_idx] = this->tile_corner_y[idx];
            } else {
                this->tile_top_y[out_idx] = this->tile_corner_y[idx + 1];
            }
            
            if (this->tile_corner_y[idx + this->view_tiles_x + 8] < this->tile_corner_y[idx + this->view_tiles_x + 7]) {
                this->tile_bottom_y[out_idx] = this->tile_corner_y[idx + this->view_tiles_x + 7];
            } else {
                this->tile_bottom_y[out_idx] = this->tile_corner_y[idx + this->view_tiles_x + 8];
            }
        }
    }

    int32_t min_mx2 = has_border ? 8 : 0;
    int32_t min_my2 = has_border ? 8 : 0;
    int32_t max_mx2 = has_border ? (this->map_width - 9) : (std::max)(0, this->map_width - 2);
    int32_t max_my2 = has_border ? (this->map_height - 9) : (std::max)(0, this->map_height - 2);
    for (int32_t y = -3; y < this->view_tiles_y + 9; y++) {
        int32_t my = (std::max)(min_my2, (std::min)(y - 1 + this->view_y, max_my2));
        for (int32_t x = -3; x < this->view_tiles_x + 5; x++) {
            int32_t mx = (std::max)(min_mx2, (std::min)(x - 1 + this->view_x, max_mx2));
            int32_t idx = mx + my * this->map_width;
            this->height_cells[x + 3 + (y + 3) * (this->view_tiles_x + 8)] = (hmap[idx] + hmap[idx + 1] + hmap[idx + this->map_width] + hmap[idx + 1 + this->map_width]) / 4;
        }
    }
}

// 406340 (client: 4063c5)
void VisPlayingArea::ApplyDynamicLight(int32_t tx, int32_t ty, int32_t radius, int32_t brightness) {
    if (g_Animation == 0) {
        Rect local_2c((tx - this->view_x - 1 - radius) * 32, 
                       (ty - this->view_y - 1 - radius) * 32,
                       (tx - this->view_x + 2 + radius) * 32, 
                       (ty - this->view_y + 2 + radius) * 32);
        this->dirty_rect.UnionRect(this->dirty_rect, local_2c);
    }

    if (g_Lightning != 0) {
        int32_t mdist = radius * (radius + 1);

        if (radius == 0) {
            mdist = 1;
        }
        
        int32_t maxX = this->view_tiles_x + 4;
        int32_t out_w = this->view_tiles_x + 7;
        int32_t maxY = this->view_tiles_y + 8;
        int32_t dx = tx - this->view_x;
        int32_t dy = ty - this->view_y;

        for (int32_t y = 0; y <= radius; y++) {
            for (int32_t x = 0; x <= radius; x++) {
                if (g_DistTable[y + 20][x + 20] < mdist) {
                    int32_t out_x = dx + 4 + y;
                    int32_t out_y = dy + 4 + x;
                    int32_t out_x2 = (dx - y) + 3;
                    int32_t out_y2 = (dy - x) + 3;

                    if (out_x > 2 && out_x <= maxX) {
                        if (out_y > 2 && out_y <= maxY) {
                            this->corner_light[out_x + out_y * out_w] = brightness;
                            this->lightning_active++;
                        }
                        if (out_y2 > 2 && out_y2 <= maxY) {
                            this->corner_light[out_x + out_y2 * out_w] = brightness;
                            this->lightning_active++;
                        }
                    }
                    if (out_x2 > 2 && out_x2 <= maxX) {
                        if (out_y > 2 && out_y <= maxY) {
                            this->corner_light[out_x2 + out_y * out_w] = brightness;
                            this->lightning_active++;
                        }
                        if (out_y2 > 2 && out_y2 <= maxY) {
                            this->corner_light[out_x2 + out_y2 * out_w] = brightness;
                            this->lightning_active++;
                        }
                    }
                }
            }
        }
    }
}

// 41a001 (client: 41b7a0)
void VisPlayingArea::SendGroupSelfCast(int32_t idx) {
    MainWindow* wnd = GetMainWindow();
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    if (wnd->vis_spellbook->IsSpellAvailable(idx - 1) != 0 && wnd->vis_spellbook->spell == -1) {
        auto it = this->objects.begin();
        while (it != this->objects.end()) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
            if (obj->IsSelected() && (obj->availableSpellMask & (1 << (idx - 1))) != 0) {
                pkt->from_player_id = this->my_main_unit->index;
                pkt->to_player_id = 0;
                pkt->id = GROUP_CAST_UNIT;
                pkt->slot = idx;
                pkt->count = 0;
                pkt->AppendWord(obj->unit_id);
                pkt->param = obj->unit_id;
                g_Director->net_local.QueuePacketSend(pkt);
            }
        }
    }
    if (wnd->vis_spellbook->IsSpellEffectActive(idx - 1) != 0) {
        auto it = this->objects.begin();
        while (it != this->objects.end()) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
            if (!obj->IsSelected() || (obj->activeSpellEffectMask & (1 << (idx - 1))) == 0) {
                continue;
            }
            pkt->from_player_id = this->my_main_unit->index;
            pkt->to_player_id = 0;
            pkt->count = 0;
            pkt->AppendWord(obj->unit_id);
            pkt->param = obj->unit_id;
            uint16_t slot = 0xFFFF;
            if (wnd->vis_spellbook->spell >= 0) {
                slot = wnd->vis_spellbook->spell;
            } else {
                for (int32_t i = 0; i < IntSize(obj->tokenEntries); i++) {
                    TokenEntry* entry = obj->tokenEntries[i];
                    if (entry != nullptr && (entry->flg & 0x10) != 0 && entry->GetCastSpellId() == BOOK_POS_TO_SPELL_ID[idx]) {
                        slot = i;
                        break;
                    }
                }
            }
            pkt->slot = slot;
            pkt->slot_high = slot >> 8;
            if (slot == 0xFFFF || slot >= IntSize(obj->tokenEntries)) {
                continue;
            }
            pkt->id = SCROLL_CAST_UNIT;
            g_Director->net_local.QueuePacketSend(pkt);
            TokenEntry* entry = obj->tokenEntries[slot];
            if (entry != nullptr) {
                if (entry->count == 1) {
                    VecRemoveAt(obj->tokenEntries, slot);
                    delete entry;
                } else {
                    entry->count--;
                }
            }
            wnd->vis_spellbook->spell = -1;
            wnd->vis_spellbook->selected = -1;
        }
    }
    this->UpdateSelectionState();
}

// 41ae1c (client: 41c6a8)
void VisPlayingArea::LeaveInn(int32_t serv_id) {
    MainWindow* wnd = GetMainWindow();
    if (wnd->sessionMode == SESSION_LOCAL_BATTLE) {
        std::vector<uint16_t> ids;
        for (auto it = this->objects.begin(); it != this->objects.end(); ) {
            uint16_t key;
            CGameObject* obj;
            auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
            if (dynamic_cast<const CUnit*>(obj) == nullptr || (((CUnit*)obj)->unitFlags & UNIT_FLAG_PLAYER_CLASS) != 0) {
                continue;
            }
            ids.push_back(key);
        }
        bool removed_any = !ids.empty();
        while (!ids.empty()) {
            CGameObject* obj = nullptr;
            MapLookup(this->objects, ids[0], obj);
            this->objects.erase(ids[0]);
            if (obj != nullptr) {
                TakeDamage::RemoveDamagesFor(&this->damage_labels, (CUnit*)obj);
                if (this->hovered_unit == (CUnit*)obj) {
                    this->hovered_unit = nullptr;
                    this->hovered_unit_id = 0;
                }
                if (this->primary_selected_object == obj) {
                    this->primary_selected_object = nullptr;
                }
                delete obj;
            }
            VecRemoveAt(ids, 0);
        }
        if (removed_any) {
            this->UpdateSelectionState();
        }
    } else {
        Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
        pkt->from_player_id = this->my_main_unit->index;
        pkt->to_player_id = 0;
        pkt->id = EXIT_INN;
        pkt->param1 = this->GetMyUnit()->unit_id;
        pkt->param2 = serv_id;
        g_Director->net_local.QueuePacketSend(pkt);
    }
}

// 41ace2 (client: 41c56e)
void VisPlayingArea::SendAutoSpellSelect(int32_t spell_id) {
    Packet2Dwords* pkt = &g_Director->packets.packet_2dwords;
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->IsSelected() && (obj->spells & (1 << spell_id)) != 0) {
            pkt->id = SET_PARAMETER;
            pkt->from_player_id = this->my_main_unit->index;
            pkt->to_player_id = 0;
            pkt->param1 = set_param_op::active_spell;
            pkt->param2 = key | (spell_id << 16);
            g_Director->net_local.QueuePacketSend(pkt);
            obj->active_spell = spell_id;
        }
    }
}

// 41e2af (client: 41fb31)
int32_t VisPlayingArea::FindUnitByQuestFlag(int32_t id, CUnit** out) {
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (dynamic_cast<const CUnit*>(obj) == nullptr) {
            continue;
        }
        *out = (CUnit*)obj;
        if ((*out)->questFlags == id) {
            return 1;
        }
    }
    return 0;
}

// 40c0a8 (client: 40c12f)
uint32_t VisPlayingArea::FindObjectAtTile(int32_t x, int32_t y) {
    for (auto it = this->objects.begin(); it != this->objects.end(); ) {
        uint16_t key;
        CGameObject* obj;
        auto _cur_it = it++; key = _cur_it->first; obj = _cur_it->second;
        if (obj->bIsBlocked != 0 || obj->tileX != x || obj->tileY != y) {
            continue;
        }
        return key;
    }
    return 0;
}

// 41cda3 (client: 41e627)
void VisPlayingArea::SendMapAnnouncement(const char* mapname) {
    PacketJoin* pkt = &g_Director->packets.packet_join;
    pkt->id = ANNOUNCEMENT;
    if (this->my_main_unit != nullptr) {
        pkt->from_player_id = this->my_main_unit->index;
    }
    pkt->to_player_id = 0;
    strcpy(pkt->name, mapname);
    g_Director->net_main.QueuePacketSend(pkt);
    g_Director->net_main.SendAllData();
}

// 41a942 (client: 41c1ce)
void VisPlayingArea::SendShopBuy() {
    PacketWord* pkt = &g_Director->packets.packet_word;
    pkt->id = SHOP_BUY;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->value = this->primary_selected_object->unit_id;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41dfa6 (client: 41f828)
CUnit* VisPlayingArea::FindOrCreateUnitByServerId(int32_t serv_id) {
    CUnit* unit = this->FindUnitByServerId(serv_id);
    if (unit != nullptr) {
        return unit;
    }

    // In co-op campaign, player heroes replace the single-player hero slots (21 = main hero,
    // 22 = Igles / player 2, 23 = Dina / player 3), so resolve missing hero IDs to live player heroes.
    if (serv_id >= 21 && serv_id <= 23 && ActiveCampaign().client_synced) {
        uint16_t main_pid = ActiveCampaign().client_main_player_id;
        CUnit* main_hero = nullptr;
        std::vector<CUnit*> other_heroes;
        for (auto it = this->objects.begin(); it != this->objects.end(); ++it) {
            CUnit* cand = dynamic_cast<CUnit*>(it->second);
            if (cand == nullptr || (cand->unitFlags & UNIT_FLAG_PLAYER_CLASS) == 0 || cand->map_player == nullptr) {
                continue;
            }
            if (main_pid != 0 && cand->map_player->index == main_pid) {
                main_hero = cand;
            } else {
                other_heroes.push_back(cand);
            }
        }
        std::sort(other_heroes.begin(), other_heroes.end(), [](const CUnit* a, const CUnit* b) {
            return a->map_player->index < b->map_player->index;
        });
        if (main_hero == nullptr) {
            main_hero = this->my_unit;
        }
        if (serv_id == 21) {
            return main_hero;
        }
        size_t slot_idx = static_cast<size_t>(serv_id - 22);
        if (slot_idx < other_heroes.size()) {
            return other_heroes[slot_idx];
        }
        return main_hero;
    }

    // Remote tavern/town visitor portrait stubs use serv_id in [0x51..0x64] -> fmage\1..20.256.
    // Returning nullptr for out-of-range IDs (e.g. fogged/dead map NPCs) lets BuildUnitPortrait
    // show an empty frame instead of crashing on a bogus graphics\equipment\fmage\<face>.256 path.
    if (serv_id >= 0x51 && serv_id <= 0x64) {
        return this->CreateRemoteHeroStub(serv_id);
    }
    return nullptr;
}

// 41a9f6 (client: 41c282)
void VisPlayingArea::SendShopTakeBack() {
    PacketWord* pkt = &g_Director->packets.packet_word;
    pkt->id = SHOP_TAKE_BACK;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->value = this->primary_selected_object->unit_id;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41a99c (client: 41c228)
void VisPlayingArea::SendShopSell() {
    PacketWord* pkt = &g_Director->packets.packet_word;
    pkt->id = SHOP_SELL;
    pkt->from_player_id = this->my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->value = this->primary_selected_object->unit_id;
    g_Director->net_local.QueuePacketSend(pkt);
}

// 41de80 (client: 41f702)
CUnit* VisPlayingArea::CreateRemoteHeroStub(int32_t serv_id) {
    CUnit* unit = new CUnit();
    unit->unitFlags = UNIT_FLAG_REMOTE_HERO | UNIT_FLAG_CREATURE | UNIT_FLAG_FEMALE | UNIT_FLAG_MAGE;
    unit->typeId = 1;
    unit->face = serv_id - 0x50;
    unit->serverId = (uint16_t)serv_id;
    return unit;
}

// server: none (client: 41be0f)
void VisPlayingArea::SendGroupStopAfk() {
    PacketGroupOrder* pkt = &g_Director->packets.packet_group_order;
    pkt->id = GROUP_STOP_AFK;
    pkt->from_player_id = my_main_unit->index;
    pkt->to_player_id = 0;
    pkt->count = 0;
    pkt->AppendWord(my_unit->unit_id);
    g_Director->net_local.QueuePacketSend(pkt);
}
