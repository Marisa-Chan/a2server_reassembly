#include "core/win_ui_compat.h"
#include "core/charset.h"
#include "patch/client_config.h"
#include "patch/locale.h"
#include "core/time_util.h"

#include "server.h"
#include "main_window.h"
#include "gfx.h"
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
#include "vis_worldmap.h"
#include "vis_playing_area.h"
#include "gfx_render_pipeline.h"
#include "campaign.h"
#include "director.h"

// Statics for VisGlobalMap::MsgProc (65FA30, 65FA68 in the binary).
static uint8_t gmap_repaint_init = 0;     // 65FA30 init-done flag
static uint32_t gmap_repaint_ts = 0;      // 65FA68 timestamp of the last throttled repaint

// 47024a (client: 473faa)
void VisGlobalMap::RebuildScenarioLocations() {
    this->PopulateScenarioLocationFlags();
}

// 47025d (client: 473fbd)
void VisGlobalMap::PopulateScenarioLocationFlags() {
    std::list<ScenarioLocation*> *locs = ScenarioGetAllLocations();
    for (auto pos = locs->begin(); pos != locs->end();) {
        ScenarioLocation* loc = *pos++;
        this->locationPoints.push_back(loc->GetRect().TopLeft());

        if (loc->GetRect().BottomRight() == Point(0, 0)) {
            this->locationAvailabilityFlags.push_back(1);
        } else {
            this->locationAvailabilityFlags.push_back(0);
        }
    }
}


// 4714e7 (client: 475245)
void VisGlobalMap::Draw() {
    Point screen_pt = this->rect.TopLeft();
    int32_t screen_x = screen_pt.x;
    int32_t screen_y = screen_pt.y;
    int32_t travel_arrived = 0;
    int32_t arrival_index = 0;

    if (this->renderActiveFlag == 0) {
        return;
    }

    // GPU/CPU-паритет: карта рисуется через render-пайплайн (RenderScope(Gui))
    // — на GPU она попадает в GUI-FBO, на CPU — в back surface. Клип = весь экран.
    Rect old_clip;
    GetClipRect(&old_clip);
    Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
    SetClipRect(full_clip);
    const bool is_mp_campaign = (GetMainWindow()->sessionMode != SESSION_LOCAL_BATTLE);
    {
    RenderScope scope_gui(RenderLayer::Gui);
    this->gmap->Draw(screen_x, screen_y, 0, 0, 0);

    if (this->umoirMapMode == 0 || is_mp_campaign) {
        if (this->travelRoutePoints.empty() && this->travelProgress == 0) {
            this->OnMapClick();
        }
    } else {
        if (this->travelProgress < 8) {
            ScenarioLocation* loc = ScenarioGetAvailableLocations()->front();
            Point loc_pt = loc->GetRect().TopLeft();
            this->targetLocationPoint = loc_pt;
            this->ComputeTravelRoute(this->currentLocationPoint.x, this->currentLocationPoint.y,
                this->targetLocationPoint.x, this->targetLocationPoint.y);
            this->travelProgress = 8;
        }
    }

    if (this->travelProgress == 0) {
        for (int32_t i = 0; i < IntSize(this->travelRoutePoints); i++) {
            if (i % 8 == 0) {
                Point& pt = this->travelRoutePoints[i];
                int32_t w = this->ballmap->GetWidth(0);
                int32_t h = this->ballmap->GetHeight(0);
                this->ballmap->DrawSubRectMasked(screen_x + pt.x - w / 2, screen_y + pt.y - h / 2, 0, 0, w, h);
            }
        }
        for (ScenarioLocation* loc : *(ScenarioGetAvailableLocations())) {
            Point loc_pt = loc->GetRect().TopLeft();
            if (this->umoirMapMode == 0) {
                if (this->currentLocationPoint != Point(loc_pt.x, loc_pt.y)) {
                    if (this->targetLocationPoint == Point(loc_pt.x, loc_pt.y)) {
                        this->mission_flg->Draw(screen_x - 5 + loc_pt.x, screen_y - 0x29 + loc_pt.y,
                            this->mapFlagAnimationFrame, 0, 0);
                    } else {
                        this->flg_on_map->Draw(screen_x - 5 + loc_pt.x, screen_y - 0x25 + loc_pt.y,
                            this->mapFlagAnimationFrame, 0, 0);
                    }
                }
            } else if (!is_mp_campaign || this->currentLocationPoint != Point(loc_pt.x, loc_pt.y)) {
                this->flag1_spr->Draw(screen_x - 4 + loc_pt.x, screen_y - 0x20 + loc_pt.y,
                    this->mapFlagAnimationFrame, 0, 0);
            }
        }
    } else {
        int32_t dot_count = this->travelProgress;
        if (dot_count >= (IntSize(this->travelRoutePoints) - 1)) {
            dot_count = (IntSize(this->travelRoutePoints) - 1);
        }
        for (int32_t i = 0; i < dot_count; i++) {
            if (i % 8 == 0) {
                Point& pt = this->travelRoutePoints[i];
                int32_t w = this->ballmap->GetWidth(0);
                int32_t h = this->ballmap->GetHeight(0);
                this->ballmap->DrawSubRectMasked(screen_x + pt.x - w / 2, screen_y + pt.y - h / 2, 0, 0, w, h);
            }
        }
        int32_t cross_frames = this->cross_spr->GetFrameCount();
        if (this->targetCrossAnimationFrame < cross_frames - 1) {
            this->cross_spr->Draw(screen_x - 10 + this->targetLocationPoint.x,
                screen_y - 0xC + this->targetLocationPoint.y, this->targetCrossAnimationFrame, 0, 0);
        } else {
            this->cross_spr->Draw(screen_x - 10 + this->targetLocationPoint.x,
                screen_y - 0xC + this->targetLocationPoint.y, cross_frames - 1, 0, 0);
        }
        this->targetCrossAnimationFrame++;
        this->travelProgress += 8;
        if (this->travelProgress < (IntSize(this->travelRoutePoints) - 1)) {
            CSound& cur_snd = (this->routePointSoundIndex == 0) ? this->snd_point1 : this->snd_point2;
            if (!IsSfxPlaying(&cur_snd)) {
                this->routePointSoundIndex = (this->routePointSoundIndex + 1) & 1;
                CSound& new_snd = (this->routePointSoundIndex == 0) ? this->snd_point1 : this->snd_point2;
                CSound::Play(new_snd);
            }
        }
        if (this->travelProgress > IntSize(this->travelRoutePoints)
            && this->targetCrossAnimationFrame > this->cross_spr->GetFrameCount() + 1) {
            this->currentLocationPoint = this->targetLocationPoint;
            this->travelProgress = 0;
            this->travelRoutePoints.clear();
            int32_t i;
            for (i = 0; i < IntSize(this->locationPoints); i++) {
                Point& pt = this->locationPoints[i];
                if (pt == this->targetLocationPoint) {
                    break;
                }
            }
            travel_arrived = 1;
            arrival_index = i;
        }
    }

    this->mapFlagAnimationFrame = (this->mapFlagAnimationFrame + 1) % this->flag1_spr->GetFrameCount();
    if (this->umoirMapMode != 0) {
        this->flag_spr->Draw(screen_x - 0xA + this->currentLocationPoint.x,
            screen_y - 0x18 + this->currentLocationPoint.y, this->partyFlagAnimationFrame, 0, 0);
    } else {
        this->yflag_spr->Draw(screen_x - 0x14 + this->currentLocationPoint.x,
            screen_y - 0x2C + this->currentLocationPoint.y, this->partyFlagAnimationFrame, 0, 0);
    }
    this->partyFlagAnimationFrame = (this->partyFlagAnimationFrame + 1) % this->flag_spr->GetFrameCount();

    if ((this->umoirMapMode == 0 || is_mp_campaign) && !this->hoveredLocationTitle.empty()) {
        g_font4->DrawTxt(screen_x + 0xE6, screen_y + 0x1B, this->hoveredLocationTitle.c_str(), CGameFont::ALIGN_HCENTER,
            palette_brown_derby->GetPalette(0));
        if (!this->hoveredLocationLines.empty()) {
            int32_t upper = (IntSize(this->hoveredLocationLines) - 1);
            for (int32_t i = 0; i < upper; i++) {
                g_font2->DrawTxt(screen_x + 0xE6, screen_y + 0x30 + i * 10,
                    this->hoveredLocationLines[i].c_str(), CGameFont::ALIGN_HCENTER, clrsh_InvBarleyCorn);
            }
            const std::string& last_line = this->hoveredLocationLines[upper];
            std::string trimmed = StrLeft(last_line, (std::max)(0, IntSize(last_line) - 2));
            g_font2->DrawTxt(screen_x + 0xE6, screen_y + 0x30 + upper * 10, trimmed.c_str(), CGameFont::ALIGN_HCENTER, clrsh_InvBarleyCorn);
        }
    }

    CVisualObject::Draw();
    }
    SetClipRect(old_clip);
    if (travel_arrived != 0) {
        std::list<ScenarioLocation*>* locs = ScenarioGetAvailableLocations();
        if (is_mp_campaign) {
            ScenarioLocation* chosen = nullptr;
            for (auto pos = locs->begin(); pos != locs->end();) {
                ScenarioLocation* loc = *pos++;
                Point loc_pt = loc->GetRect().TopLeft();
                if (this->targetLocationPoint == Point(loc_pt.x, loc_pt.y)) {
                    chosen = loc;
                    break;
                }
            }
            this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
            if (chosen != nullptr) {
                if (chosen->GetKind() == 1) {
                    g_Director->net_local.SendClientScenarioAction(
                        CAMPAIGN_ACTION_ENTER_LOCATION, static_cast<uint32_t>(chosen->GetId()));
                } else if (chosen->GetKind() == 2) {
                    g_Director->net_local.SendClientScenarioAction(
                        CAMPAIGN_ACTION_TRAVEL_TOWN, static_cast<uint32_t>(chosen->GetId()));
                }
            }
        } else {
            this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
            GetMainWindow()->PostMessage(MAIN_MSG_ENTER_SCENARIO_LOCATION, 0, 0);
            if (this->umoirMapMode == 0) {
                for (auto pos = locs->begin(); pos != locs->end();) {
                    ScenarioLocation* loc = *pos++;
                    Point loc_pt = loc->GetRect().TopLeft();
                    if (this->targetLocationPoint == Point(loc_pt.x, loc_pt.y)) {
                        ScenarioEnterLocation(loc);
                        break;
                    }
                }
            } else {
                ScenarioEnterLocation(locs->front());
            }
        }
    }
    this->UpdateHoveredLocation(Point(g_mousept.GetX(), g_mousept.GetY()));
}


// 471367 (client: 4750c5)
void VisGlobalMap::DoClose(uint32_t code) {
    this->renderActiveFlag = 0;
    this->FreeBitmaps();
    this->FreeSamples();
    if (this->routeAdjacencyMatrix != nullptr) {
        void** rows = static_cast<void**>(this->routeAdjacencyMatrix);
        for (int32_t i = 0; i < IntSize(this->graphNodePoints); i++) {
            std::vector<Point>** row = static_cast<std::vector<Point>**>(rows[i]);
            for (int32_t j = 0; j < IntSize(this->graphNodePoints); j++) {
                if (row[j] != nullptr) {
                    delete row[j];
                }
            }
        }
        for (int32_t i = 0; i < IntSize(this->graphNodePoints); i++) {
            operator delete(rows[i]);
        }
        operator delete(rows);
    }
    this->routeAdjacencyMatrix = nullptr;
    this->graphNodePoints.clear();
    this->travelRoutePoints.clear();
    VisScreen::DoClose(code);
}


// 473195 (client: 476ee5)
GlobalMapGraph::GlobalMapGraph() {
    for (int32_t x = 0; x < 640; x++) {
        for (int32_t y = 0; y < 480; y++) {
            this->visitedGrid[x][y] = 0;
        }
    }
    this->pathmap = nullptr;
    this->LoadPathmap();
    this->bmp_data = static_cast<uint8_t*>(this->pathmap->GetData());
    this->nodeCount = 0;
    for (int32_t x = 0; x < 640; x++) {
        for (int32_t y = 0; y < 480; y++) {
            int32_t offset = y * 640 + x;
            if (this->bmp_data[offset] == 2) {
                this->nodeCount++;
                this->nodePoints.push_back(Point(x, y));
            }
        }
    }
    this->adjacencyMatrix = static_cast<std::vector<Point>***>(operator new(static_cast<size_t>(this->nodeCount) * sizeof(std::vector<Point>**)));
    for (int32_t i = 0; i < this->nodeCount; i++) {
        this->adjacencyMatrix[i] = static_cast<std::vector<Point>**>(operator new(static_cast<size_t>(this->nodeCount) * sizeof(std::vector<Point>*)));
    }
    for (int32_t i = 0; i < this->nodeCount; i++) {
        for (int32_t j = 0; j < this->nodeCount; j++) {
            this->adjacencyMatrix[i][j] = nullptr;
        }
    }
    this->BuildAdjacency();
}


// 47362d (client: 47737d)
void GlobalMapGraph::BuildAdjacency() {
    std::vector<Point> foundPoints;
    std::vector<Point> reverseBuf;
    for (int32_t i = 0; i < this->nodeCount; i++) {
        foundPoints.clear();
        foundPoints.push_back(this->nodePoints[i]);
        Point node = this->nodePoints[i];
        this->visitedGrid[node.x][node.y] = 1;
        this->floodPos = node;
        int32_t size;
        do {
            this->FloodFill(this->floodPos.x, this->floodPos.y, 2, &foundPoints);
            size = IntSize(foundPoints);
            if (size != 1) {
                Point last = foundPoints.back();
                for (int32_t j = 0; j < this->nodeCount; j++) {
                    if (this->nodePoints[j] == last) {
                        if (this->adjacencyMatrix[i][j] == nullptr) {
                            this->adjacencyMatrix[i][j] = new std::vector<Point>();
                            VecInsertAt(*this->adjacencyMatrix[i][j], 0, &foundPoints);
                            reverseBuf.clear();
                            while (!foundPoints.empty()) {
                                VecInsertAt(reverseBuf, 0, foundPoints[0]);
                                VecRemoveAt(foundPoints, 0);
                            }
                            this->adjacencyMatrix[j][i] = new std::vector<Point>();
                            VecInsertAt(*this->adjacencyMatrix[j][i], 0, &reverseBuf);
                            foundPoints.push_back(this->nodePoints[i]);
                        }
                        break;
                    }
                }
            }
        } while (size > 1);
    }
}


// 4733cf (client: 47711f)
GlobalMapGraph::~GlobalMapGraph() {
    this->FreePathmap();
    if (this->adjacencyMatrix != nullptr) {
        for (int32_t i = 0; i < this->nodeCount; i++) {
            for (int32_t j = 0; j < this->nodeCount; j++) {
                std::vector<Point>* cell = this->adjacencyMatrix[i][j];
                if (cell != nullptr) {
                    delete cell;
                }
            }
        }
        for (int32_t i = 0; i < this->nodeCount; i++) {
            operator delete(this->adjacencyMatrix[i]);
        }
        operator delete(this->adjacencyMatrix);
    }
}


// 47391f (client: 47766f)
int32_t GlobalMapGraph::FloodFill(int32_t x, int32_t y, uint16_t mark, std::vector<Point>* foundPoints) {
    int32_t centerOffset = y * 640 + x;
    for (int32_t nx = x - 1; nx <= x + 1; nx++) {
        if (nx < 0 || nx >= 640) {
            continue;
        }
        for (int32_t ny = y - 1; ny <= y + 1; ny++) {
            if (ny < 0 || ny >= 480) {
                continue;
            }
            Point pt(nx, ny);
            if (pt == Point(x, y)) {
                continue;
            }
            int32_t offset = ny * 640 + nx;
            if (this->bmp_data[offset] == 1) {
                if (this->visitedGrid[nx][ny] == 0) {
                    this->visitedGrid[nx][ny] = mark;
                    foundPoints->push_back(Point(nx, ny));
                    if (this->FloodFill(nx, ny, mark + 1, foundPoints) == 0) {
                        return 0;
                    }
                }
            } else if (this->bmp_data[offset] == 2) {
                if (this->floodPos != Point(nx, ny)) {
                    foundPoints->push_back(Point(nx, ny));
                    return 0;
                }
            } else if (this->bmp_data[offset] == 1 && this->bmp_data[centerOffset] == 2 && this->visitedGrid[nx][ny] != 0) {
                // already-visited cell next to a node: nothing to do
            }
        }
    }
    return 0;
}


// 473508 (client: 477258)
void GlobalMapGraph::LoadPathmap() {
    MainWindow* mainWnd = GetMainWindow();
    this->FreePathmap();
    if (mainWnd->vis_globalmap->umoirMapMode != 0) {
        this->pathmap = new CBmp256("graphics\\Global.Map\\UmoirPath.bmp");
    } else {
        this->pathmap = new CBmp256("graphics\\Global.Map\\PathMap.bmp");
    }
}


// 4735e2 (client: 477332)
void GlobalMapGraph::FreePathmap() {
    if (this->pathmap != nullptr) {
        delete this->pathmap;
    }
    this->pathmap = nullptr;
}


// 473b4a (client: 47789a)
void* GlobalMapGraph::TakeAdjacency(void* nodePoints) {
    std::vector<Point>*** matrix = this->adjacencyMatrix;
    this->adjacencyMatrix = nullptr;
    VecInsertAt(*static_cast<std::vector<Point>*>(nodePoints), 0, &this->nodePoints);
    return matrix;
}


// 47115d (client: 474ebb)
void VisGlobalMap::DoOpen() {
    g_mousept.DisableHint();
    this->LoadBitmaps();
    this->LoadSamples();
    ReadFileToString(tangar_locale::globalmap, &g_MissionText);
#ifdef A2CLIENT
    if (g_MissionText.find("#town1") == std::string::npos) {
        const char* lang = tangar_cfg::z_russian ? "ru" : "en";
        char camp_gmap_path[128];
        snprintf(camp_gmap_path, sizeof(camp_gmap_path), "campaign_a2\\locale\\%s\\globalmap.txt", lang);
        ResArchiveFile camp_f;
        if (camp_f.Open(camp_gmap_path, BinaryFile::kRead)) {
            uint32_t len = static_cast<uint32_t>(camp_f.GetLength());
            if (len > 0) {
                std::vector<char> buf(len + 1, '\0');
                camp_f.Read(buf.data(), len);
                Cp1251ToCp866(buf.data(), buf.data());
                if (!g_MissionText.empty() && g_MissionText.back() != '\n') {
                    g_MissionText += "\r\n";
                }
                g_MissionText += buf.data();
            }
            camp_f.Close();
        }
    }
#endif
    this->routePointSoundIndex = 0;
    GlobalMapGraph* thing = new GlobalMapGraph();
    this->graphNodePoints.clear();
    this->routeAdjacencyMatrix = thing->TakeAdjacency(&this->graphNodePoints);
    delete thing;
    this->partyFlagAnimationFrame = 0;
    this->targetCrossAnimationFrame = 0;
    this->locationMetadata.clear();
    // Очистка экрана через render-пайплайн: на GPU чёрный фон ложится в GUI-FBO,
    // на CPU — в back surface. Клип = весь экран.
    {
        Rect saved_clip;
        GetClipRect(&saved_clip);
        Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
        SetClipRect(full_clip);
        {
            RenderScope scope(RenderLayer::Gui);
            FillRectColorSimple(g_ScreenSize.left, g_ScreenSize.top, g_ScreenSize.right, g_ScreenSize.bottom, 0);
        }
        SetClipRect(saved_clip);
    }
    FlushScreen();
    VisScreen::DoOpen();
    g_Cursors[CURSOR_SELECT]->Use();
    this->renderActiveFlag = 1;
    g_mousept.EnableHint();
}


// 47031d (client: 47407b)
void VisGlobalMap::OnCreate() {
    this->hero_bmp = nullptr;
    this->routeAdjacencyMatrix = nullptr;
    this->ballmap = nullptr;
    this->flag1_spr = nullptr;
    this->flag_spr = nullptr;
    this->cross_spr = nullptr;
    this->flg_on_map = nullptr;
    this->yflag_spr = nullptr;
    this->scroll1_bmp = nullptr;
    this->scrollp1_bmp = nullptr;
    this->gmap = nullptr;
    this->scroll3_bmp = nullptr;
    this->mission_flg = nullptr;
    this->scrollp2_bmp = nullptr;
    this->snd_scrollup.sample = nullptr;
    this->snd_point1.sample = nullptr;
    this->snd_point2.sample = nullptr;
    this->scroll2_bmp = nullptr;
    this->scrollp3_bmp = nullptr;
    this->snd_scrolldn.sample = nullptr;
    this->partDetailsRect.SetRectEmpty();
    this->mapFlagAnimationFrame = 0;
    this->travelProgress = 0;
    this->hoveredLocationIndex = -1;
    this->heroBitmapSize = Size(0xA, 0x14);

    this->AddChild(new VisButton(4, 0x21C, 0x1C2, 0x21C, 0x1C2, " ", g_font1, clrsh_TechBlack, 0x7FFF, 0, nullptr));
}


// 472729 (client: 476487)
const char* VisGlobalMap::GetHint() {
    if (this->renderActiveFlag == 0) {
        return nullptr;
    }
    if (!this->partDetailsRect.IsRectNull()) {
        return nullptr;
    }
    Point pt(g_mousept.GetX() - this->rect.left, g_mousept.GetY() - this->rect.top);
    for (int32_t i = 0; i < IntSize(this->locationHitRects); i++) {
        if (this->locationHitRects[i].PtInRect(pt)) {
            if (this->locationAvailabilityFlags[i] == 0) {
                return nullptr;
            }
            return g_GlobalMapLocationHints.GetLine(i);
        }
    }
    return nullptr;
}


// 473077 (client: 476dc7)
int32_t VisGlobalMap::OnRButtonDown(uint32_t wparam, Point pos) {
    if (GetMainWindow()->sessionMode != SESSION_LOCAL_BATTLE && this->travelProgress == 0) {
        this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
        return 1;
    }
    // Binary builds the popup rect from heroDrawPoint, which nothing ever
    // writes (stays (0,0) from the ctor) — vanilla quirk, kept faithfully.
    Rect popup_rect(Point(this->heroDrawPoint), this->heroBitmapSize);
    Point screen_pt = this->rect.TopLeft();
    pos -= Size(screen_pt.x, screen_pt.y);
    if (popup_rect.PtInRect(pos)) {
        int32_t count = IntSize(g_StructEnter.structure_list);
        if (count < 2) {
            count = 2;
        }
        this->partDetailsRect = Rect(0x64, 0x64, 0x15E, count * 0x14 + 0x78);
    }
    return 1;
}

// 472cc5 (client: 476a15)
int32_t VisGlobalMap::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    if ((gmap_repaint_init & 1) == 0) {
        gmap_repaint_init |= 1;
        gmap_repaint_ts = GetTicksMs() - 100;
    }
    if (msg == VIS_MSG_FRAME_TICK) {
        if (GetTicksMs() - gmap_repaint_ts >= 100) {
            this->Redraw();
            gmap_repaint_ts = GetTicksMs();
        }
    }
    return VisScreen::MsgProc(msg, wparam, lparam);
}


// 473038 (client: 476d88)
int32_t VisGlobalMap::OnLButtonDown(uint32_t wparam, Point pos) {
    if (this->travelProgress == 0) {
        MainWindow* mwnd = GetMainWindow();
        if (mwnd->sessionMode != SESSION_LOCAL_BATTLE) {
            if (this->targetLocationPoint == this->currentLocationPoint) {
                this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                return 1;
            }
            ScenarioLocation* chosen = nullptr;
            for (ScenarioLocation* loc : *(ScenarioGetAvailableLocations())) {
                Point loc_pt = loc->GetRect().TopLeft();
                if (this->targetLocationPoint == Point(loc_pt.x, loc_pt.y)) {
                    chosen = loc;
                    break;
                }
            }
            if (chosen == nullptr) {
                return 1;
            }
            if (chosen->GetKind() == 1) {
                const bool is_main = (mwnd->vis_map_context != nullptr &&
                                      mwnd->vis_map_context->my_main_unit != nullptr &&
                                      ActiveCampaign().client_main_player_id == mwnd->vis_map_context->my_main_unit->index);
                if (!is_main) {
                    this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                    g_Director->net_local.SendClientScenarioAction(
                        CAMPAIGN_ACTION_ENTER_LOCATION, static_cast<uint32_t>(chosen->GetId()));
                    return 1;
                }
            }
        }
        this->travelProgress = 8;
    } else {
        this->FinishTravel();
    }
    return 1;
}


// 472d99 (client: 476ae9)
int32_t VisGlobalMap::OnMouseMove(uint32_t wparam, Point pos) {
    if (this->travelProgress == 0) {
        this->OnMapClick();
    }
    this->UpdateHoveredLocation(pos);
    return 0;
}


// 473175 (client: 476ec5)
int32_t VisGlobalMap::OnRButtonUp(uint32_t wparam, Point pos) {
    this->partDetailsRect.SetRectEmpty();
    return 1;
}


// 4726cc (client: 476444)
int32_t VisGlobalMap::OnChar(uint32_t wparam) {
    if (GetMainWindow()->sessionMode != SESSION_LOCAL_BATTLE && wparam == VK_ESCAPE) {
        this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
        return 1;
    }
    this->FinishTravel();
    return 1;
}


// 4726e6 (client: 47642a)
int32_t VisGlobalMap::OnKeyDown(uint32_t wparam) {
    if (GetMainWindow()->sessionMode != SESSION_LOCAL_BATTLE && wparam == VK_ESCAPE) {
        this->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
        return 1;
    }
    this->FinishTravel();
    return 1;
}


// 474f10 (client: 477c10)
int32_t VisGlobalMap::OnLButtonUp(uint32_t wparam, Point pos) {
    return 0;
}


// 471f08 (client: 475c66)
void VisGlobalMap::DrawBackground(Rect* rect) {
}


// 47001b (client: 473d7b) - (scalar deleting dtor ??_G at 473D70)
VisGlobalMap::~VisGlobalMap() {
    this->FreeBitmaps();
    this->FreeSamples();
    this->locationHitRects.clear();
    this->locationPoints.clear();
    if (this->routeAdjacencyMatrix != nullptr) {
        void** rows = static_cast<void**>(this->routeAdjacencyMatrix);
        for (int32_t i = 0; i < IntSize(this->graphNodePoints); i++) {
            std::vector<Point>** row = static_cast<std::vector<Point>**>(rows[i]);
            for (int32_t j = 0; j < IntSize(this->graphNodePoints); j++) {
                if (row[j] != nullptr) {
                    delete row[j];
                }
            }
        }
        for (int32_t i = 0; i < IntSize(this->graphNodePoints); i++) {
            operator delete(rows[i]);
        }
        operator delete(rows);
    }
    this->routeAdjacencyMatrix = nullptr;
    this->graphNodePoints.clear();
}


// 46fd7b (client: 473adb)
VisGlobalMap::VisGlobalMap(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameBitmap* btm)
    : VisScreen(_id, l, t, r, b, btm) {
    this->OnCreate();
}


// 4705c2 (client: 474320)
void VisGlobalMap::LoadBitmaps() {
    this->FreeBitmaps();
    if (this->umoirMapMode != 0) {
        this->gmap = new CBmp64(tangar_locale::gfx_umoir);
    } else {
        this->gmap = new CBmp64(tangar_locale::gfx_gmap);
    }
    g_mousept.Update();
    this->flag1_spr = new CA16("graphics\\Global.Map\\Flag1\\sprites.16a");
    this->flag1_spr->ResetPalette(0x10, 4, 0);
    g_mousept.Update();
    this->flag_spr = new CA16("graphics\\Global.Map\\Flag\\sprites.16a");
    this->flag_spr->ResetPalette(0x10, 4, 0);
    g_mousept.Update();
    this->cross_spr = new CA16("graphics\\Global.Map\\Cross\\sprites.16a");
    this->cross_spr->ResetPalette(0x10, 4, 0);
    g_mousept.Update();
    this->ballmap = new CBmp64("graphics\\Global.Map\\BallMap.bmp");
    g_mousept.Update();
    this->hero_bmp = new CBmp64("graphics\\Global.Map\\Hero.bmp");
    g_mousept.Update();
    this->heroBitmapSize = Size(this->hero_bmp->GetWidth(0), this->hero_bmp->GetHeight(0));
    this->flg_on_map = new CA16("graphics\\Global.Map\\FlagOnMap\\sprites.16a");
    this->flg_on_map->ResetPalette(0x10, 4, 0);
    g_mousept.Update();
    this->mission_flg = new CA16("graphics\\Global.Map\\MissionFlag\\sprites.16a");
    this->mission_flg->ResetPalette(0x10, 4, 0);
    g_mousept.Update();
    this->yflag_spr = new CA16("graphics\\Global.Map\\YourFlag\\sprites.16a");
    this->yflag_spr->ResetPalette(0x10, 4, 0);
    g_mousept.Update();
    this->scroll1_bmp = new CBmp64("graphics\\Global.Map\\Scroll01.bmp");
    g_mousept.Update();
    this->scroll2_bmp = new CBmp64("graphics\\Global.Map\\Scroll02.bmp");
    g_mousept.Update();
    this->scroll3_bmp = new CBmp64("graphics\\Global.Map\\Scroll03.bmp");
    g_mousept.Update();
    this->scrollp1_bmp = new CBmp64("graphics\\Global.Map\\ScrollP1.bmp");
    g_mousept.Update();
    this->scrollp3_bmp = new CBmp64("graphics\\Global.Map\\ScrollP3.bmp");
    g_mousept.Update();
    this->scrollp2_bmp = new CBmp64("graphics\\Global.Map\\ScrollP2.bmp");
    g_mousept.Update();
}


// 470cd9 (client: 474a37)
void VisGlobalMap::FreeBitmaps() {
    if (this->gmap != nullptr) {
        delete this->gmap;
    }
    this->gmap = nullptr;
    if (this->hero_bmp != nullptr) {
        delete this->hero_bmp;
    }
    this->hero_bmp = nullptr;
    if (this->ballmap != nullptr) {
        delete this->ballmap;
    }
    this->ballmap = nullptr;
    if (this->flag1_spr != nullptr) {
        delete this->flag1_spr;
    }
    this->flag1_spr = nullptr;
    if (this->flag_spr != nullptr) {
        delete this->flag_spr;
    }
    this->flag_spr = nullptr;
    if (this->cross_spr != nullptr) {
        delete this->cross_spr;
    }
    this->cross_spr = nullptr;
    if (this->mission_flg != nullptr) {
        delete this->mission_flg;
    }
    this->mission_flg = nullptr;
    if (this->flg_on_map != nullptr) {
        delete this->flg_on_map;
    }
    this->flg_on_map = nullptr;
    if (this->yflag_spr != nullptr) {
        delete this->yflag_spr;
    }
    this->yflag_spr = nullptr;
    if (this->scroll1_bmp != nullptr) {
        delete this->scroll1_bmp;
    }
    this->scroll1_bmp = nullptr;
    if (this->scroll2_bmp != nullptr) {
        delete this->scroll2_bmp;
    }
    this->scroll2_bmp = nullptr;
    if (this->scroll3_bmp != nullptr) {
        delete this->scroll3_bmp;
    }
    this->scroll3_bmp = nullptr;
    if (this->scrollp1_bmp != nullptr) {
        delete this->scrollp1_bmp;
    }
    this->scrollp1_bmp = nullptr;
    if (this->scrollp3_bmp != nullptr) {
        delete this->scrollp3_bmp;
    }
    this->scrollp3_bmp = nullptr;
    if (this->scrollp2_bmp != nullptr) {
        delete this->scrollp2_bmp;
    }
    this->scrollp2_bmp = nullptr;
}


// 472820 (client: 47657e)
void VisGlobalMap::ComputeTravelRoute(int32_t fromX, int32_t fromY, int32_t toX, int32_t toY) {
    if (Point(fromX, fromY) != Point(toX, toY)) {
        int32_t from_node = 0;
        int32_t to_node = 0;
        for (int32_t i = 0; i < IntSize(this->graphNodePoints); i++) {
            Point& node = this->graphNodePoints[i];
            if (Point(fromX, fromY) != Point(node.x, node.y)) {
                if (Point(toX, toY) == Point(node.x, node.y)) {
                    to_node = i;
                }
            } else {
                from_node = i;
            }
        }
        this->routeNodeIndices.clear();
        this->routeNodeIndices.routeCost = 0;
        this->bestRouteCost = 2000000000;
        GlobalMapRouteArray* route = new GlobalMapRouteArray();
        route->push_back(static_cast<uint16_t>(from_node));
        this->SearchRoute(static_cast<uint16_t>(from_node), static_cast<uint16_t>(to_node), route);
        this->travelRoutePoints.clear();
        for (int32_t i = 1; i < IntSize(this->routeNodeIndices); i++) {
            uint16_t prev = this->routeNodeIndices[i - 1];
            uint16_t cur = this->routeNodeIndices[i];
            std::vector<Point>*** rows = static_cast<std::vector<Point>***>(this->routeAdjacencyMatrix);
            VecAppend(this->travelRoutePoints, *rows[prev][cur]);
        }
        delete route;
    } else {
        this->travelRoutePoints.clear();
        this->travelRoutePoints.push_back(Point(fromX, fromY));
        this->travelRoutePoints.push_back(Point(toX, toY));
    }
}


// 472dca (client: 476b1a)
void VisGlobalMap::OnMapClick() {
    const bool is_mp_campaign = (GetMainWindow()->sessionMode != SESSION_LOCAL_BATTLE);
    Point old_target = this->targetLocationPoint;
    Point mouse(g_mousept.GetX(), g_mousept.GetY());
    Point screen_pt = this->rect.TopLeft();
    mouse -= Size(screen_pt.x, screen_pt.y);
    int32_t best_dist = 0x7FFFFFFF;
    ScenarioLocation* best_loc = nullptr;
    for (ScenarioLocation* loc : *(ScenarioGetAvailableLocations())) {
        Point loc_pt = loc->GetRect().TopLeft();
        int32_t dist = (loc_pt.x - mouse.x) * (loc_pt.x - mouse.x)
            + (loc_pt.y - mouse.y) * (loc_pt.y - mouse.y);
        if (dist < best_dist) {
            best_dist = dist;
            this->targetLocationPoint = loc_pt;
            best_loc = loc;
        }
    }
    if (best_loc == nullptr) {
        this->targetLocationPoint = this->currentLocationPoint;
        this->travelRoutePoints.clear();
        if (is_mp_campaign) {
            this->hoveredLocationTitle = txt_patch.GetLineOrDefault(0xF4, "No missions unlocked");
            std::string hint = std::string(txt_patch.GetLineOrDefault(
                0xF5, "Visit the Inn to unlock missions. Press ESC or right-click to return.")) + "\r\n";
            this->hoveredLocationLines = g_font2->StringArrayForRect(
                Rect(0x46, 0x30, 0x186, 0xC8), hint.c_str());
        }
        return;
    }
    if (old_target != this->targetLocationPoint || this->travelRoutePoints.empty()) {
        this->ComputeTravelRoute(this->currentLocationPoint.x, this->currentLocationPoint.y,
            this->targetLocationPoint.x, this->targetLocationPoint.y);
    }
    MissionGetLocName(best_loc->GetKind(), best_loc->GetId(), &this->hoveredLocationTitle);
    while (!this->hoveredLocationTitle.empty() &&
           (this->hoveredLocationTitle.back() == '\r' || this->hoveredLocationTitle.back() == '\n')) {
        this->hoveredLocationTitle.pop_back();
    }
    std::string desc;
    MissionGetDescription(best_loc->GetKind(), best_loc->GetId(), &desc);
    if (desc.empty()) {
        this->hoveredLocationLines.clear();
    } else {
        this->hoveredLocationLines = g_font2->StringArrayForRect(Rect(0x46, 0x30, 0x186, 0xC8), desc.c_str());
    }
}


// 472d4b (client: 476a9b)
void VisGlobalMap::UpdateHoveredLocation(Point pos) {
    Point screen_pt = this->rect.TopLeft();
    pos -= Size(screen_pt.x, screen_pt.y);
    ApplyCursor(g_Cursors[CURSOR_SELECT]);
}


// 470504 (client: 474262)
void VisGlobalMap::LoadSamples() {
    this->FreeSamples();
    ReloadSfx(&this->snd_scrollup.sample, "SFX\\ScrollUp.wav");
    ReloadSfx(&this->snd_scrolldn.sample, "SFX\\ScrollDn.wav");
    ReloadSfx(&this->snd_point1.sample, "SFX\\Point1.wav");
    ReloadSfx(&this->snd_point2.sample, "SFX\\Point2.wav");
}


// 470571 (client: 4742cf)
void VisGlobalMap::FreeSamples() {
    FreeSfxSample(&this->snd_scrollup.sample);
    FreeSfxSample(&this->snd_scrolldn.sample);
    FreeSfxSample(&this->snd_point1.sample);
    FreeSfxSample(&this->snd_point2.sample);
}


// 472684 (client: 4763e2)
void VisGlobalMap::FinishTravel() {
    if (this->travelProgress != 0) {
        this->travelProgress = IntSize(this->travelRoutePoints) + 1;
        this->targetCrossAnimationFrame = this->cross_spr->GetFrameCount() + 1;
    }
}


// 472ada (client: 476832)
void VisGlobalMap::SearchRoute(uint16_t from, uint16_t to, GlobalMapRouteArray* route) {
    if (from == to) {
        if (route->routeCost < this->bestRouteCost) {
            this->bestRouteCost = route->routeCost;
            this->routeNodeIndices = *route;
        }
        return;
    }
    for (int32_t n = 0; n < IntSize(this->graphNodePoints); n++) {
        if (n == from) {
            continue;
        }
        bool contained = false;
        for (int32_t k = 0; k < IntSize(*route); k++) {
            if ((*route)[k] == (uint16_t)n) {
                contained = true;
                break;
            }
        }
        if (contained) {
            continue;
        }
        std::vector<Point>*** rows = static_cast<std::vector<Point>***>(this->routeAdjacencyMatrix);
        std::vector<Point>* segment = rows[from][n];
        if (segment == nullptr) {
            continue;
        }
        if (route->routeCost + IntSize(*segment) >= this->bestRouteCost) {
            continue;
        }
        GlobalMapRouteArray* new_route = new GlobalMapRouteArray();
        *new_route = *route;
        new_route->routeCost = route->routeCost;
        new_route->push_back(static_cast<uint16_t>(n));
        new_route->routeCost += IntSize(*segment);
        this->SearchRoute(static_cast<uint16_t>(n), to, new_route);
        delete new_route;
    }
}




