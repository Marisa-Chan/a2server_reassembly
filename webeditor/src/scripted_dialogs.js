// Dialog sessions as script lines, for the tests and the page replay: what a handler's
// DoModal finds in dialogHost when nobody is at a desk. The lines are those of the `dialog`
// verb proposed for the oracle (ORACLE_SPEC.md), so a script written for these runs there
// the day the verb lands:
//
//   dialog <tag> <action> [words...]     one user action on the next dialog the handlers
//                                        open, by its tag (the dialog's class in words)
//   dialog <tag> ok | cancel              ends the session: the OK button, or Cancel
//
// The sessions are taken in the order the dialogs open. A dialog with no session queued
// answers Cancel; one whose session has another tag answers Cancel and is reported.
import { DIALOG_ACTIONS } from './controls.js';

const TAGS = ['sackprops', 'selectmagic', 'tileeffect', 'structeffect', 'uniteffect', 'grouprepop', 'music',
    'locate', 'players', 'diplomacy', 'mapinfo', 'mapprops', 'light', 'newmap', 'triggers', 'checkmanager',
    'instancemanager', 'shopsettings', 'shopmaterials', 'tavernquests', 'pointerinfo'];

export class ScriptedDialogs {
    constructor() {
        this.sessions = [];
        // The sessions still taking lines, the one opened last on top: a dialog another one
        // opens in the middle of its session (Select Magic from the Items Manager) is a
        // session of its own, queued behind the one that opens it.
        this.stack = [];
        this.problems = [];
        this.opened = [];
        // The message boxes the dialogs showed ([tag, text], in their order): the page brings
        // them up as the editor's AfxMessageBox does.
        this.messages = [];
        // The last dialog of each tag, as its session left it.
        this.models = new Map();
        // The session an ok or a cancel ended, if the next line goes on with the same dialog.
        this.ended = null;
    }

    // The lines of one or more sessions, in order. An ok or a cancel ends its session, unless the
    // next line is the same dialog's again: an ok the dialog refused (MFC's message) left it open.
    queue(...lines) {
        for (const line of lines) {
            const words = line.trim().split(/\s+/);
            if (words[0] !== 'dialog') {
                throw new RangeError('not a dialog line: ' + line);
            }
            const tag = words[1];
            const action = words[2];
            if (!TAGS.includes(tag)) {
                throw new RangeError('unknown dialog ' + tag);
            }
            if (!DIALOG_ACTIONS.includes(action)) {
                throw new RangeError('unknown dialog action ' + action);
            }
            let session = this.stack[this.stack.length - 1];
            // Only a session still waiting is gone on with: one a dialog has played is gone,
            // and the lines are a new session's.
            if (session !== undefined && !this.sessions.includes(session)) {
                this.stack.pop();
                session = undefined;
            }
            if (session === undefined || session.tag !== tag) {
                if (this.ended !== null && this.ended.tag === tag && this.sessions.includes(this.ended)) {
                    session = this.ended;
                    this.stack.push(session);
                } else {
                    session = { tag, actions: [] };
                    this.sessions.push(session);
                    this.stack.push(session);
                }
            }
            session.actions.push(words.slice(2));
            this.ended = null;
            if (action === 'ok' || action === 'cancel') {
                this.stack.pop();
                this.ended = session;
            }
        }
    }

    get pendingCount() {
        return this.sessions.length;
    }

    // dialogHost.open
    async open(tag, dialog) {
        this.opened.push(tag);
        this.models.set(tag, dialog);
        const session = this.sessions.shift();
        if (session === undefined) {
            return false;
        }
        if (session.tag !== tag) {
            this.problems.push('the next dialog was ' + tag + ', the script had ' + session.tag);
            return false;
        }
        for (const [action, ...args] of session.actions) {
            const result = await dialog.perform(action, args);
            for (const text of dialog.messages.splice(0)) {
                this.messages.push([tag, text]);
            }
            if (result.closed) {
                return result.accepted;
            }
        }
        for (const text of dialog.messages.splice(0)) {
            this.messages.push([tag, text]);
        }
        // The script ran out with the dialog still open: it is left with Cancel.
        return false;
    }
}
