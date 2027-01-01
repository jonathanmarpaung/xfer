if(XFER_BUILD_SHARED)
  set(XFER_TEST_OBJECTS
    $<TARGET_OBJECTS:xfer_core>
    $<TARGET_OBJECTS:xfer_platform>
    $<TARGET_OBJECTS:xfer_engine>
    $<TARGET_OBJECTS:xfer_xxhash_obj>
    $<$<BOOL:${XFER_ENABLE_LZ4}>:$<TARGET_OBJECTS:xfer_lz4_obj>>
    $<$<BOOL:${XFER_ENABLE_CRYPTO}>:$<TARGET_OBJECTS:xfer_monocypher_obj>>
  )
endif()

function(xfer_add_test name src)
  add_executable(${name} ${src})
  set_target_properties(${name} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  target_include_directories(${name} PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_BINARY_DIR}/generated/include"
    "${PROJECT_SOURCE_DIR}/src/internal"
  )
  if(XFER_BUILD_SHARED)
    target_sources(${name} PRIVATE ${XFER_TEST_OBJECTS})
    target_compile_definitions(${name} PRIVATE XFER_SHARED XFER_BUILDING_LIB)
    if(WIN32)
      target_link_libraries(${name} PRIVATE ws2_32 mswsock kernel32 bcrypt iphlpapi)
    else()
      target_link_libraries(${name} PRIVATE Threads::Threads m)
    endif()
    target_link_libraries(${name} PRIVATE xfer_utest xfer_sanitizers)
  else()
    target_link_libraries(${name} PRIVATE xfer::xfer xfer_utest xfer_sanitizers)
  endif()
  if(MSVC)
    target_compile_options(${name} PRIVATE /W3)
  else()
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wno-pedantic)
  endif()
  add_test(NAME ${name} COMMAND ${name})
endfunction()

xfer_add_test(xfer_test_core test_core.c)
xfer_add_test(xfer_test_pal_net test_pal_net.c)
xfer_add_test(xfer_test_engine_e2e test_engine_e2e.c)
if(UNIX AND NOT ANDROID)
  xfer_add_test(xfer_test_security_provider test_security_and_provider.c)
  target_sources(xfer_test_security_provider PRIVATE "${PROJECT_SOURCE_DIR}/apps/gui/gui_json.c")
  target_include_directories(xfer_test_security_provider PRIVATE "${PROJECT_SOURCE_DIR}/apps/gui")
endif()

if(XFER_BUILD_CLI AND XFER_BUILD_GUI)
  add_executable(xfer_test_cli_gui
    test_cli_gui.c
    "${PROJECT_SOURCE_DIR}/apps/cli/cli_args.c"
    "${PROJECT_SOURCE_DIR}/apps/cli/cli_ui.c"
    "${PROJECT_SOURCE_DIR}/apps/gui/gui_json.c"
    "${PROJECT_SOURCE_DIR}/apps/gui/gui_config.c"
    "${PROJECT_SOURCE_DIR}/apps/gui/gui_qr.c"
  )
  set_target_properties(xfer_test_cli_gui PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  target_include_directories(xfer_test_cli_gui PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_BINARY_DIR}/generated/include"
    "${PROJECT_SOURCE_DIR}/apps/cli"
    "${PROJECT_SOURCE_DIR}/apps/gui"
  )
  target_link_libraries(xfer_test_cli_gui PRIVATE
    xfer::xfer xfer_utest xfer_qrcodegen_obj xfer_sanitizers
  )
  if(MSVC)
    target_compile_options(xfer_test_cli_gui PRIVATE /W3)
  else()
    target_compile_options(xfer_test_cli_gui PRIVATE -Wall -Wextra -Wno-pedantic)
  endif()
  add_test(NAME xfer_test_cli_gui COMMAND xfer_test_cli_gui)
endif()
