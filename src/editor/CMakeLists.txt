set(CMAKE_MFC_FLAG 1)

set(A2_EDITOR_SOURCES
  ${BUILD_VERSION_CPP}
  file.cpp
  resource.cpp
  editor_util.cpp
  editor_gfx.cpp
  editor_assets.cpp
  editor_objects.cpp
  editor_templates.cpp
  editor_mapdata.cpp
  editor_undo.cpp
  editor_state.cpp
  editor_bars.cpp
  editor_dialogs_util.cpp
  editor_dialogs_items.cpp
  editor_dialogs_effects.cpp
  editor_dialogs_scripts.cpp
  editor_doc.cpp
  editor_minimap.cpp
  editor_frames.cpp
  editor_view.cpp
  editor_app.cpp
  editor_crash.cpp
  editor_embedded_data.cpp
  editor_headless.cpp
  editor_headless_dump.cpp
  res/rom2me.rc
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
  dbghelp.lib
  dxguid.lib
)

add_executable(rea2mep ${A2_EDITOR_SOURCES})

set_target_properties(rea2mep PROPERTIES
  MSVC_RUNTIME_LIBRARY "MultiThreaded"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
target_compile_definitions(rea2mep PRIVATE ${A2_COMPILE_DEFS} A2EDITOR)
target_include_directories(rea2mep PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}"
)
target_link_libraries(rea2mep PRIVATE ${A2_EDITOR_LINK_LIBS})
target_link_options(rea2mep PRIVATE ${A2_LINK_OPTS})
target_compile_options(rea2mep PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:/MP>
)
target_link_options(rea2mep PRIVATE
  $<$<CONFIG:Debug>:/OPT:NOREF>
  $<$<CONFIG:Debug>:/OPT:NOICF>
)
add_dependencies(rea2mep gen_build_version)
