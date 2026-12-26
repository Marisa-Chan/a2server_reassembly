#ifndef A2_VIS_WORLDMAP_H
#define A2_VIS_WORLDMAP_H

#pragma once
#include "core/str_util.h"
#include "core/vec_util.h"
#include "vis_core.h"

class GlobalMapRouteArray : public std::vector<uint16_t> {
public:
public:
    int32_t routeCost = 0;
};

// Pathmap/graph builder state allocated by VisGlobalMap::DoOpen.
class GlobalMapGraph {
public:
    GlobalMapGraph(); // 473195 (client: 476ee5)
    ~GlobalMapGraph(); // 4733cf (client: 47711f)
    void* TakeAdjacency(void* nodePoints); // 473b4a (client: 47789a)

    void LoadPathmap(); // 473508 (client: 477258)
    void FreePathmap(); // 4735e2 (client: 477332)
    void BuildAdjacency(); // 47362d (client: 47737d)
    int32_t FloodFill(int32_t x, int32_t y, uint16_t mark, std::vector<Point>* foundPoints); // 47391f (client: 47766f)

public:
    CBmp256* pathmap; //0x0
    int32_t nodeCount; //0x4
    std::vector<Point>*** adjacencyMatrix; //0x8
    std::vector<Point> nodePoints; //0xc
    uint16_t visitedGrid[640][480]; //0x20
    uint8_t* bmp_data; // 0x96020
    Point floodPos; // 0x96024
};

//60b760
class VisGlobalMap : public VisScreen {
public:
    virtual ~VisGlobalMap(); // 47001b (client: 473d7b)

    virtual const char* GetHint() override; // 472729 (client: 476487)
    virtual void Draw() override; // 4714e7 (client: 475245)
    virtual void DrawBackground(Rect* rect) override; // 471f08 (client: 475c66)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 472cc5 (client: 476a15)
    virtual int32_t OnMouseMove(uint32_t wparam, Point pos) override; // 472d99 (client: 476ae9)
    virtual int32_t OnLButtonDown(uint32_t wparam, Point pos) override; // 473038 (client: 476d88)
    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override; // 474f10 (client: 477c10)
    virtual int32_t OnRButtonDown(uint32_t wparam, Point pos) override; // 473077 (client: 476dc7)
    virtual int32_t OnRButtonUp(uint32_t wparam, Point pos) override; // 473175 (client: 476ec5)
    virtual int32_t OnKeyDown(uint32_t wparam) override; // 4726e6 (client: 47642a)
    virtual int32_t OnChar(uint32_t wparam) override; // 4726cc (client: 476444)

    virtual void OnCreate() override; // 47031d (client: 47407b)
    virtual void DoOpen() override; // 47115d (client: 474ebb)
    virtual void DoClose(uint32_t code) override; // 471367 (client: 4750c5)

    void SetTravelOrigin(const Point& pt) { this->currentLocationPoint = pt; } // 4972a0 (client: 49a880)

    void RebuildScenarioLocations(); // 47024a (client: 473faa)
    void PopulateScenarioLocationFlags(); // 47025d (client: 473fbd)
    void ComputeTravelRoute(int32_t fromX, int32_t fromY, int32_t toX, int32_t toY); // 472820 (client: 47657e)
    void OnMapClick(); // 472dca (client: 476b1a)
    void UpdateHoveredLocation(Point pos); // 472d4b (client: 476a9b)
    void FreeBitmaps(); // 470cd9 (client: 474a37)
    void FreeSamples(); // 470571 (client: 4742cf)
    void LoadBitmaps(); // 4705c2 (client: 474320)
    void LoadSamples(); // 470504 (client: 474262)
    void FinishTravel(); // 472684 (client: 4763e2)
    void SearchRoute(uint16_t from, uint16_t to, GlobalMapRouteArray* route); // 472ada (client: 476832)

    VisGlobalMap(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* btm = nullptr); // 46fd7b (client: 473adb)
public:
    CBmp64* gmap; //0x68
    CBmp64* hero_bmp; //0x6c
    CBmp64* ballmap; //0x70
    CA16* flag1_spr; //0x74
    CA16* flag_spr; //0x78
    CA16* cross_spr; //0x7c
    CA16* mission_flg; //0x80
    CA16* flg_on_map; //0x84
    CA16* yflag_spr; //0x88
    CBmp64* scroll1_bmp; //0x8c
    CBmp64* scroll2_bmp; //0x90
    CBmp64* scroll3_bmp; //0x94
    CBmp64* scrollp1_bmp; //0x98
    CBmp64* scrollp3_bmp; //0x9c
    CBmp64* scrollp2_bmp; //0xa0
    std::vector<uint16_t> locationAvailabilityFlags; //0xa4
    std::vector<Rect> locationHitRects; //0xb8
    std::vector<Point> locationPoints; //0xcc
    std::vector<Point> travelRoutePoints; //0xe0
    Size heroBitmapSize; //0xf4
    Point heroDrawPoint; //0xfc
    Point currentLocationPoint; //0x104
    Point targetLocationPoint; //0x10c
    Rect partDetailsRect; //0x114
    int32_t hoveredLocationIndex; //0x124
    int32_t mapFlagAnimationFrame; //0x128
    int32_t travelProgress; //0x12c
    int32_t partyFlagAnimationFrame; //0x130
    int32_t targetCrossAnimationFrame; //0x134
    uint32_t bestRouteCost; //0x138
    GlobalMapRouteArray routeNodeIndices; //0x13c
    void* routeAdjacencyMatrix; //0x154
    std::vector<Point> graphNodePoints; //0x158
    std::vector<uint32_t> locationMetadata; //0x16c
    CSound snd_scrollup; //0x180
    CSound snd_scrolldn; //0x184
    CSound snd_point1; //0x188
    CSound snd_point2; //0x18c
    int32_t routePointSoundIndex; //0x190
    int32_t renderActiveFlag; //0x194
    std::string hoveredLocationTitle; //0x198
    std::vector<std::string> hoveredLocationLines; //0x19c
    int32_t umoirMapMode; //0x1b0
};

#endif
