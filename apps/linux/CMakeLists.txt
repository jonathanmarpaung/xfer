find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4>=4.12)
pkg_check_modules(ADWAITA REQUIRED IMPORTED_TARGET libadwaita-1>=1.5)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)

set(LINUX_CSS_H "${CMAKE_CURRENT_BINARY_DIR}/generated/linux_css.h")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(
  OUTPUT "${LINUX_CSS_H}"
  COMMAND ${CMAKE_COMMAND}
    "-DIN_CSS=${CMAKE_CURRENT_SOURCE_DIR}/style.css"
    "-DOUT_H=${LINUX_CSS_H}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/EmbedCss.cmake"
  DEPENDS style.css EmbedCss.cmake
  COMMENT "Embedding XFER GTK4/Libadwaita stylesheet"
)

add_executable(xfer-gui
  main.c config.c format.c qr.c session_ctrl.c
  ui_send.c ui_receive.c ui_vault.c ui_settings.c ui_dialogs.c
  "${LINUX_CSS_H}"
)
set_target_properties(xfer-gui PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_include_directories(xfer-gui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(xfer-gui PRIVATE _POSIX_C_SOURCE=200809L)
target_link_libraries(xfer-gui PRIVATE
  xfer::xfer xfer_qrcodegen_obj xfer_warnings xfer_sanitizers
  PkgConfig::GTK4 PkgConfig::ADWAITA PkgConfig::CAIRO m
)
if(XFER_ENABLE_INSTALL)
  install(TARGETS xfer-gui RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  install(FILES "${PROJECT_SOURCE_DIR}/packaging/linux/xfer.desktop" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
  install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/xfer.svg" DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
endif()
