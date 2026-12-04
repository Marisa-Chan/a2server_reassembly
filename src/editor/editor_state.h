#pragma once

#include <afxwin.h>
#include <cstdint>

class CBridge;

// Shared global editor state & tool/view flags (editor0 .data / .bss)
extern uint32_t g_ActiveTool;          // editor: 47afbc (init 0x8009 = terrain paint)
extern uint32_t g_PrevActiveTool;      // editor: 4a4a3c
extern uint32_t g_ActiveTerrainTile;   // editor: 47afc0 (init 0x8013 = grass)
extern uint8_t g_SelectedObjectId;     // editor: 47afc8 (init 1)
extern int32_t g_ShowMiniMap;          // editor: 47afcc (init 1)

extern int32_t g_PasteTiles;           // editor: 47b358 (init 1, cmd 805b)
extern int32_t g_PasteHeights;         // editor: 47b35c (init 1, cmd 805c)
extern int32_t g_PasteObjects;         // editor: 47b360 (init 1, cmd 805d)
extern int32_t g_ShowIdLabels;         // editor: 47b364 (init 1, cmd 8060)
extern int32_t g_PasteEmptyObjects;    // editor: 4a4a80 (init 0, cmd 805e)
extern int32_t g_ShowOccupancy;        // editor: 4a4a28 (init 0, cmd 8063)
extern int32_t g_SaveSimpleMode;       // editor: 4a4a30 (init 0, cmd 8064)
extern int32_t g_RandomUnitAngle;      // editor: 4a4a24 (init 0)

extern int32_t g_MiniMapDragging;      // editor: 4a4a90 (init 0)
extern int32_t g_MouseDownButton;      // editor: 4a4a8c (init 0)
extern uint32_t g_DraggedObjKey;       // editor: 4a4a88
extern int32_t g_DraggedObjMoved;      // editor: 4a4a84
extern int32_t g_LastTileX;            // editor: 4a4a70
extern int32_t g_LastTileY;            // editor: 4a4a74
extern int32_t g_DragHeightActive;     // editor: 4a4a78
extern int32_t g_DragTerrainFirst;     // editor: 4a4a7c
extern int32_t g_LastMouseX;           // editor: 4a4a60
extern int32_t g_LastMouseY;           // editor: 4a4a64
extern int32_t g_MouseDownX;           // editor: 4a4a68
extern int32_t g_MouseDownY;           // editor: 4a4a6c
extern int32_t g_DragOffsetX;          // editor: 4a4a58
extern int32_t g_DragOffsetY;          // editor: 4a4a5c
extern int32_t g_MaxDragRadius;        // editor: 4a4a40
extern CBridge* g_ActiveBridge;        // editor: 4a4a38
extern RECT g_ViewClientRect;          // editor: 4a4a48

extern char g_MusicIniPath[256];       // editor: 4a39cc

// Tool cursors loaded in CMapEditorApp::InitInstance
extern HCURSOR g_CursorHeightDown;     // editor: 4a49cc (res 0xb7)
extern HCURSOR g_CursorHeightUp;       // editor: 4a49d0 (res 0xad)
extern HCURSOR g_CursorTerrain;        // editor: 4a49d4 (res 0x88)
extern HCURSOR g_CursorTileVar;        // editor: 4a49d8 (res 0xb8)
extern HCURSOR g_CursorObject;         // editor: 4a49dc (res 0xb9)
extern HCURSOR g_CursorStruct;         // editor: 4a49e0 (res 0xdd)
extern HCURSOR g_CursorBridge;         // editor: 4a49e4 (res 0xde)
extern HCURSOR g_CursorUnit;           // editor: 4a49e8 (res 0xdf)
extern HCURSOR g_CursorSack;           // editor: 4a49ec (res 0xe0)
extern HCURSOR g_CursorSelect;         // editor: 4a49f0 (res 0xe1)
extern HCURSOR g_CursorEffect;         // editor: 4a49f4 (res 0x125)
extern HCURSOR g_CursorMusic;          // editor: 4a49f8 (res 0x126)
extern HCURSOR g_CursorMiniMap;        // editor: 4a4a18 (res 0xdc)
