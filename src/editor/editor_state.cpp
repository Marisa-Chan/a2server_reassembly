#include "editor/editor_state.h"

uint32_t g_ActiveTool = 0x8009;          // 47afbc
uint32_t g_PrevActiveTool = 0;           // 4a4a3c
uint32_t g_ActiveTerrainTile = 0x8013;   // 47afc0
uint8_t g_SelectedObjectId = 1;          // 47afc8
int32_t g_ShowMiniMap = 1;               // 47afcc

int32_t g_PasteTiles = 1;                // 47b358
int32_t g_PasteHeights = 1;              // 47b35c
int32_t g_PasteObjects = 1;              // 47b360
int32_t g_ShowIdLabels = 1;              // 47b364
int32_t g_PasteEmptyObjects = 0;         // 4a4a80
int32_t g_ShowOccupancy = 0;             // 4a4a28
int32_t g_SaveSimpleMode = 0;            // 4a4a30
int32_t g_RandomUnitAngle = 0;           // 4a4a24

int32_t g_MiniMapDragging = 0;           // 4a4a90
int32_t g_MouseDownButton = 0;           // 4a4a8c
uint32_t g_DraggedObjKey = 0;            // 4a4a88
int32_t g_DraggedObjMoved = 0;           // 4a4a84
int32_t g_LastTileX = 0;                 // 4a4a70
int32_t g_LastTileY = 0;                 // 4a4a74
int32_t g_DragHeightActive = 0;          // 4a4a78
int32_t g_DragTerrainFirst = 0;          // 4a4a7c
int32_t g_LastMouseX = 0;                // 4a4a60
int32_t g_LastMouseY = 0;                // 4a4a64
int32_t g_MouseDownX = 0;                // 4a4a68
int32_t g_MouseDownY = 0;                // 4a4a6c
int32_t g_DragOffsetX = 0;               // 4a4a58
int32_t g_DragOffsetY = 0;               // 4a4a5c
int32_t g_MaxDragRadius = 0;             // 4a4a40
CBridge* g_ActiveBridge = nullptr;       // 4a4a38
RECT g_ViewClientRect = { 0, 0, 0, 0 };  // 4a4a48

char g_MusicIniPath[256] = {};           // 4a39cc

HCURSOR g_CursorHeightDown = nullptr;    // 4a49cc
HCURSOR g_CursorHeightUp = nullptr;      // 4a49d0
HCURSOR g_CursorTerrain = nullptr;       // 4a49d4
HCURSOR g_CursorTileVar = nullptr;       // 4a49d8
HCURSOR g_CursorObject = nullptr;        // 4a49dc
HCURSOR g_CursorStruct = nullptr;        // 4a49e0
HCURSOR g_CursorBridge = nullptr;        // 4a49e4
HCURSOR g_CursorUnit = nullptr;          // 4a49e8
HCURSOR g_CursorSack = nullptr;          // 4a49ec
HCURSOR g_CursorSelect = nullptr;        // 4a49f0
HCURSOR g_CursorEffect = nullptr;        // 4a49f4
HCURSOR g_CursorMusic = nullptr;         // 4a49f8
HCURSOR g_CursorMiniMap = nullptr;       // 4a4a18
