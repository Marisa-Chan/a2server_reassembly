#pragma once

#include <afxwin.h>
#include <cstdint>

class CBridge;

// Shared global editor state & tool/view flags (editor0 .data / .bss)
extern uint32_t g_ActiveTool;          // 47afbc (init 0x8009 = terrain paint)
extern uint32_t g_PrevActiveTool;      // 4a4a3c
extern uint32_t g_ActiveTerrainTile;   // 47afc0 (init 0x8013 = grass)
extern uint8_t g_SelectedObjectId;     // 47afc8 (init 1)
extern int32_t g_ShowMiniMap;          // 47afcc (init 1)

extern int32_t g_PasteTiles;           // 47b358 (init 1, cmd 805b)
extern int32_t g_PasteHeights;         // 47b35c (init 1, cmd 805c)
extern int32_t g_PasteObjects;         // 47b360 (init 1, cmd 805d)
extern int32_t g_ShowIdLabels;         // 47b364 (init 1, cmd 8060)
extern int32_t g_PasteEmptyObjects;    // 4a4a80 (init 0, cmd 805e)
extern int32_t g_ShowOccupancy;        // 4a4a28 (init 0, cmd 8063)
extern int32_t g_SaveSimpleMode;       // 4a4a30 (init 0, cmd 8064)
extern int32_t g_RandomUnitAngle;      // 4a4a24 (init 0)

extern int32_t g_MiniMapDragging;      // 4a4a90 (init 0)
extern int32_t g_MouseDownButton;      // 4a4a8c (init 0)
extern uint32_t g_DraggedObjKey;       // 4a4a88
extern int32_t g_DraggedObjMoved;      // 4a4a84
extern int32_t g_LastTileX;            // 4a4a70
extern int32_t g_LastTileY;            // 4a4a74
extern int32_t g_DragHeightActive;     // 4a4a78
extern int32_t g_DragTerrainFirst;     // 4a4a7c
extern int32_t g_LastMouseX;           // 4a4a60
extern int32_t g_LastMouseY;           // 4a4a64
extern int32_t g_MouseDownX;           // 4a4a68
extern int32_t g_MouseDownY;           // 4a4a6c
extern int32_t g_DragOffsetX;          // 4a4a58
extern int32_t g_DragOffsetY;          // 4a4a5c
extern int32_t g_MaxDragRadius;        // 4a4a40
extern CBridge* g_ActiveBridge;        // 4a4a38
extern RECT g_ViewClientRect;          // 4a4a48

extern char g_MusicIniPath[256];       // 4a39cc

// Tool cursors loaded in CMapEditorApp::InitInstance
extern HCURSOR g_CursorHeightDown;     // 4a49cc (res 0xb7)
extern HCURSOR g_CursorHeightUp;       // 4a49d0 (res 0xad)
extern HCURSOR g_CursorTerrain;        // 4a49d4 (res 0x88)
extern HCURSOR g_CursorTileVar;        // 4a49d8 (res 0xb8)
extern HCURSOR g_CursorObject;         // 4a49dc (res 0xb9)
extern HCURSOR g_CursorStruct;         // 4a49e0 (res 0xdd)
extern HCURSOR g_CursorBridge;         // 4a49e4 (res 0xde)
extern HCURSOR g_CursorUnit;           // 4a49e8 (res 0xdf)
extern HCURSOR g_CursorSack;           // 4a49ec (res 0xe0)
extern HCURSOR g_CursorSelect;         // 4a49f0 (res 0xe1)
extern HCURSOR g_CursorEffect;         // 4a49f4 (res 0x125)
extern HCURSOR g_CursorMusic;          // 4a49f8 (res 0x126)
extern HCURSOR g_CursorMiniMap;        // 4a4a18 (res 0xdc)
