cmake_minimum_required(VERSION 3.20)
project(rea2 LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 17)

set(CMAKE_MFC_FLAG 1)

set(A2_SOURCES
  action.cpp
  alm.cpp
  building.cpp
  buildings_list.cpp
  cmain.cpp
  effect.cpp
  eye.cpp
  file.cpp
  game_app.cpp
  gameplay.cpp
  gameobj.cpp
  gfx.cpp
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
  server.cpp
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
cmake_path(SET PRINT_EXE_HASH_SCRIPT NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../tool/print_exe_hash.cmake")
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
  patch/scanrange.cpp
  patch/scanrange_calc.cpp
  patch/screenshots.cpp
  patch/server_icon.cpp
  patch/server_state.cpp
  patch/solo.cpp
  patch/summon.cpp
  patch/tangar_log.cpp
  patch/tangar_utils.cpp
  patch/thresholds.cpp
)
add_executable(rea2s ${A2_SOURCES})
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
  patch/scanrange.cpp
  patch/scanrange_calc.cpp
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

add_executable(rea2c ${A2_SOURCES})
add_executable(rea2cp ${A2_SOURCES} ${A2CLIENT_PATCHES})
add_executable(rea2ct ${A2_SOURCES} ${A2CLIENT_PATCHES})

# Pin to what the build already defaulted to (26100 SDK MAXVER) — silences
# the "_WIN32_WINNT not defined" warning in every TU.
set(A2_COMPILE_DEFS
  FKG_FORCED_USAGE;_USE_32BIT_TIME_T;NDEBUG;_WINDOWS;_CRT_SECURE_NO_WARNINGS;_WIN32_WINNT=0x0A00
)

foreach(TARGET rea2s rea2c rea2sp rea2st rea2cp rea2ct)
  set_property(TARGET ${TARGET} PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
  )
  target_compile_definitions(${TARGET} PRIVATE ${A2_COMPILE_DEFS})
endforeach()

# Additional definitions for the server build:
# A2SERVER_PATCH: Enables various crash fixes.
# A2TANGAR_HAT: Enables the Tangar's hat balance changes (requires A2SERVER_PATCH).
target_compile_definitions(rea2sp PRIVATE A2SERVER_PATCH)
target_compile_definitions(rea2st PRIVATE A2SERVER_PATCH A2TANGAR_HAT)

# A2CLIENT_PATCH: Enables various crash fixes.
# A2TANGAR_HAT: Enables the Tangar's hat balance changes (requires A2CLIENT_PATCH).
target_compile_definitions(rea2c PRIVATE A2CLIENT)
target_compile_definitions(rea2cp PRIVATE A2CLIENT A2CLIENT_PATCH)
target_compile_definitions(rea2ct PRIVATE A2CLIENT A2CLIENT_PATCH A2TANGAR_HAT)

foreach(TARGET rea2sp rea2st rea2cp rea2ct)
  add_dependencies(${TARGET} gen_build_version)
  target_include_directories(${TARGET} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
endforeach()

foreach(TARGET rea2ct)
  add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
      "-DEXE_FILE=$<TARGET_FILE:${TARGET}>"
      -P "${PRINT_EXE_HASH_SCRIPT}"
    VERBATIM
  )
endforeach()

set(A2_LINK_LIBS
    kernel32.lib
    shell32.lib
    opengl32.lib
    user32.lib
    gdi32.lib
    comdlg32.lib
    winspool.lib
    msacm32.lib
    wininet.lib
    ws2_32.lib
    winmm.lib
    ole32.lib
    comctl32.lib
    dsound.lib
    legacy_stdio_definitions.lib
    advapi32.lib
    oleaut32.lib
    uuid.lib
    odbc32.lib
    odbccp32.lib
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

foreach(TARGET rea2s rea2c rea2sp rea2st rea2cp rea2ct)
  target_link_libraries(${TARGET} PRIVATE ${A2_LINK_LIBS})
  target_link_options(${TARGET} PRIVATE ${A2_LINK_OPTS})

  target_compile_options(${TARGET} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/MP>
  )

  target_link_options(${TARGET} PRIVATE
    $<$<CONFIG:Debug>:/OPT:NOREF>
    $<$<CONFIG:Debug>:/OPT:NOICF>
  )
endforeach()

set(A2_EDITOR_SOURCES
  file.cpp
  resource.cpp
  editor/editor_util.cpp
  editor/editor_gfx.cpp
  editor/editor_assets.cpp
  editor/editor_objects.cpp
  editor/editor_templates.cpp
  editor/editor_mapdata.cpp
  editor/editor_state.cpp
  editor/editor_bars.cpp
  editor/editor_dialogs_util.cpp
  editor/editor_dialogs_items.cpp
  editor/editor_dialogs_effects.cpp
  editor/editor_dialogs_scripts.cpp
  editor/editor_doc.cpp
  editor/editor_minimap.cpp
  editor/editor_frames.cpp
  editor/editor_view.cpp
  editor/editor_app.cpp
  editor/res/rom2me.rc
)

set(A2_EDITOR_PATCH_SOURCES
  ${BUILD_VERSION_CPP}
  editor/editor_crash.cpp
  editor/editor_embedded_data.cpp
)

set(A2_EDITOR_LINK_LIBS
  kernel32.lib
  user32.lib
  gdi32.lib
  comdlg32.lib
  winspool.lib
  advapi32.lib
  shell32.lib
  comctl32.lib
  ddraw.lib
  dxguid.lib
)

add_executable(rea2me ${A2_EDITOR_SOURCES})
add_executable(rea2mep ${A2_EDITOR_SOURCES} ${A2_EDITOR_PATCH_SOURCES})

foreach(TARGET rea2me rea2mep)
  set_property(TARGET ${TARGET} PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
  )
  target_compile_definitions(${TARGET} PRIVATE ${A2_COMPILE_DEFS})
  target_include_directories(${TARGET} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/editor"
    "${CMAKE_CURRENT_SOURCE_DIR}"
  )
  target_link_libraries(${TARGET} PRIVATE ${A2_EDITOR_LINK_LIBS})
  target_link_options(${TARGET} PRIVATE ${A2_LINK_OPTS})
  target_compile_options(${TARGET} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/MP>
  )
  target_link_options(${TARGET} PRIVATE
    $<$<CONFIG:Debug>:/OPT:NOREF>
    $<$<CONFIG:Debug>:/OPT:NOICF>
  )
endforeach()

# A2EDITOR_PATCH: Enables 32-bit rendering, unpacked data\ resources, crash dumps, and QoL fixes.
target_compile_definitions(rea2mep PRIVATE A2EDITOR_PATCH)
add_dependencies(rea2mep gen_build_version)
target_link_libraries(rea2mep PRIVATE dbghelp.lib)
