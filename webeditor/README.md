# A2 Web Map Editor

A browser-based map editor for **Allods 2** (`.alm` maps). Open, inspect, create, edit, and export maps directly in your web browser—complete with terrain sculpting, objects, structures, bridges, units, items, music regions, lighting, players, diplomacy, and full trigger/trap scripting.

## Getting Started

### 1. Generate Game Data

The repository contains only the editor source code and does not ship game assets. Generate the required `data/` files from the repository root:

```sh
python -I tool/webeditor_build_assets.py          # assets.json, terrain.bin, terrain.pal, slope.bin, graphics/
python -I tool/webeditor_gen_tile_tables.py       # src/tile_tables.js
python -I tool/webeditor_build_editor_assets.py   # data/editor/
```

This populates `webeditor/data/` alongside `index.html`:

```
webeditor/
├── index.html
├── style.css
├── src/
└── data/
    ├── assets.json
    ├── terrain.bin
    ├── terrain.pal
    ├── slope.bin
    ├── editor/
    └── graphics/
```

### 2. Serve Over HTTP

Because the editor loads data files via `fetch`, open it through a local static HTTP server rather than `file://`:

```sh
python -m http.server 8000 --bind 127.0.0.1 --directory webeditor
```

Then open [http://127.0.0.1:8000/](http://127.0.0.1:8000/) in your browser.

---

## Opening, Creating, and Exporting Maps

- **Open a map**: Click **Open…** (`Ctrl+O`) or drag and drop an `.alm` file directly onto the map view.
- **Create a new map**: Click **New** (`Alt+N`) and choose the map size (`32`, `64`, `128`, `192`, or `240`), default terrain, default altitude (`0`–`126`), and optional tile/altitude randomization.
- **Export `.alm`** (`Ctrl+S`): Downloads the complete map using the filename shown in the toolbar.
- **Export terrain only**: Downloads a terrain-only `.alm` file (equivalent to *Save Ripped map*).
- **Unsaved changes**: Modified maps are marked with `*`. The editor prompts you before discarding unsaved edits when opening or creating another map.
- **Custom/missing sprites**: If a map references custom unit sprites or burning objects whose sprite sheets are not present in `data/`, the terrain is still shown along with a status message explaining what could not be drawn.

---

## Navigation and View Controls

- **Pan / Scroll**:
  - Mouse wheel (vertical) and `Shift + Wheel` (horizontal)
  - Drag with the middle mouse button
  - Arrow keys, `Home` / `End` (page toward top-left / bottom-right)
  - Canvas scrollbars
  - Click or drag on the **Minimap**
- **Zoom**:
  - Use the **Zoom** slider or number input in the second toolbar (`0.5×` to `4×` in `0.25×` steps; `1×` is native size; **Reset** returns to `1×`).
  - Hold `Ctrl` and scroll the mouse wheel (or pinch on a trackpad) over the map to zoom centered on the cursor.
  - Your zoom level is saved in the browser.
- **Minimap**: Always pinned at the top of the side panel. Use its `½×`, `1×`, `2×`, and `4×` buttons to resize it.
- **Side Panel**: Toggle visibility with **Panel** (`Ctrl+Shift+M`). Click any card's title (or triangle) to collapse or expand it; collapsed states are remembered by the browser.

---

## Terrain Editing

Select tools from the second toolbar or with keyboard shortcuts:

- **Draw Terrain (`Space`)**:
  - Pick a terrain brush from the tile bar (`Shift+1`…`Shift+9`, `Shift+0`).
  - **Left-click / drag**: Paint and autotile terrain.
  - **Right-click**: Flip the tile's orientation/variant.
  - **`Shift` + left-click**: Inspect the tile's internal values.
- **Flip Tile (`Shift+R`)**: Flip a tile's variant/orientation.
- **Altitude (`Shift+A`)**:
  - **Left-drag up / down**: Raise or lower terrain.
  - **Left-drag sideways**: Adjust the brush width.
  - **Right-click and drag**: Copy the starting tile's altitude onto other tiles.
- **Roads / Special Tiles (`Shift+T`)**: Paint roads and special tiles.
- **Objects (`Shift+O`)**:
  - Pick an object from the **Objects** card in the side panel (includes a live preview and search filter).
  - **Left-click**: Place the selected object.
  - **`Shift` + left-click**: Erase an object.
  - **Right-click**: Pick the object under the cursor.
- **Entire Map Commands** (in the **Settings** card):
  - **Up 10** (`PageUp`) / **Down 10** (`PageDown`): Raise or lower every tile's altitude by 10.
  - **Randomize tiles** / **Randomize altitudes**: Randomize tiles or heights across the whole map.

---

## Entities and Map Objects

Each entity tool displays its configuration card in the side panel (item/template list, player, hit points, and preview):

- **Structures (`Shift+S`)**:
  - **Left-click**: Place the selected structure (or replace an existing one).
  - **Left-drag**: Move an existing structure.
  - **`Shift` + left-click**: Remove a structure.
  - **Right-click**: Copy the structure under the cursor into the panel as the current template.
  - **Special…**: Configure default settings for the selected structure type before placing—**Shop Setup** (shelves, shapes, and materials for multiplayer shops), **Tavern Quests** (for inns), or **Pointer info** (for usable altars/pointers). Right-clicking an already-placed special structure loads its settings back as the defaults.
- **Bridges (`Shift+B`)**:
  - **Left-click and drag**: Place a new bridge and drag to size it.
  - **`Shift` + left-click**: Remove a bridge.
- **Units (`Shift+U`)**:
  - Choose between **Human** and **Monster**, configure player, hit points, **Group** (including **Repop** settings), and the four logic flags.
  - **Left-click**: Place or replace a unit. **Left-drag**: Move it. **`Shift` + left-click**: Remove it. **Right-click**: Copy the unit under the cursor as the template.
- **Items & Backpacks (`Shift+I`)**:
  - **Left-click on an empty tile**: Place a backpack and open the **Items Manager**.
  - **Left-click on an existing backpack**: Edit its contents.
  - **Right-click on a unit**: Add or edit that unit's sack.
  - **`Shift` + left-click**: Remove a backpack.
  - Inside the **Items Manager**: double-click in the item tree to add an item, double-click in the sack list to remove one, configure **Wielded** items, set **Money**, and assign enchantments via **Select Magic**.
- **Music Regions (`Shift+M`)**:
  - **Left-click**: Place or edit a music region (up to four melodies and a radius).
  - **`Shift` + left-click**: Remove a music region.
  - Press `Ctrl+M` to edit the map's global music.
- **Quick Actions**:
  - `Delete`: Remove the unit or structure under the mouse cursor.
  - `Shift+L`: Open **Locate Unit/Structure** to jump to an entity by ID.
  - `R`: Rotate the unit under the mouse cursor.

---

## Logic, Triggers, and Traps (`Shift+G`)

- **Left-click on a tile** — **Trigger Manager**:
  - Manage map triggers with up to 3 checks (operator and two operands), up to 4 instances, and a **Run once** toggle.
  - Use **Add** to duplicate a trigger and **Delete** to remove one.
  - Open **Check Manager** and **Instance Manager** to build the check/instance lists (double-click a template to add one, click **Validate** to flag unit IDs missing from the map, click **Done** to store changes).
  - Click **OK** to keep your session's changes, or press `Escape` / close the dialog to discard them. Confirmed sessions can also be undone with `Ctrl+Z`.
- **Right-click on a tile** — **Traps Manager**: Configure spells cast from that tile.
- **Right-click on a structure** — **Cast from structure**: Configure spells cast from that structure.

---

## Selection, Clipboard, and History

- **Select Area (`Ctrl+B`)**: Click two corners on the map to select a rectangular region (right-click cancels).
- **Cut / Copy / Paste**:
  - `Ctrl+X` (or `Shift+Delete`): Cut the selection.
  - `Ctrl+C` (or `Ctrl+Insert`): Copy the selection.
  - `Ctrl+V`: Enter paste mode, then left-click on the map to paste.
  - Use **Clipboard holds** in the **Settings** card to choose which layers are copied/pasted (tiles, altitudes, objects, and empty objects).
- **Undo / Redo**: `Ctrl+Z` to undo; `Ctrl+Y` or `Ctrl+Shift+Z` to redo.

---

## Map Settings, Players, and Lighting

- **Map Settings (`Ctrl+Shift+G`)**: Edit the map name, author/copyright, recommended player count, and view/update the minimum level computed from the map's units.
- **Players (`Shift+P`)**: Add or delete players and configure their name (up to 31 characters), type (**Human** / **Computer**), starting money, color (`0`–`15`), **Quest Kill Player** flag, and **Diplomacy relations** (Enemy, Neutral, Alliance, Vision).
- **Time of Day**: In the **Time of day** card, check **Show Time of the day** to preview lighting and drag the slider (in quarter-hour steps) to adjust the map's time.
- **Light Settings**: Click the sun icon at the end of the tools bar to adjust **Brightness**, **Contrast**, **Solar Angle**, and **Starting Time**.

---

## Settings and Overlays

Available in the **Settings** card (and via shortcuts):

- **Grid** (`Ctrl+G` or `G`): Show tile grid overlay.
- **Randomize tiles while drawing**: Vary tile variants automatically when painting.
- **Altitude smoothing** (`Ctrl+Shift+A`): Smooth height transitions while sculpting.
- **Structure leveling** (`Ctrl+Shift+L`): Automatically flatten terrain beneath placed structures.
- **Group/Unit ID** (`Ctrl+Shift+I`): Display group and unit IDs on the map.
- **View ranges** (`Ctrl+Shift+V`): Display unit view ranges.

---

## Keyboard Shortcuts

A built-in shortcut cheat sheet is also available anytime under **Keys** in the bottom footer. Shortcuts are disabled while typing in an input field.

### File & Map

| Shortcut | Action |
|---|---|
| `Alt+N` | New map |
| `Ctrl+O` | Open `.alm` map |
| `Ctrl+S` | Export `.alm` |
| `Shift+P` | Players & diplomacy |
| `Ctrl+Shift+G` | Global map settings |
| `Ctrl+M` | Global map music |
| `Shift+L` | Locate unit/structure by ID |
| `PageUp` / `PageDown` | Raise / lower entire map altitude by 10 |

### Tools & Brushes

| Shortcut | Action |
|---|---|
| `Space` | Draw terrain |
| `Shift+1`…`Shift+9`, `Shift+0` | Select terrain brush |
| `Shift+R` | Flip tile |
| `Shift+A` | Altitude tool |
| `Shift+T` | Roads / special tiles |
| `Shift+O` | Objects |
| `Shift+S` | Structures |
| `Shift+B` | Bridges |
| `Shift+U` | Units |
| `Shift+I` | Items / backpacks |
| `Shift+G` | Logic (triggers & spells) |
| `Shift+M` | Music regions |
| `Ctrl+B` | Select area |

### Edit & Entities

| Shortcut | Action |
|---|---|
| `Ctrl+Z` | Undo |
| `Ctrl+Y` / `Ctrl+Shift+Z` | Redo |
| `Ctrl+X` / `Shift+Delete` | Cut selection |
| `Ctrl+C` / `Ctrl+Insert` | Copy selection |
| `Ctrl+V` | Paste selection |
| `Delete` | Remove unit or structure under cursor |
| `R` | Rotate unit or structure under cursor |

### View & Settings

| Shortcut | Action |
|---|---|
| `Ctrl+G` or `G` | Toggle grid |
| `Ctrl+Shift+A` | Toggle altitude smoothing |
| `Ctrl+Shift+L` | Toggle structure leveling |
| `Ctrl+Shift+I` | Toggle group/unit IDs |
| `Ctrl+Shift+V` | Toggle view ranges |
| `Ctrl+Shift+M` | Toggle side panel |
| `Ctrl + Wheel` | Zoom centered on cursor |
| `Shift + Wheel` | Scroll horizontally |
| `Arrow keys` / `Home` / `End` | Scroll map |

> **Note on browser shortcuts:** To avoid hijacking standard browser behavior, `Ctrl+N`, `Ctrl+Shift+T`, `Ctrl+1`–`3`, `Ctrl+R`, `Ctrl+Shift+R`, `Ctrl+L`, and `Ctrl+E` are left to the browser. Use `Alt+N` for **New**, and use the toolbar/side-panel controls for minimap zoom, time of day, randomization, and light settings.
