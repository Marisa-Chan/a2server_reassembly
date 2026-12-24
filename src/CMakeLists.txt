cmake_minimum_required(VERSION 3.20)
project(rea2 LANGUAGES C CXX RC)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Optional: build only a single target instead of all executables.
# Example: cmake -B build -DA2_ONLY=rea2st
set(A2_ALL_TARGETS rea2sp rea2st rea2cp rea2ct rea2mep)
set(A2_ONLY "" CACHE STRING "Build only this target by default (one of: ${A2_ALL_TARGETS}); empty builds all")
set_property(CACHE A2_ONLY PROPERTY STRINGS "" ${A2_ALL_TARGETS})
if(A2_ONLY AND NOT A2_ONLY IN_LIST A2_ALL_TARGETS)
  message(FATAL_ERROR "A2_ONLY='${A2_ONLY}' is invalid; expected one of: ${A2_ALL_TARGETS}")
endif()
if(A2_ONLY)
  message(STATUS "A2_ONLY=${A2_ONLY}: default build will produce only this target")
endif()

include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(SDL_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.4.22
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(SDL3)

set(A2_SOURCES
  action.cpp
  alm.cpp
  building.cpp
  buildings_list.cpp
  cli.cpp
  cmain.cpp
  director.cpp
  effect.cpp
  eye.cpp
  file.cpp
  game_app.cpp
  gameplay.cpp
  gameobj.cpp
  gfx.cpp
  gfx_presenter.cpp
  gfx_presenter_gl.cpp
  gfx_presenter_gl3.cpp
  gfx_render_pipeline.cpp
  gfx_terrain_gl3.cpp
  gfx_sprite_gl3.cpp
  group.cpp
  ingame.cpp
  inn.cpp
  inventory.cpp
  item.cpp
  logic.cpp
  main_window.cpp
  map_stuff.cpp
  mouse.cpp
  net.cpp
  outpost.cpp
  packet.cpp
  perf.cpp
  player.cpp
  player_file.cpp
  players_list.cpp
  protections.cpp
  quest.cpp
  quest_glue.cpp
  quest_map.cpp
  resource.cpp
  sack.cpp
  scenario.cpp
  sdl_platform.cpp
  server.cpp
  server_controls.cpp
  server_ui_win32.cpp
  shelf.cpp
  shop.cpp
  smacker_player.cpp
  shop_assortment.cpp
  spell.cpp
  spell_effect.cpp
  sound.cpp
  table.cpp
  take_damage.cpp
  token.cpp
  txtfile.cpp
  unit.cpp
  unit_list.cpp
  unit_to_hit.cpp
  util.cpp
  virtual_caster.cpp
  vis_char.cpp
  vis_core.cpp
  vis_fame.cpp
  vis_hat.cpp
  vis_inventory.cpp
  vis_menu.cpp
  vis_net.cpp
  vis_playing_area.cpp
  vis_shop.cpp
  vis_tavern.cpp
  vis_town.cpp
  vis_worldmap.cpp
  visibility.cpp
  world.cpp
  lib/smacker.c
  res/a2server.rc

  patch/netlog.cpp
)

cmake_path(SET GEN_VERSION_SCRIPT NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../tool/gen_version.cmake")
set(BUILD_VERSION_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/build_version.cpp")

execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DOUT_FILE=${BUILD_VERSION_CPP}"
    -P "${GEN_VERSION_SCRIPT}"
)

add_custom_target(gen_build_version
  COMMAND "${CMAKE_COMMAND}"
    "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DOUT_FILE=${BUILD_VERSION_CPP}"
    -P "${GEN_VERSION_SCRIPT}"
  BYPRODUCTS "${BUILD_VERSION_CPP}"
  COMMENT "Checking git build version..."
)

set(A2SERVER_PATCHES
  ${BUILD_VERSION_CPP}
  patch/allowed_picture.cpp
  patch/antiinvis.cpp
  patch/circle.cpp
  patch/config_new.cpp
  patch/crash_filter.cpp
  patch/ctl_handle.cpp
  patch/damage_filter.cpp
  patch/forbidden_items.cpp
  patch/gm_commands.cpp
  patch/gm_noclip.cpp
  patch/hat_net.cpp
  patch/hat_packet.cpp
  patch/kick_char.cpp
  patch/map_rotation.cpp
  patch/multiplayer_shop.cpp
  patch/partial_drop.cpp
  patch/player_info.cpp
  patch/player_settings.cpp
  patch/pvm2.cpp
  patch/quest_filters.cpp
  patch/reborn.cpp
  patch/screenshots.cpp
  patch/server_icon.cpp
  patch/server_state.cpp
  patch/solo.cpp
  patch/summon.cpp
  patch/tangar_log.cpp
  patch/tangar_utils.cpp
  patch/thresholds.cpp
)
add_executable(rea2sp ${A2_SOURCES} ${A2SERVER_PATCHES})
add_executable(rea2st ${A2_SOURCES} ${A2SERVER_PATCHES})

set(A2CLIENT_PATCHES
  ${BUILD_VERSION_CPP}
  lib/happyhttp.cpp
  lib/lodepng.cpp
  patch/antiinvis.cpp
  patch/circle.cpp
  patch/client_config.cpp
  patch/config_new.cpp
  patch/crash_filter.cpp
  patch/ctl_handle.cpp
  patch/damage_filter.cpp
  patch/forbidden_items.cpp
  patch/gm_commands.cpp
  patch/gm_noclip.cpp
  patch/hat_client.cpp
  patch/hat_net.cpp
  patch/hat_packet.cpp
  patch/hotkeys.cpp
  patch/image.cpp
  patch/itempng.cpp
  patch/kick_char.cpp
  patch/locale.cpp
  patch/map_rotation.cpp
  patch/menu.cpp
  patch/menu_avatars.cpp
  patch/multiplayer_shop.cpp
  patch/partial_drop.cpp
  patch/player_info.cpp
  patch/player_settings.cpp
  patch/pvm2.cpp
  patch/quest_filters.cpp
  patch/reborn.cpp
  patch/screenshots.cpp
  patch/server_state.cpp
  patch/signs.cpp
  patch/solo.cpp
  patch/stats_level.cpp
  patch/summon.cpp
  patch/tangar_log.cpp
  patch/tangar_utils.cpp
  patch/thresholds.cpp
)

add_executable(rea2cp ${A2_SOURCES} ${A2CLIENT_PATCHES})
add_executable(rea2ct ${A2_SOURCES} ${A2CLIENT_PATCHES})

# Pin to what the build already defaulted to (26100 SDK MAXVER) — silences
# the "_WIN32_WINNT not defined" warning in every TU.
set(A2_COMPILE_DEFS
  FKG_FORCED_USAGE;_USE_32BIT_TIME_T;NDEBUG;_WINDOWS;WIN32_LEAN_AND_MEAN;_CRT_SECURE_NO_WARNINGS;_WIN32_WINNT=0x0A00
)

foreach(TARGET rea2sp rea2st rea2cp rea2ct)
  set_property(TARGET ${TARGET} PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
  )
  target_compile_definitions(${TARGET} PRIVATE ${A2_COMPILE_DEFS})
  add_dependencies(${TARGET} gen_build_version)
  target_include_directories(${TARGET} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
endforeach()

# Additional definitions:
# A2CLIENT: Builds the client executable instead of the dedicated server.
# A2TANGAR_HAT: Enables the Tangar's hat balance changes.
target_compile_definitions(rea2st PRIVATE A2TANGAR_HAT)
target_compile_definitions(rea2cp PRIVATE A2CLIENT)
target_compile_definitions(rea2ct PRIVATE A2CLIENT A2TANGAR_HAT)

set(A2_LINK_LIBS
    kernel32.lib
    shell32.lib
    user32.lib
    opengl32.lib
    gdi32.lib
    comdlg32.lib
    wininet.lib
    ws2_32.lib
    ole32.lib
    comctl32.lib
    legacy_stdio_definitions.lib
    advapi32.lib
    oleaut32.lib
    uuid.lib
    dbghelp.lib
    dxguid.lib
    legacy_stdio_wide_specifiers.lib
)

set(A2_LINK_OPTS
    /MANIFEST
    /NXCOMPAT
    /DYNAMICBASE
    /DEBUG
    /MACHINE:X86
    /SAFESEH
    /SUBSYSTEM:WINDOWS
    "/MANIFESTUAC:level='asInvoker' uiAccess='false'"
    /TLBID:1
    /NOLOGO
    /ERRORREPORT:PROMPT
)

foreach(TARGET rea2sp rea2st rea2cp rea2ct)
  target_link_libraries(${TARGET} PRIVATE ${A2_LINK_LIBS} SDL3::SDL3-static)
  target_link_options(${TARGET} PRIVATE ${A2_LINK_OPTS})

  target_compile_options(${TARGET} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/MP>
    $<$<COMPILE_LANGUAGE:CXX>:/we4840>
  )

  target_link_options(${TARGET} PRIVATE
    $<$<CONFIG:Debug>:/OPT:NOREF>
    $<$<CONFIG:Debug>:/OPT:NOICF>
  )
endforeach()

add_subdirectory(editor)

# Keep every target configured, but drop the non-selected ones from the
# default `all` target so `cmake --build .` builds only A2_ONLY.
if(A2_ONLY)
  foreach(TGT ${A2_ALL_TARGETS})
    if(NOT A2_ONLY STREQUAL TGT)
      set_target_properties(${TGT} PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endif()
  endforeach()
endif()
