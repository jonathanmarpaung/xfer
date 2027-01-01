add_library(xfer_warnings INTERFACE)
include(CheckCCompilerFlag)
if(MSVC)
  target_compile_options(xfer_warnings INTERFACE
    /W4 /permissive- /utf-8 /Zc:__cplusplus
    $<$<BOOL:${XFER_ENABLE_WERROR}>:/WX>
  )
  check_c_compiler_flag("/experimental:c11atomics" XFER_HAS_MSVC_C11_ATOMICS)
  if(XFER_HAS_MSVC_C11_ATOMICS)
    target_compile_options(xfer_warnings INTERFACE $<$<COMPILE_LANGUAGE:C>:/experimental:c11atomics>)
  endif()
else()
  target_compile_options(xfer_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
    -Wformat=2 -Wnull-dereference -Wdouble-promotion
    $<$<BOOL:${XFER_ENABLE_WERROR}>:-Werror>
  )
endif()
