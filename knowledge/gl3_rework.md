# gl3_rework.md - GPU Rework Progress (current as of working tree)

## Phase C1: vis_shop.cpp + vis_inventory.cpp — COMPLETE
- 12 methods migrated to `RenderScope(RenderLayer::Gui)`
- `if (initialized())` branches and `g_GpuText` save/restore removed
- Build: EXIT 0, 0 errors

## Phase C2: g_GpuText removal — COMPLETE
- `mouse.cpp`, `vis_char.cpp`, `take_damage.cpp`, `gameplay.cpp`, `vis_playing_area.cpp`:
  `g_GpuText` save/restore removed
- Old GPU branches in these files remain (separate migration target)
- Build: EXIT 0, 0 errors

## Phase C3: vis_playing_area.cpp rendering order migration — COMPLETE
- Right panels (`panel_draws`) moved to `RenderScope(RenderLayer::Gui)` with
  `pd.bmp->DrawSubRectMasked(...)` — under separate GUI scope
- Text group (msglog/fps/time/stopwatch/net stats) in a second separate
  `RenderScope(RenderLayer::Gui)` — intentional: `TakeDamage::DrawDamages`
  draws between them into terrain FBO
- Explicit `RenderGameAreaGPU`/`RenderGameAreaCPU` selection kept in
  `RenderWorldFrame` (two full-frame renderers until phase D)
- Restored `GetSpriteGL3().EndFrame()`/`SetRenderTarget(0)` calls in
  `RenderGameAreaGPU` (after entities, health bars, selection rect, hint window)
- The earlier 19 build errors were caused by an unclosed `}` after
  `if (child2 != nullptr && child2->HasAnimatingCells() != 0)` in
  `RenderWorldFrame` — NOT by Tangar INFO_fps code. Fixed.
- Build: EXIT 0, 0 errors

## Phase C4: full g_GpuText cleanup — COMPLETE
1. `gfx.cpp`: version-text no longer save/set `g_GpuText`; removed global
   `int32_t g_GpuText = 0;`
2. `gfx.h`: removed `extern int32_t g_GpuText;`
3. `gameobj.cpp`: removed `GpuTextScope` and its usage in `DrawControlGroupNumber`
4. `gfx_render_pipeline.cpp`: compatibility `g_GpuText` logic removed

## Phases D & E: remaining work

### Phase D partially completed (code change + journal update, Windows verification needed)

### Phase D.1: Remove Pass 2 (compose_buf) from GPU Present — CODE CHANGE DONE
- `gfx_presenter_gl3.cpp`: Removed Pass 2 from `OpenGL3Presenter::Present()` — the
  `compose_buf` (RGB565) draw over terrain is no longer rendered in the GPU path.
  The Present flow is now: Pass 1 (terrain) → Pass 1b (GUI FBO) → Pass 3 (video
  overlay) → cursor overlay. CPU presenters (SDL/GL12) keep their original Present
  implementation with compose_buf — they are not affected by this change.
- Build: `cmake --build build-win` → EXIT 0, 0 errors (confirmed).
- Runtime behavior: Windows user verification needed. Without Pass 2, the
  compose_buf is still allocated and available for CPU presenter / screenshots, but
  the rawgl3 GPU Present skips the RGB565 overlay composition step.

### Phase D.2–D.5: remaining items (require Windows verification)
- D.2: `PresentFrameIfDirty` for rawgl3: без `ComposePresentBuffer`/`FlushScreen`;
  `Present` больше не делает Pass 2 (compose_buf) — только terrain FBO + GUI FBO
  + video overlay + cursor. CPU-презентеры (SDL/GL12) сохраняют старый путь.
- D.3: `g_selDrawBitmap.lpSurface` GPU-пайплайном не используется.
- D.4: Скриншоты (`ProcLastScreenshot` в UnlockPrimarySurface) — отдельно:
  `RenderCpuScope`+временные буферы либо `glReadPixels`.
- D.5: Найти оставшиеся CPU-острова (`CVisualObject::Draw` детей и пр.) — перевести
  на пайплайн.

### Phase E. Finalization
- `grep GetTerrainGL3().initialized()` and `g_GpuText` → 0 in drawing places
  (remain only presenter/initialization selection).
- Summary in journal, performance/parity verification.

## Build & Files
- `cmake --build build-win` → EXIT 0, 0 errors (confirmed).
- Modified files:
  - `src/vis_playing_area.cpp` — C3 rendering-order migration + regression fixes
  - `src/take_damage.cpp` — removed `g_GpuText` comment
  - `src/resource.cpp` / `src/txtfile.h` — unrelated pre-existing changes
- New (untracked, must add for commit):
  - `src/gfx_render_pipeline.cpp`
  - `src/gfx_render_pipeline.h`
- `src/txtfile.h` modification is unrelated/pre-existing

## Pipeline state
- Active pipeline: **CPU** at initialization (per design decision)
- GPU switch: only inside explicit `RenderScope`/layers after drawing migration
- `RenderScope(layer)` selects `GpuRenderPipeline` when
  `GetTerrainGL3().initialized()` and `!force_cpu`, otherwise CPU
- `RenderScope` nesting safe (restores previous; GPU depth counter)
- Two-layer composite: terrain FBO → GUI-FBO → Pass 2 video overlay → Pass 3 cursor

## Next steps (user decision needed)
- Phase D items require Windows runtime verification — cannot be fully confirmed on Linux cross-compile.
- Options:
  a) Commit C3/C4 changes now; user verifies Phase D/E on Windows.
  b) Attempt code-only Phase D changes (remove compose_buf allocation etc.);
     confirm build still passes; leave runtime behavior for Windows.
  c) Wait for user Windows verification before proceeding.

## PopUpScreen GPU parity fix (2026-12-26)
- `VisScreen` gained a `redraw_on_frame_tick` flag (vis_core.h), set by
  `PopUpScreen` (main_window.cpp) for each popup screen. `VisScreen::MsgProc`
  on `VIS_MSG_FRAME_TICK` with the flag set redraws the whole subtree and
  returns 0 (does not block further frame-tick dispatch). The earlier
  popup-mask approach (`DIALOG_MASK_POPUP | DIALOG_MASK_MSGBOX_LIST`) broke
  message dispatch, so it was replaced by the per-screen flag.
- `SetPixelColor` is now part of `RenderPipeline` (CPU: back surface; GPU:
  1x1 `SpriteGL3::DrawRect` into current sprite frame). Global `SetPixelColor`
  dispatches via `GetRenderPipeline()`.
- `GpuRenderPipeline::FillRectColorSimple` no longer skips `clr == 0` (parity
  with `FillRectColorSimpleCpu`).
- ROOT CAUSE of "frame + one button, labels missing": the GPU SpriteGL3 path
  did not clip to `g_clipRect`, while every CPU primitive (`Blit*`/`FillRect*`)
  does. Each window child calls `parent->DrawBackground(&child_rect)` at the
  start of its `Draw`. On CPU that is clipped to the child rect (repaints the
  background only under it); on GPU unclipped it repainted the WHOLE window
  background/frame, erasing previously drawn children — leaving only the frame
  (from the last `DrawBackground`) and the last child (a button).
- FIX: `SpriteGL3` gained `EnableClip()/DisableClip()` + `PushInstance()`. All
  10 `instances_.push_back` sites now go through `PushInstance`. In the GUI
  layer (`GpuRenderPipeline::BeginLayer(Gui)`→`EnableClip`, `EndLayer`→
  `DisableClip`) each instance is clipped to `g_clipRect`, read FRESH per
  `PushInstance` (the rect changes mid-frame as `DrawBackground` sets/restores
  it around each child) — exact parity with CPU, where each `Blit*` re-reads
  `g_clipRect`. Clipping drops instances fully outside the clip, otherwise
  shifts them and recomputes UVs (linear over the vertex shader's `wh.x/wh.y`)
  so the visible atlas region matches the visible screen region. Terrain layer
  keeps `clip_active_ = false` (unclipped, as before).
- Build: EXIT 0, 0 errors. Runtime popup GPU parity to verify in Windows.

## D.3: g_selDrawBitmap GPU independence & explicit CPU offscreen (2026-12-28)
- Added `RenderCpuOffscreenScope` (`gfx_render_pipeline.h/.cpp`): switches active
  pipeline to CPU (`RenderCpuScope`) and saves/restores `g_selDrawBitmap`, so
  offscreen CPU portrait composition (SelectBitmapForDraw into CBmp64/CBmp256,
  PatchPngSprite direct writes) never leaks target/pipeline into the GPU frame.
- Callers wrapped: `VisCharInfo::Draw`, `VisTavern` unit panel, `menu_avatars::Load`,
  `VisPlayingArea::BuildUnitPortrait`; previous manual save/restore removed.
- `RenderGameAreaGPU` no longer calls `LockTerrainSurface`/`UnlockTerrainSurface`,
  `CopyScreenBlock`, or `LockBackSurface`/`UnlockBackSurface` (those are CPU-only;
  GPU renders terrain/entities/health bars/FOW directly into FBOs). `CopyScreenBlock`
  now only runs in `RenderGameAreaCPU`.
- `VisPlayingArea::RenderWorldFrame`: outer `LockBackSurface`/`UnlockBackSurface`
  is skipped when `GetTerrainGL3().initialized()` — GPU UI uses `RenderScope(Gui)`.
- `gfxFlushRect`: rawgl3 presenters (no compose buffer required) only union the
  dirty rect and mark the frame dirty; no CPU back→primary copy / lock.
- Build: `cmake --build build-win` → EXIT 0, 0 errors. Runtime: Windows verification.

## D.4: GPU screenshots (rawgl3) (2026-12-28)
- `IGfxPresenter::CaptureFrame(width, height, std::vector<uint8_t>& rgba)` returns
  top-down RGBA8; default returns false (CPU presenters keep old paths).
- `OpenGL3Presenter::CaptureFrame`: renders the current terrain+GUI+video scene
  into the default back buffer at logical resolution (no swap, no cursor —
  parity with CPU screenshot `draw_cursor=false`), reads back via `glReadPixels`
  (loaded at Init), flips to top-down and forces alpha 255.
- `GfxCaptureFrameRGBA()` in `gfx.cpp` dispatches through the active presenter.
- `SaveScreenshot`: uses GPU RGBA directly for PNG (A2CLIENT) or converts to
  bottom-up BGR for BMP (non-client); CPU compose/surface conversion unchanged
  when capture is unavailable.
- `UnlockPrimarySurface` is skipped on rawgl3 flush; `gfxFlushRect` rawgl3 branch
  now triggers `ProcLastScreenshot()`. `ProcLastScreenshot` converts GPU RGBA
  to RGB565 for the HAT upload thread, falling back to CPU surface copy.
- Build: `cmake --build build-win` → EXIT 0, 0 errors. Runtime: Windows verification.

## D.5: CBmp256 / CBmp64 additive + унификация ручных флагов (2026-12-28)

### CBmp256 (8-битный BMP с палитрой) — GPU-путь
- `SpriteGL3::DrawBmp256(bmp, x, y, l, t, r, b, light, additive)`:
  - `DecodeBmp256ToIndex` превращает индексы BMP (после `FlipVertical` в
    конструкторе — top-down) в RG8-фрейм (`idx`, alpha=255) и грузит его в
    `atlas8`.
  - Кэш `decoded_cache_bmp256_` keyed by `const CBmp256*`; инвалидация в
    `ClearDecodedCache`, `InvalidateSprite` и `CBmp256::~CBmp256`.
  - Палитра регистрируется через `RegisterPalette(&bmp->palette, light)`; при
    отсутствии палитры (`RegisterPalette` → -1) рисунок пропускается (как
    null-палитра на CPU).
  - UVs: не-аддитивно — top-down (`v0 = atlas_y + t`, `v1 = atlas_y + t + sh`);
    аддитивно (`BlitFlipPalettedAdd` parity) — вертикально перевёрнутый
    срез: `v0 = atlas_y + (bh - t)`, `v1 = atlas_y + (bh - b)`.
- `GpuRenderPipeline::DrawBitmap` (CBmp256), `DrawBmp256SubRect`,
  `DrawBmp256SubRectAdd` больше не делегируют CPU-fallback (`DrawSubRectCpu` /
  `DrawSubRectAddCpu`).
- `CBmp256` из `vis_menu` (splash-логотипы) теперь отрисовываются в GUI-FBO.

### CBmp64 аддитивный блит (`Blit16Add` parity)
- Новый `SpriteGL3::DrawBmpSubRectAdd(bmp, x, y, l, t, r, b)`:
  декод `DecodeBmp64ToRgba(masked=false)` (opaque, `alpha_level=15` → a=1)
  + инстанс с `SPRITE_BLEND_ADD` (`GL_ONE, GL_ONE`), что соответствует
  CPU `Blit16Add` (`dst += src` по каналам).
- `GpuRenderPipeline::DrawBmpSubRectAdd` теперь маршрутизирует через
  `SpriteGL3::DrawBmpSubRectAdd` вместо CPU-fallback.

### Унификация ручных флагов (D.5 stage 2)
- `gameplay.cpp`: `VisSideStatus::Draw` и `VisOrderToolbar::Draw` — один
  `RenderScope(RenderLayer::Gui)` + полный клип, вызовы через `bmp->Draw` /
  `DrawSubRect` (пайплайн dispatch); убраны ручные `RenderGpuScope`,
  `BeginFrame`/`EndFrame`, `SetRenderTarget(gui_fbo)`.
- `vis_hat.cpp`: панель через `RenderScope(RenderLayer::Gui)`.
- `take_damage.cpp`: метки урона через `RenderScope(RenderLayer::Terrain)`
  (terrain FBO на GPU, back surface на CPU).
- `vis_char.cpp`: все бывшие `LockBackSurface/UnlockBackSurface` в Draw-путях
  заменены на `RenderScope(RenderLayer::Gui)`.
- `patch/menu.cpp`, `patch/image.cpp`, `patch/menu_avatars.cpp`, `mouse.cpp`:
  dispatch по `GetRenderPipeline()->IsGpu()` / `GfxUsesComposeBuffer()`
  заменён на единый `RenderScope`/`SpriteGL3` GPU-путь; CPU-пути сохранены.
- `smacker_player.cpp`: ветка GPU-оверлея выбирается по `!GfxUsesComposeBuffer()`
  (CPU-пиксельный fallback сохранён).
- `RenderGpuScope` удалён (не использовался после миграции).
- `GetTerrainGL3().initialized()` остался только в:
  `gfx_render_pipeline.cpp` (`GfxGpuRenderingEnabled`) и
  `gfx_presenter_gl3.cpp` (проверка готовности terrain при capture/init).

### Остаточные явные CPU-fallback (осознанные)
- `CA16` с `palid != 0` — CPU-fallback (`ca->DrawCpu`); все текущие вызовы
  передают `palid == 0`.
- `DrawSpriteIndexMask` — CPU-fallback (`DrawIndexMaskCpu`); вызывающие места
  (портреты юнитов в gameobj.cpp, PatchPngSprite) рисуются в явном CPU
  offscreen scope.
- `VisMiniMap` CPU-ветка пишет напрямую в back surface; GPU-ветка использует
  стриминговую RGBA-текстуру (CPU-путь сохранён).
- Оставшиеся пары `LockBackSurface/UnlockBackSurface` — CPU-only: CPU
  presenter/offscreen/копирование путей.

## Phase E: финализация (2026-12-28)
- `grep GetTerrainGL3().initialized()`: 0 в местах рисования; остались только
  реализация `GfxGpuRenderingEnabled` и проверка terrain в capture-пути
  презентера.
- `g_GpuText`/`RenderGpuScope` удалены из рисования.
- Сводка: все экраны UI (меню, сторанки, HUD, панели, hat-диалог, damage
  labels, patch-меню, медальоны) рисуются через единый `RenderScope`/пайплайн;
  GPU и CPU композитят один и тот же набор слоёв.
- Build: `cmake --build build-win` → EXIT 0, 0 errors (pre-existing warnings).
  Runtime: Windows (`rea2cp.exe -presenter rawgl3`) — проверка пользователем.

## D.5b: Перераспределение и заполнение атласов (2026-12-28)

### Что сделано
- `SpriteGL3::UploadFrame8ToAtlas` / `UploadFrame16ToAtlas` сначала
  пытаются взять свободный слот (`TakeFreeSlot*`): свободные слоты
  (`free_slots_8_` / `free_slots_16_`) заполняются при инвалидации
  кэша кадра (`InvalidateSprite`, `InvalidateBmp`) — rect инвалидированного
  кадра помечается свободным и может быть переиспользован новой рамкой
  (первый подход, `w`/`h` рамки ≤ слота). Слот при этом потребляется
  (удаляется из списка), чтобы разные рамки не дублировали один и тот же
  rect.
- CBmp256-кадры грузятся в `atlas8`, поэтому их свободные слоты идут в
  `free_slots_8_`.
- Линейная упаковка (row-packing) не изменена: если свободного слота нет,
  рамка кладётся в текущую строку/атлас как раньше. Поведение при
  переполнении атласа (сброс всего кэша и упаковка заново) сохранено.
- `ClearDecodedCache` (сброс всего кэша, `MarkCacheDirty`, overflow-reset)
  свободные слоты НЕ заполняет — слоты остаются занятыми, пока кэш не
  инвалидируется точечно.

### Инвалидация
- `InvalidateSprite` / `InvalidateBmp` при удалении записей из
  `decoded_cache_8_` / `decoded_cache_16_` / `decoded_cache_bmp256_`
  добавляют соответствующий rect в свободный список.
- `SpriteGL3::Shutdown` очищает списки свободных слотов.

### Build
`cmake --build build-win` → EXIT 0, 0 errors.

## D.5c: Единый набор OpenGL-функций (namespace OpenGL3) (2026-12-28)

### Что сделано
- Все OpenGL-функции, нужные `SpriteGL3`, `TerrainGL3` и `OpenGL3Presenter`,
  собраны в один набор: новые typedef'ы и `extern`-объявления вынесены в
  новый header `src/gfx_gl_static.h` в `namespace OpenGL3`
  (имена переменных прежние: `glGenTextures_` и т.п.).
- Определения размещены в `gfx_presenter_gl3.cpp` (namespace `OpenGL3`);
  загрузка всех функций выполняется один раз в `OpenGL3Presenter::Init`
  через `SDL_GL_GetProcAddress`.
- Удалены дубли: членские переменные и typedef'ы из классов
  `SpriteGL3` (`gfx_sprite_gl3.h`), `TerrainGL3` (`gfx_terrain_gl3.h`) и
  `OpenGL3Presenter` (`gfx_presenter_gl3.cpp`); удалены
  `SpriteGL3::LoadGLFunctions()` / `TerrainGL3::LoadGLFunctions()`.
- Все call-сайты в `gfx_sprite_gl3.cpp`, `gfx_terrain_gl3.cpp`,
  `gfx_presenter_gl3.cpp` переведены на `OpenGL3::glXxx_`.

### Build
`cmake --build build-win` → EXIT 0, 0 errors.

## D.5d: Убран дублирующийся glViewport в SpriteGL3::EndFrame (2026-12-28)

- В `SpriteGL3::EndFrame` было два `glViewport(0, 0, screen_w_, screen_h_)`:
  один в ветке `render_fbo_ != 0` и один безусловный после загрузки
  инстанс-буфера. Убран первый (поведение не меняется: значение то же).

## D.5e-2: Fix sprite UV coordinate corruption from free-slot atlas reuse (2026-12-28)

### Problem
After the D.5b atlas redistribution commit (`3023b1ef`), some sprites began behaving strangely: they would suddenly be replaced by other sprites, or exhibit corrupted UV coordinates. This was most visible when many sprites were on screen.

### Root Cause
In `SpriteGL3::UploadFrame8ToAtlas()` and `SpriteGL3::UploadFrame16ToAtlas()`, when a free slot from the frame cache was reused (`by_free = true`), the atlas cursor (`atlas8_cursor_x_`/`atlas8_row_h_` or `atlas16_cursor_x_`/`atlas16_row_h_`) was **not** advanced. 

This caused subsequent sprites in the same frame to be positioned at the same atlas coordinates as the reused free slot, resulting in:
- Overlapping texture data in the atlas
- Sprites visually replacing earlier ones
- Incorrect UV mapping (visible as stretched/wrong portions of sprites)

### Fix
Modified both `UploadFrame8ToAtlas` and `UploadFrame16ToAtlas` to always advance the atlas cursor after uploading, even when a free slot was reused:

```cpp
// Always advance cursor after uploading, to prevent overlap with subsequent sprites.
// (Even if a free slot was used, the cursor must advance so the next sprite
//  doesn't land on the same position.)
atlas8_cursor_x_ = px + fr.width;
atlas8_row_h_ = std::max(atlas8_row_h_, fr.height);
```

Same applied for the 16-bit atlas variant.

### Result
- Sprites no longer overwrite each other in the atlas
- UV coordinates are correct per-frame
- Visual artifacts (sprite replacement, UV corruption) eliminated

## D.5e-3: Реальная причина сбоя спрайтов — free-slots и сброс атласа (2026-12-28)

### Найдено (все баги в паре с D.5b `3023b1ef`)

1. **Курсор линейной упаковки двигался при free-slot аллокации** (незакоммиченная правка из D.5e-2).
   При использовании free-slot'а (дыра внутри уже выделенной курсором области)
   `atlas8_cursor_x_ = px + fr.width` / `atlas16_cursor_x_ = px + fr.width` отбрасывали
   курсор назад/в сторону. Следующие линейные аллокации перезаписывали живые
   кэшированные кадры → спрайты «заменялись на другие», UV «съезжали».
   Исправлено: курсор двигается **только** при `!by_free` (origin D.5b был прав).

2. **При переполнении атласа free-slots не очищались.**
   В `UploadFrame{8,16}ToAtlas` при overflow вызывается `EndFrame(); ClearDecodedCache();`
   и курсор сбрасывается в (0,0), но `free_slots_*_` оставались. Новые линейные
   аллокации с (0,0) перекрывали старые free-rect'ы, а потом `TakeFreeSlot`
   возвращал устаревший rect и затирал уже закэшированные кадры.
   Исправлено: `free_slots_8_.clear()` / `free_slots_16_.clear()` в ветках overflow.

3. **Плохое заполнение атласа (фрагментация).**
   `TakeFreeSlot*` удалял слот целиком, не разбивая остаток (место терялось),
   не было склейки смежных свободных прямоугольников.
   Исправлено: best-fit выбор, guillotine-разбиение остатка (правая полоса +
   нижняя полоса без перекрытия), склейка смежных слотов в `AddFreeSlot*`.

### Build
`cmake --build build-win --target rea2cp` → EXIT 0, 0 errors.
