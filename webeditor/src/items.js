// The items the Items Manager offers: LoadItemNames (editor_assets.cpp, editor: 40e880),
// FormatEditorItemName (editor_assets.cpp) and the tree of CSackPropsDlg::OnInitDialog
// (editor_dialogs_items.cpp, editor: 413090). No DOM.
import { g } from './globals.js';
import { TreeView } from './controls.js';

const RARITIES = ['Very Rare', 'Rare', 'Uncommon', 'Common', 'Elven', 'Good', 'Bad'];

// g_ItemNameMap (the server's names, itemserv.txt) and g_ItemDisplayNameMap (the in-game
// names, itemname.txt): id to text. Built once from data/assets.json, whose item_names rows
// the oracle's asset-dump wrote in id order.
let nameMaps = null;

function itemNames() {
    if (nameMaps === null) {
        const server = new Map();
        const display = new Map();
        for (const [id, serverName, displayName] of g.assets.item_names) {
            server.set(id, serverName);
            if (displayName !== null && displayName !== undefined) {
                display.set(id, displayName);
            }
        }
        nameMaps = { server, display };
    }
    return nameMaps;
}

// CString::Find with a start: the first place of the part at or after start, -1 when there
// is none (also when start is past the text).
function findText(text, part, start = 0) {
    if (start < 0 || start > text.length) {
        return -1;
    }
    return text.indexOf(part, start);
}

// FormatEditorItemName (editor_assets.cpp): the in-game name, with the rarity put back where
// the in-game names of several items are the same.
export function formatEditorItemName(itemId) {
    const { server, display } = itemNames();
    const serverName = server.get(itemId);
    if (serverName === undefined || serverName === null) {
        return '';
    }
    const gameName = display.get(itemId);
    if (gameName === undefined || gameName === null) {
        return serverName;
    }
    if (gameName === '' || gameName === serverName) {
        return serverName;
    }

    let rarity = null;
    let rest = serverName;
    for (const candidate of RARITIES) {
        if (serverName.startsWith(candidate) && serverName[candidate.length] === ' ') {
            rarity = candidate;
            rest = serverName.slice(candidate.length + 1);
            break;
        }
    }

    // Standard items whose in-game name only drops the rarity prefix keep it.
    if (gameName === rest) {
        return serverName;
    }

    let dupCount = 0;
    for (const name of display.values()) {
        if (name === gameName) {
            dupCount++;
            if (dupCount > 1) {
                break;
            }
        }
    }
    if (dupCount > 1) {
        if (rarity !== null) {
            return rarity + ' ' + gameName;
        }
        return gameName + ' (' + serverName + ')';
    }
    return gameName;
}

// The categories and materials of the tree, in the order the dialog plants them.
export const ITEM_CATEGORIES = ['Very Rare', 'Rare', 'Uncommon', 'Common', 'Elven', 'Scroll', 'Potion', 'Book',
    'Quest', 'Good', 'Bad', 'None'];
export const ITEM_MATERIALS = ['Iron', 'Bronze', 'Steel', 'Silver', 'Gold', 'Mithrill', 'Adamantium', 'Meteoric',
    'Crystal', 'Magic Wood', 'Wood', 'Hard Leather', 'Dragon Leather', 'Leather', 'None'];

// The tree of CSackPropsDlg::OnInitDialog: every category above its fifteen materials, every
// item under the first category its server name mentions and behind that the first material it
// mentions there, under the category alone when no material follows, and under "None" when no
// category matches; then the branches nothing came under are cut. The items go in by id.
export function buildItemTree() {
    const tree = new TreeView();
    const categoryNodes = ITEM_CATEGORIES.map((category) => tree.insertItem(category, null));
    const materialNodes = ITEM_CATEGORIES.map((category, c) =>
        ITEM_MATERIALS.map((material) => tree.insertItem(material, categoryNodes[c])));

    const { server } = itemNames();
    const ids = [...server.keys()].sort((a, b) => a - b);
    for (const itemId of ids) {
        const name = server.get(itemId);
        const displayName = formatEditorItemName(itemId);
        let inserted = null;
        let notPlaced = true;
        for (let c = 0; c < ITEM_CATEGORIES.length && notPlaced; c++) {
            const pos = findText(name, ITEM_CATEGORIES[c]);
            if (pos !== -1) {
                for (let m = 0; m < ITEM_MATERIALS.length && notPlaced; m++) {
                    if (findText(name, ITEM_MATERIALS[m], pos + ITEM_CATEGORIES[c].length) !== -1) {
                        inserted = tree.insertItem(displayName, materialNodes[c][m]);
                        notPlaced = false;
                    }
                }
                if (notPlaced) {
                    inserted = tree.insertItem(displayName, categoryNodes[c]);
                    notPlaced = false;
                }
            }
        }
        if (notPlaced) {
            for (let m = 0; m < ITEM_MATERIALS.length && notPlaced; m++) {
                if (findText(name, ITEM_MATERIALS[m]) !== -1) {
                    inserted = tree.insertItem(displayName, materialNodes[11][m]);
                    notPlaced = false;
                }
            }
            if (notPlaced) {
                inserted = tree.insertItem(displayName, categoryNodes[11]);
            }
        }
        tree.setItemData(inserted, itemId);
    }

    for (let c = 0; c < ITEM_CATEGORIES.length; c++) {
        for (let m = 0; m < ITEM_MATERIALS.length; m++) {
            if (!tree.itemHasChildren(materialNodes[c][m])) {
                tree.deleteItem(materialNodes[c][m]);
            }
        }
        if (!tree.itemHasChildren(categoryNodes[c])) {
            tree.deleteItem(categoryNodes[c]);
        }
    }
    return tree;
}

// The items the server names know, by id, in id order: what an item list is filled from.
export function itemServerName(itemId) {
    return itemNames().server.get(itemId);
}
