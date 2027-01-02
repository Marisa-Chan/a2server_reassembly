cmake_minimum_required(VERSION 3.20)
project(rea2 LANGUAGES C CXX)
if(WIN32)
  enable_language(RC)
endif()
set(CMAKE_CXX_STANDARD 17)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
endif()

option(A2_ASAN "Enable MSVC AddressSanitizer (/fsanitize=address)" OFF)
option(A2_LEAK_TRACKER "Enable opt-in C++ allocation/leak tracker with callstack symbolization" OFF)
# Set to OFF on headless Linux server builds to skip SDL3 and OpenGL (libGL) dependencies.
option(A2_BUILD_CLIENT "Build game client executables (rea2cp, rea2ct)" ON)

if(A2_ASAN AND A2_LEAK_TRACKER)
  message(FATAL_ERROR "A2_ASAN and A2_LEAK_TRACKER are mutually exclusive (both hook global operator new/delete). Configure separate build directories, e.g. build-asan and build-leak.")
endif()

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

if(A2_ASAN AND MSVC)
  get_filename_component(A2_MSVC_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(A2_ASAN_RUNTIME_DLL_NAME "clang_rt.asan_dynamic-x86_64.dll")
  else()
    set(A2_ASAN_RUNTIME_DLL_NAME "clang_rt.asan_dynamic-i386.dll")
  endif()
  set(A2_ASAN_RUNTIME_DLL "${A2_MSVC_BIN_DIR}/${A2_ASAN_RUNTIME_DLL_NAME}")
endif()

if(A2_BUILD_CLIENT)
  set(A2_SDL3_TARGET "")
  if(NOT WIN32)
    find_package(SDL3 QUIET)
    if(TARGET SDL3::SDL3)
      set(A2_SDL3_TARGET SDL3::SDL3)
    endif()
  endif()

  if(NOT A2_SDL3_TARGET)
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
    set(A2_SDL3_TARGET SDL3::SDL3-static)
  endif()

  if(WIN32)
    set(A2_OPENGL_LIB opengl32.lib)
    set(A2_CURL_LIB "")
  else()
    find_package(OpenGL QUIET)
    if(TARGET OpenGL::GL)
      set(A2_OPENGL_LIB OpenGL::GL)
    else()
      find_library(A2_OPENGL_LIB NAMES GL libGL.so.1)
    endif()
    if(NOT A2_OPENGL_LIB)
      message(FATAL_ERROR "OpenGL library (libGL) not found. Install libgl-dev or pass -DA2_BUILD_CLIENT=OFF.")
    endif()

    find_package(CURL QUIET)
    if(TARGET CURL::libcurl)
      set(A2_CURL_LIB CURL::libcurl)
    else()
      message(FATAL_ERROR "libcurl not found. Install libcurl4-openssl-dev or pass -DA2_BUILD_CLIENT=OFF.")
    endif()
  endif()
endif()

cmake_path(SET REPO_LIB_DIR NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../lib")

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

cmake_path(SET EMBED_WEB_UI_SCRIPT NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../tool/embed_web_ui.cmake")
set(WEB_UI_INPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/web_ui")
set(WEB_UI_ASSETS_H "${CMAKE_CURRENT_BINARY_DIR}/generated/web_ui_assets.h")

add_custom_command(
  OUTPUT "${WEB_UI_ASSETS_H}"
  COMMAND "${CMAKE_COMMAND}"
    "-DINPUT_DIR=${WEB_UI_INPUT_DIR}"
    "-DOUTPUT_FILE=${WEB_UI_ASSETS_H}"
    -P "${EMBED_WEB_UI_SCRIPT}"
  DEPENDS
    "${WEB_UI_INPUT_DIR}/index.html"
    "${WEB_UI_INPUT_DIR}/app.css"
    "${WEB_UI_INPUT_DIR}/app.js"
    "${EMBED_WEB_UI_SCRIPT}"
  COMMENT "Embedding Web UI assets into web_ui_assets.h..."
  VERBATIM
)
add_custom_target(gen_web_ui_assets DEPENDS "${WEB_UI_ASSETS_H}")

add_library(a2core STATIC
  ${BUILD_VERSION_CPP}
  core/a2c_codec.cpp
  core/alloc_tracker.cpp
  core/byte_stream.cpp
  core/cred_store.cpp
  core/fs_util.cpp
  core/hat_wire.cpp
  core/ini_reader.cpp
  core/ip_filter.cpp
  core/minidump.cpp
  core/netlog.cpp
  core/parse_util.cpp
  core/sha1.cpp
  core/thresholds.cpp
)
add_dependencies(a2core gen_build_version)
target_include_directories(a2core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
if(WIN32)
  target_link_libraries(a2core PUBLIC advapi32.lib dbghelp.lib)
endif()
if(MSVC)
  target_compile_definitions(a2core PRIVATE _CRT_SECURE_NO_WARNINGS)
  set_target_properties(a2core PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
  )
  target_compile_options(a2core PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/MP>
    $<$<COMPILE_LANGUAGE:CXX>:/we4150>
  )
endif()

if(A2_LEAK_TRACKER)
  target_compile_definitions(a2core PUBLIC A2_LEAK_TRACKER=1)
  target_link_libraries(a2core PUBLIC dbghelp.lib)
  target_compile_options(a2core PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/Oy->)

  add_library(a2_alloc_hooks OBJECT core/alloc_tracker_hooks.cpp)
  target_include_directories(a2_alloc_hooks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_compile_definitions(a2_alloc_hooks PRIVATE A2_LEAK_TRACKER=1 _CRT_SECURE_NO_WARNINGS)
  set_target_properties(a2_alloc_hooks PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
  )
  target_compile_options(a2_alloc_hooks PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/Oy->)
endif()

if(A2_ASAN)
  target_compile_options(a2core PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/fsanitize=address>)
endif()

function(a2_apply_diag_flags TARGET_NAME IS_EXE)
  if(A2_LEAK_TRACKER)
    target_compile_options(${TARGET_NAME} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/Oy->)
    if(IS_EXE)
      target_sources(${TARGET_NAME} PRIVATE $<TARGET_OBJECTS:a2_alloc_hooks>)
    endif()
  endif()
  if(A2_ASAN)
    target_compile_options(${TARGET_NAME} PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:/fsanitize=address>
      $<$<COMPILE_LANGUAGE:C>:/fsanitize=address>
    )
    if(IS_EXE)
      target_link_options(${TARGET_NAME} PRIVATE /INCREMENTAL:NO)
      if(EXISTS "${A2_ASAN_RUNTIME_DLL}")
        add_custom_command(
          TARGET ${TARGET_NAME}
          POST_BUILD
          COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${A2_ASAN_RUNTIME_DLL}"
            "$<TARGET_FILE_DIR:${TARGET_NAME}>/${A2_ASAN_RUNTIME_DLL_NAME}"
        )
      endif()
    endif()
  endif()
endfunction()

set(A2_COMMON_SOURCES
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
  group.cpp
  inn.cpp
  inventory.cpp
  item.cpp
  logic.cpp
  map_stuff.cpp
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
  server.cpp
  server_controls.cpp
  server_runner.cpp
  shelf.cpp
  shop.cpp
  shop_assortment.cpp
  spell.cpp
  spell_effect.cpp
  table.cpp
  token.cpp
  txtfile.cpp
  unit.cpp
  unit_list.cpp
  unit_to_hit.cpp
  util.cpp
  virtual_caster.cpp
  visibility.cpp
  world.cpp

  patch/netlog.cpp
)
if(WIN32)
  list(APPEND A2_COMMON_SOURCES
    server_ui_win32.cpp
    res/a2server.rc
  )
endif()

set(A2_CLIENT_SOURCES
  gameplay.cpp
  gameobj.cpp
  gfx.cpp
  gfx_presenter.cpp
  gfx_presenter_gl3.cpp
  gfx_render_pipeline.cpp
  gfx_terrain_gl3.cpp
  gfx_sprite_gl3.cpp
  ingame.cpp
  main_window.cpp
  mouse.cpp
  sdl_platform.cpp
  smacker_player.cpp
  sound.cpp
  take_damage.cpp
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
  ${REPO_LIB_DIR}/smacker.c

  patch/chat_complete.cpp
)

set(A2SERVER_PATCHES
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
  patch/server_state.cpp
  patch/solo.cpp
  patch/summon.cpp
  patch/tangar_log.cpp
  patch/thresholds.cpp
)
if(WIN32)
  list(APPEND A2SERVER_PATCHES patch/server_icon.cpp)
endif()
add_executable(rea2sp ${A2_COMMON_SOURCES} server_ui_web.cpp ${A2SERVER_PATCHES})
add_executable(rea2st ${A2_COMMON_SOURCES} server_ui_web.cpp ${A2SERVER_PATCHES})

set(A2_EXE_TARGETS rea2sp rea2st)

if(A2_BUILD_CLIENT)
  set(A2CLIENT_PATCHES
    ${REPO_LIB_DIR}/happyhttp.cpp
    ${REPO_LIB_DIR}/lodepng.cpp
    patch/antiinvis.cpp
    patch/circle.cpp
    patch/auto_updater.cpp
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
    patch/key_bindings.cpp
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
    patch/settings_window.cpp
    patch/signs.cpp
    patch/solo.cpp
    patch/stats_level.cpp
    patch/summon.cpp
    patch/tangar_log.cpp
    patch/thresholds.cpp
  )

  add_executable(rea2cp ${A2_COMMON_SOURCES} ${A2_CLIENT_SOURCES} ${A2CLIENT_PATCHES})
  add_executable(rea2ct ${A2_COMMON_SOURCES} ${A2_CLIENT_SOURCES} ${A2CLIENT_PATCHES})
  list(APPEND A2_EXE_TARGETS rea2cp rea2ct)
endif()

if(WIN32)
  # Pin to what the build already defaulted to (26100 SDK MAXVER) — silences
  # the "_WIN32_WINNT not defined" warning in every TU.
  set(A2_COMPILE_DEFS
    FKG_FORCED_USAGE;NDEBUG;_WINDOWS;WIN32_LEAN_AND_MEAN;_CRT_SECURE_NO_WARNINGS;_WIN32_WINNT=0x0A00
  )
  if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    list(APPEND A2_COMPILE_DEFS _USE_32BIT_TIME_T)
  endif()
else()
  set(A2_COMPILE_DEFS
    FKG_FORCED_USAGE;NDEBUG
  )
endif()

foreach(TARGET ${A2_EXE_TARGETS})
  if(MSVC)
    set_property(TARGET ${TARGET} PROPERTY
      MSVC_RUNTIME_LIBRARY "MultiThreaded"
    )
  endif()
  target_compile_definitions(${TARGET} PRIVATE ${A2_COMPILE_DEFS})
  add_dependencies(${TARGET} gen_build_version)
  target_include_directories(${TARGET} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${REPO_LIB_DIR}")
endforeach()

# Additional definitions:
# A2CLIENT: Builds the client executable instead of the dedicated server.
# A2TANGAR_HAT: Enables the Tangar's hat balance changes.
target_compile_definitions(rea2st PRIVATE A2TANGAR_HAT)
if(A2_BUILD_CLIENT)
  target_compile_definitions(rea2cp PRIVATE A2CLIENT)
  target_compile_definitions(rea2ct PRIVATE A2CLIENT A2TANGAR_HAT)
endif()

if(WIN32)
  set(A2_LINK_LIBS
      kernel32.lib
      shell32.lib
      user32.lib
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
      legacy_stdio_wide_specifiers.lib
  )

  set(A2_LINK_OPTS
      /MANIFEST
      /NXCOMPAT
      /DYNAMICBASE
      /DEBUG
      /SUBSYSTEM:WINDOWS
      "/MANIFESTUAC:level='asInvoker' uiAccess='false'"
      /TLBID:1
      /NOLOGO
      /ERRORREPORT:PROMPT
  )
  if(NOT A2_ASAN AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    list(APPEND A2_LINK_OPTS /SAFESEH)
  endif()
else()
  set(A2_LINK_LIBS pthread dl)
  set(A2_LINK_OPTS "")
endif()

foreach(TARGET ${A2_EXE_TARGETS})
  target_link_libraries(${TARGET} PRIVATE a2core ${A2_LINK_LIBS})
  if(A2_LINK_OPTS)
    target_link_options(${TARGET} PRIVATE ${A2_LINK_OPTS})
  endif()

  if(MSVC)
    target_compile_options(${TARGET} PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:/MP>
      $<$<COMPILE_LANGUAGE:CXX>:/we4840>
      $<$<COMPILE_LANGUAGE:CXX>:/we4150>
    )

    target_link_options(${TARGET} PRIVATE
      $<$<CONFIG:Debug>:/OPT:NOREF>
      $<$<CONFIG:Debug>:/OPT:NOICF>
    )
  endif()
  a2_apply_diag_flags(${TARGET} TRUE)
endforeach()

if(A2_BUILD_CLIENT)
  foreach(TARGET rea2cp rea2ct)
    target_link_libraries(${TARGET} PRIVATE ${A2_OPENGL_LIB} ${A2_SDL3_TARGET} ${A2_CURL_LIB})
  endforeach()
endif()
if(WIN32)
  add_subdirectory(editor)
endif()

add_subdirectory(hat)

# Embed redhat-lib into dedicated server binaries (rea2sp / rea2st) for
# single-binary --hat + multi-tenant mode. Delay-load libmysql.dll so
# SQLite-only and non-HAT runs need no MySQL DLL.
foreach(TARGET rea2sp rea2st)
  add_dependencies(${TARGET} gen_web_ui_assets)
  target_include_directories(${TARGET} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_link_libraries(${TARGET} PRIVATE redhat-lib)
  if(WIN32 AND A2_ENABLE_MYSQL AND MSVC)
    target_link_libraries(${TARGET} PRIVATE delayimp.lib)
    target_link_options(${TARGET} PRIVATE /DELAYLOAD:libmysql.dll)
  endif()
endforeach()

# Keep every target configured, but drop the non-selected ones from the
# default `all` target so `cmake --build .` builds only A2_ONLY.
if(A2_ONLY)
  foreach(TGT ${A2_ALL_TARGETS})
    if(NOT A2_ONLY STREQUAL TGT AND TARGET ${TGT})
      set_target_properties(${TGT} PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endif()
  endforeach()
endif()
