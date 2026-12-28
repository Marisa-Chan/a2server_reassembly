#include "core/win_ui_compat.h"
#include "smacker_player.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include "core/time_util.h"

#include "gfx.h"
#include "gfx_presenter.h"
#include "gfx_terrain_gl3.h"
#include "game_app.h"
#include "main_window.h"
#include "resource.h"
#include "sound.h"

// 4c6e49 (client: 4cb7e9)
SmackerPlayer::SmackerPlayer() {
    memset(this->fade_palette, 0, sizeof(this->fade_palette));
}

// 4c6f60 (client: 4cb900)
SmackerPlayer::~SmackerPlayer() {
    this->hwnd = nullptr;
    this->Stop();
    delete[] this->fades;
    delete[] this->pans;
    this->fades = nullptr;
    this->pans = nullptr;
    this->fade_count = 0;
    this->pan_count = 0;
}

// 497510 (client: 49abf0)
void SmackerPlayer::SetHwnd(HWND hwnd) {
    // 497510. Only fed to the RAD SDK (palette focus bookkeeping); the
    // libsmacker renderer does not use it.
    this->hwnd = hwnd;
}

// 4974e0 (client: 49abc0)
void SmackerPlayer::SetPos(int32_t x, int32_t y) {
    this->pos_x = x;
    this->pos_y = y;
}

// 4c779d (client: 4cc13c)
void SmackerPlayer::SetPaneSize(int32_t r, int32_t b) {
    // 4c779d (writes the right/bottom borders)
    this->pane_r = r;
    this->pane_b = b;
}

// 4c775a (client: 4cc0f9)
void SmackerPlayer::GetVideoSize(int32_t* w, int32_t* h) const {
    if (this->video == nullptr) {
        *w = 0;
        *h = 0;
    } else {
        *w = this->video_w;
        *h = this->video_h;
    }
}

// 4c77c2 (client: 4cc161) - (+ 4c733e)
bool SmackerPlayer::Open(const char* path, int32_t pane_w, int32_t pane_h) {
    // 4c77c2 (+ 4c733e): read the per-video .cfg, open the smk, set the pane.
    this->Stop();

    int32_t startx = 0;
    int32_t starty = 0;

    // The config sits next to the video as a .reg sibling (the archive holds
    // e.g. "video\teleport\01.smk" and "video\teleport\01.reg"): everything
    // after the last '.' of the path is replaced by ".reg" (retail:
    // ReverseFind('.') + Left + ".reg" - bytes 634278 in a2serv6.exe).
    char cfg_path[268];
    strncpy(cfg_path, path, sizeof(cfg_path) - 8);
    cfg_path[sizeof(cfg_path) - 8] = 0;
    char* pdot = strrchr(cfg_path, '.');
    if (pdot != nullptr) {
        strcpy(pdot, ".reg");
    } else {
        strcat(cfg_path, ".reg");
    }

    // Retail shipped the .reg on the CD and let a missing one throw straight
    // out of the player (aborting the whole video sequence). Without a CD we
    // just fall back to the defaults (startx/starty 0, no fadings, no
    // panaramings).
    try {
        RegFile cfg(cfg_path);
        startx = cfg.GetInt("Common", "startx", 0);
        starty = cfg.GetInt("Common", "starty", 0);

        int32_t n_fadings = cfg.GetInt("Common", "nFadings", 0);
        delete[] this->fades;
        this->fades = nullptr;
        this->fade_count = 0;
        this->fade_cur = 0;
        if (n_fadings > 0) {
            this->fades = new Fading[n_fadings];
            this->fade_count = n_fadings;
            for (int32_t i = 0; i < n_fadings; i++) {
                char section[32];
                sprintf(section, "Fading%d", i + 1);
                this->fades[i].startframe = cfg.GetInt(section, "startframe", 0);
                this->fades[i].endframe = cfg.GetInt(section, "endframe", 0);
                this->fades[i].startfade = (float)cfg.GetDouble(section, "startfade", 0.0);
                this->fades[i].endfade = (float)cfg.GetDouble(section, "endfade", 0.0);
            }
        }

        int32_t n_pans = cfg.GetInt("Common", "nPanaramings", 0);
        delete[] this->pans;
        this->pans = nullptr;
        this->pan_count = 0;
        this->pan_cur = 0;
        if (n_pans > 0) {
            this->pans = new Panaraming[n_pans];
            this->pan_count = n_pans;
            for (int32_t i = 0; i < n_pans; i++) {
                char section[32];
                sprintf(section, "Panaraming%d", i + 1);
                this->pans[i].startframe = cfg.GetInt(section, "startframe", 0);
                this->pans[i].endframe = cfg.GetInt(section, "endframe", 0);
                this->pans[i].stepx = cfg.GetInt(section, "stepx", 0);
                this->pans[i].stepy = cfg.GetInt(section, "stepy", 0);
            }
        }
    } catch (...) {
        // no cfg (or unreadable) - keep the defaults
    }

    // Retail opened the .smk through ResArchiveFile (which resolves the virtual
    // "video\..." path against the mounted .res archives) and passed the
    // handle to SmackOpen; we read the same bytes and decode from memory.
    ResArchiveFile file;
    if (file.Open(path, BinaryFile::kRead, nullptr) == 0) {
        return false;
    }

    const uint32_t size = (uint32_t)file.GetLength();
    this->video_data = new uint8_t[size];
    if (size != 0) {
        file.Read(this->video_data, size);
    }
    file.Close();

    this->video_data_size = size;
    this->video = smk_open_memory(this->video_data, size);
    if (this->video == nullptr) {
        this->Close();
        return false;
    }

    // Retail passed SMACKTRACKS (0xff000) to SmackOpen - every audio track
    // decoded and played through DirectSound. The A2 videos carry track 0;
    // libsmacker only decodes it (no playback), so the chunks are streamed
    // into our own DirectSound buffer below. Enabling must happen before
    // smk_first, which renders (and decodes) the first frame.
    unsigned char track_mask = 0;
    unsigned char channels[7] = {0};
    unsigned char bitdepth[7] = {0};
    unsigned long audio_rate[7] = {0};
    smk_info_audio(this->video, &track_mask, channels, bitdepth, audio_rate);
    if ((track_mask & SMK_AUDIO_TRACK_0) != 0) {
        smk_enable_audio(this->video, 0, 1);
        this->CreateAudioBuffer(channels[0], bitdepth[0], audio_rate[0]);
    }

    if (smk_enable_video(this->video, 1) < 0 || smk_first(this->video) < 0) {
        this->Close();
        return false;
    }

    unsigned long w = 0;
    unsigned long h = 0;
    unsigned long frames = 0;
    double usf = 0.0;
    smk_info_video(this->video, &w, &h, nullptr);
    smk_info_all(this->video, nullptr, &frames, &usf);
    this->video_w = (int32_t)w;
    this->video_h = (int32_t)h;
    this->frame_count = (uint32_t)frames;
    this->usf = usf;
    this->next_frame_ms = (double)GetTicksMs();

    // 4cbdd0: a video at most half the pane in either dimension uses SMACKBLIT2X
    // (halved source pane + halved dest position, doubled back by RenderFrame).
    this->pane_r = pane_w;
    this->pane_b = pane_h;
    if ((uint32_t)(this->video_w * 2) <= (uint32_t)this->pane_r || (uint32_t)(this->video_h * 2) <= (uint32_t)this->pane_b) {
        this->pane_r >>= 1;
        this->pane_b >>= 1;
        this->pos_x /= 2;
        this->pos_y /= 2;
        this->half_mode = true;
    }

    // CPane::SetBorders(4c7fd0) - startx/starty from the cfg become the
    // left/top borders (retail overwrites l/t after the halving above).
    this->pane_l = startx;
    this->pane_t = starty;

    return true;
}

void SmackerPlayer::CreateAudioBuffer(uint8_t channels, uint8_t bitdepth, uint32_t rate) {
    const SDL_AudioDeviceID dev = GetSdlAudioDevice();
    if (dev == 0 || channels == 0 || rate == 0) {
        return;
    }

    if (bitdepth != 8 && bitdepth != 16) {
        return;
    }

    SDL_AudioSpec in_spec{};
    in_spec.format = (bitdepth == 8) ? SDL_AUDIO_U8 : SDL_AUDIO_S16;
    in_spec.channels = channels;
    in_spec.freq = static_cast<int>(rate);

    SDL_AudioStream* stream = SDL_CreateAudioStream(&in_spec, nullptr);
    if (stream == nullptr) {
        return;
    }
    if (!SDL_BindAudioStream(dev, stream)) {
        SDL_DestroyAudioStream(stream);
        return;
    }
    this->audio_stream = stream;
}

void SmackerPlayer::WriteAudioChunk(const uint8_t* data, uint32_t size) {
    if (this->audio_stream == nullptr || data == nullptr || size == 0) {
        return;
    }
    SDL_PutAudioStreamData(this->audio_stream, data, static_cast<int>(size));
}

// 4c7556 (client: 4cbef5) - (+ the wrapper free of 4c6db3, done in Stop/dtor)
void SmackerPlayer::Close() {
    // 4c7556 (SmackClose + SmackSoundOnOff(smk, 0))
    if (this->audio_stream != nullptr) {
        SDL_DestroyAudioStream(this->audio_stream);
        this->audio_stream = nullptr;
    }

    if (this->video != nullptr) {
        smk_close(this->video);
        this->video = nullptr;
    }

    delete[] this->video_data;
    this->video_data = nullptr;
    this->video_data_size = 0;
    this->palette_initialized = false;

    // GPU video overlay: smk_get_video() data is dangling once the video is
    // closed, so invalidate the descriptor the rawgl3 presenter reads.
    g_gpu_video_overlay.valid = false;
    g_gpu_video_overlay.frame = nullptr;
    g_gpu_video_overlay.pal16 = nullptr;

    if (this->half_mode) {
        this->pane_l <<= 1;
        this->pane_t <<= 1;
        this->pane_r <<= 1;
        this->pane_b <<= 1;
        this->pos_x *= 2;
        this->pos_y *= 2;
        this->half_mode = false;
    }
}

// 4c7d14 (client: 4cc6b3)
void SmackerPlayer::Stop() {
    // 4c7d14 = close (4c7556) + drop the DirectDraw surface wrapper (4c6db3,
    // a no-op for libsmacker - we render through the shared backbuffer).
    this->Close();
}

// 4c70a1 (client: 4cba41) - SmackDoFrame + SmackBlitSetPalette + SmackBlit + unlock/present
void SmackerPlayer::RenderFrame() {
    // 4c70a1: while a fading is active, scale the frame palette by the fade
    // factor (factor accumulates per frame, char-truncated like the binary's
    // __ftol + char store).
    const uint8_t* raw_pal = smk_get_palette(this->video);
    const bool raw_changed = !this->palette_initialized || memcmp(this->prev_raw_palette, raw_pal, 768) != 0;
    if (raw_changed) {
        memcpy(this->prev_raw_palette, raw_pal, 768);
    }

    if (this->fade_active) {
        this->fade_factor += this->fade_step;
        for (int32_t i = 0; i < 768; i++) {
            this->fade_palette[i] = (uint8_t)(int32_t)(raw_pal[i] * this->fade_factor);
        }
        this->fade_remaining--;
        if (this->fade_remaining == 0) {
            this->fade_active = false;
        }
        for (int32_t i = 0; i < 256; i++) {
            this->active_pal16[i] = (uint16_t)GetColorRGB(this->fade_palette[i * 3], this->fade_palette[i * 3 + 1], this->fade_palette[i * 3 + 2]);
        }
        this->palette_initialized = true;
    } else if (raw_changed) {
        for (int32_t i = 0; i < 256; i++) {
            this->active_pal16[i] = (uint16_t)GetColorRGB(raw_pal[i * 3], raw_pal[i * 3 + 1], raw_pal[i * 3 + 2]);
        }
        this->palette_initialized = true;
    }

    const uint8_t* frame = smk_get_video(this->video);
    if (frame == nullptr || this->video_w <= 0 || this->video_h <= 0) {
        return;
    }

    const int32_t scale = this->half_mode ? 2 : 1;
    const int32_t dest_x = this->pos_x * scale;
    const int32_t dest_y = this->pos_y * scale;
    const int32_t dest_w = this->pane_r * scale;
    const int32_t dest_h = this->pane_b * scale;

    int32_t x0 = dest_x;
    int32_t y0 = dest_y;
    int32_t x1 = dest_x + dest_w;
    int32_t y1 = dest_y + dest_h;

    if (x0 < g_ScreenSize.left) {
        x0 = g_ScreenSize.left;
    }
    if (y0 < g_ScreenSize.top) {
        y0 = g_ScreenSize.top;
    }
    if (x1 > g_ScreenSize.right) {
        x1 = g_ScreenSize.right;
    }
    if (y1 > g_ScreenSize.bottom) {
        y1 = g_ScreenSize.bottom;
    }

    if (x1 <= x0 || y1 <= y0) {
        return;
    }

    const int32_t dw = x1 - x0;
    const int32_t dh = y1 - y0;

    // rawgl3: GPU-ветка. Кадр видео становится верхним непрозрачным оверлеем
    // (индексы R8 + палитра 256x1, поиск цвета в фрагментном шейдере) — CPU
    // пиксельный цикл не выполняется. Дескриптор потребляется синхронно в
    // OpenGL3Presenter::Present и инвалидируется в Close().
    if (!GfxUsesComposeBuffer()) {
        g_gpu_video_overlay.frame = frame;
        g_gpu_video_overlay.frame_w = this->video_w;
        g_gpu_video_overlay.frame_h = this->video_h;
        g_gpu_video_overlay.pal16 = this->active_pal16;
        g_gpu_video_overlay.rect_x = x0;
        g_gpu_video_overlay.rect_y = y0;
        g_gpu_video_overlay.rect_w = dw;
        g_gpu_video_overlay.rect_h = dh;
        g_gpu_video_overlay.dest_x = dest_x;
        g_gpu_video_overlay.dest_y = dest_y;
        g_gpu_video_overlay.src_x = this->pane_l;
        g_gpu_video_overlay.src_y = this->pane_t;
        g_gpu_video_overlay.scale = scale;
        g_gpu_video_overlay.valid = true;
        FlushScreen();
        PresentFrameIfDirty(true);
        return;
    }

    LockBackSurface();
    if (g_selDrawBitmap.lpSurface != nullptr) {
        // Retail calls SmackBlit(dest=(pos_x,pos_y), src=(pane_l,pane_t,pane_r,pane_b)),
        // doubling dest origin and size when SMACKBLIT2X (half_mode) is active.
        uint8_t* surf = (uint8_t*)g_selDrawBitmap.lpSurface;
        const int32_t pitch = g_selDrawBitmap.lPitch;

        for (int32_t dy = 0; dy < dh; dy++) {
            int32_t sy = this->pane_t + (y0 + dy - dest_y) / scale;
            if (sy < 0) {
                sy = 0;
            } else if (sy >= this->video_h) {
                sy = this->video_h - 1;
            }
            const uint8_t* src = frame + sy * this->video_w;
            uint16_t* dst = (uint16_t*)(surf + (y0 + dy) * pitch + x0 * 2);
            for (int32_t dx = 0; dx < dw; dx++) {
                int32_t sx = this->pane_l + (x0 + dx - dest_x) / scale;
                if (sx < 0) {
                    sx = 0;
                } else if (sx >= this->video_w) {
                    sx = this->video_w - 1;
                }
                dst[dx] = this->active_pal16[src[sx]];
            }
        }
    }
    UnlockBackSurface();
    FlushScreen();
    PresentFrameIfDirty(true);
}

// 4c716a (client: 4cbb0a) - (obj, 1)
bool SmackerPlayer::DoFrame() {
    // 4c716a(obj, 1): block until the frame is due, apply triggers, render,
    // advance. Returns false after the last frame has been rendered.
    if (this->video == nullptr) {
        return false;
    }

    // 4c714d: wait out the frame time
    while ((double)GetTicksMs() < this->next_frame_ms) {
        SleepMs(1);
    }

    unsigned long cur = 0;
    unsigned long frames = 0;
    double usf = 0.0;
    smk_info_all(this->video, &cur, &frames, &usf);

    // 4c7d32: a fading starting on this frame
    if (this->fade_cur < this->fade_count && this->fades[this->fade_cur].startframe == (int32_t)cur) {
        const int32_t duration = this->fades[this->fade_cur].endframe - this->fades[this->fade_cur].startframe;
        this->fade_remaining = duration;
        this->fade_factor = this->fades[this->fade_cur].startfade;
        this->fade_step = (this->fades[this->fade_cur].endfade - this->fade_factor) / (float)duration;
        this->fade_active = true;
        this->fade_cur++;
    }

    // 4c7de9: a panaraming starting/ending on this frame
    if (this->pan_cur < this->pan_count) {
        if (this->pans[this->pan_cur].startframe == (int32_t)cur) {
            this->pan_stepx = this->pans[this->pan_cur].stepx;
            this->pan_stepy = this->pans[this->pan_cur].stepy;
        } else if (this->pans[this->pan_cur].endframe == (int32_t)cur) {
            this->pan_stepx = 0;
            this->pan_stepy = 0;
            this->pan_cur++;
        }
    }

    this->RenderFrame();

    // The audio chunk belongs to the current frame and is only valid until
    // smk_next advances, so append it right after rendering.
    if (this->audio_stream != nullptr) {
        const unsigned char* chunk = smk_get_audio(this->video, 0);
        unsigned long chunk_size = smk_get_audio_size(this->video, 0);
        this->WriteAudioChunk(chunk, chunk_size);
    }

    // SmackDoFrame drew frame `cur`; done once it was the last one
    if (cur == frames - 1) {
        return false;
    }

    if (smk_next(this->video) < 0) {
        return false;
    }

    // 4c7ea8: slide the pane while a panaraming is active
    this->pane_l += this->pan_stepx;
    this->pane_t += this->pan_stepy;
    this->next_frame_ms += usf / 1000.0;
    return true;
}

// 49229c (client: 496ae7)
int32_t PlaySmackerVideo(HWND hwnd, const char* path) {
    // 49229c (client: 496ae7, line-identical)
    SmackerPlayer player;
    player.SetHwnd(hwnd);
    player.SetPos(vis_scr_rect.left, vis_scr_rect.top + 0x3c);
    if (player.Open(path, 0x280, 0x168)) {
        int32_t w = 0;
        int32_t h = 0;
        player.GetVideoSize(&w, &h);
        if (h == 0x1e0) {
            // 480-line video: native size at the top of the screen
            player.SetPos(vis_scr_rect.left, vis_scr_rect.top);
            player.SetPaneSize(w, h);
        }

        for (;;) {
            for (;;) {
                bool interrupted = false;
                PumpEventResult res = PumpOneAppEvent(nullptr, /*dispatch_interrupt=*/false, &interrupted);
                if (res == PumpEventResult::kQuit || interrupted) {
                    player.Stop();
                    return 0;
                }
                if (res == PumpEventResult::kNone) {
                    break;
                }
            }

            if (!player.DoFrame()) {
                break;
            }
        }
    }

    player.Stop();
    return 1;
}
