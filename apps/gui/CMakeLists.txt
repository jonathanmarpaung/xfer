set(GUI_ASSETS_H "${CMAKE_CURRENT_BINARY_DIR}/generated/gui_assets.h")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(
  OUTPUT "${GUI_ASSETS_H}"
  COMMAND ${CMAKE_COMMAND}
    "-DHTML=${CMAKE_CURRENT_SOURCE_DIR}/ui/index.html"
    "-DCSS=${CMAKE_CURRENT_SOURCE_DIR}/ui/style.css"
    "-DJS=${CMAKE_CURRENT_SOURCE_DIR}/ui/app.js"
    "-DOUT=${GUI_ASSETS_H}"
    -P "${PROJECT_SOURCE_DIR}/cmake/EmbedAssets.cmake"
  DEPENDS ui/index.html ui/style.css ui/app.js "${PROJECT_SOURCE_DIR}/cmake/EmbedAssets.cmake"
  COMMENT "Embedding XFER GUI assets"
)

set(GUI_SOURCES
  main.c
  gui_json.c
  gui_config.c
  gui_qr.c
  gui_bridge.c
  "${GUI_ASSETS_H}"
)
if(WIN32)
  list(APPEND GUI_SOURCES gui_os_win.c gui_drop_win.cpp assets/app.rc)
else()
  list(APPEND GUI_SOURCES gui_os_lin.c gui_drop_lin.c)
endif()

add_executable(xfer-gui ${GUI_SOURCES})
set_target_properties(xfer-gui PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
  CXX_STANDARD 17
  CXX_STANDARD_REQUIRED ON
)
target_include_directories(xfer-gui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(xfer-gui PRIVATE xfer::xfer xfer_qrcodegen_obj webview::core_static nfd)

if(WIN32)
  set_target_properties(xfer-gui PROPERTIES WIN32_EXECUTABLE TRUE)
  target_compile_definitions(xfer-gui PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(xfer-gui PRIVATE ole32 uuid shell32 user32 advapi32 version shlwapi)
  if(MSVC)
    target_link_options(xfer-gui PRIVATE /ENTRY:mainCRTStartup /MANIFEST:NO)
  endif()
else()
  target_compile_definitions(xfer-gui PRIVATE _POSIX_C_SOURCE=200809L)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
  target_link_libraries(xfer-gui PRIVATE PkgConfig::GTK3 Threads::Threads)
endif()

if(XFER_ENABLE_INSTALL)
  install(TARGETS xfer-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  if(UNIX AND NOT APPLE)
    install(FILES "${PROJECT_SOURCE_DIR}/packaging/linux/xfer.desktop"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(FILES assets/xfer.svg
            DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
  endif()
endif()
