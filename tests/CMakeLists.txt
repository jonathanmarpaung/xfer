if(XFER_BUILD_TESTS)
  if(XFER_BUILD_SHARED)
    set(XFER_TEST_OBJECTS
      $<TARGET_OBJECTS:xfer_core>
      $<TARGET_OBJECTS:xfer_platform>
      $<TARGET_OBJECTS:xfer_engine>
      ${XFER_VENDORED_OBJECTS}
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
      if(XFER_SYSTEM_LIBS)
        target_link_libraries(${name} PRIVATE ${XFER_SYSTEM_LIBS})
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
  endif()

  if(XFER_BUILD_CLI)
    add_executable(xfer_test_cli
      test_cli.c
      "${PROJECT_SOURCE_DIR}/apps/cli/cli_args.c"
      "${PROJECT_SOURCE_DIR}/apps/cli/cli_ui.c"
    )
    set_target_properties(xfer_test_cli PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_include_directories(xfer_test_cli PRIVATE
      "${PROJECT_SOURCE_DIR}/include"
      "${PROJECT_BINARY_DIR}/generated/include"
      "${PROJECT_SOURCE_DIR}/apps/cli"
    )
    target_link_libraries(xfer_test_cli PRIVATE
      xfer::xfer xfer_utest xfer_qrcodegen_obj xfer_sanitizers
    )
    if(MSVC)
      target_compile_options(xfer_test_cli PRIVATE /W3)
    else()
      target_compile_options(xfer_test_cli PRIVATE -Wall -Wextra -Wno-pedantic)
    endif()
    add_test(NAME xfer_test_cli COMMAND xfer_test_cli)
  endif()
endif()

if(XFER_BUILD_FUZZERS)
  if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "XFER_BUILD_FUZZERS requires Clang (libFuzzer).")
  endif()
  foreach(ft codec manifest discovery uri)
    add_executable(xfer_fuzz_${ft} fuzz/fuzz_${ft}.c)
    set_target_properties(xfer_fuzz_${ft} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_include_directories(xfer_fuzz_${ft} PRIVATE
      "${PROJECT_SOURCE_DIR}/include"
      "${PROJECT_BINARY_DIR}/generated/include"
      "${PROJECT_SOURCE_DIR}/src/internal"
    )
    target_compile_definitions(xfer_fuzz_${ft} PRIVATE XFER_STATIC)
    target_compile_options(xfer_fuzz_${ft} PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
    target_link_options(xfer_fuzz_${ft} PRIVATE -fsanitize=fuzzer,address,undefined)
    if(XFER_SYSTEM_LIBS)
      target_link_libraries(xfer_fuzz_${ft} PRIVATE xfer_core ${XFER_SYSTEM_LIBS} m)
    else()
      target_link_libraries(xfer_fuzz_${ft} PRIVATE xfer_core xfer_xxhash_obj
        $<$<BOOL:${XFER_ENABLE_LZ4}>:xfer_lz4_obj>
        $<$<BOOL:${XFER_ENABLE_CRYPTO}>:xfer_monocypher_obj> m)
    endif()
  endforeach()
endif()
