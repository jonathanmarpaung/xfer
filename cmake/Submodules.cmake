function(xfer_ensure_dep name sentinel_rel)
  if(XFER_USE_SYSTEM_DEPS)
    return()
  endif()
  set(sentinel "${CMAKE_CURRENT_SOURCE_DIR}/third_party/${sentinel_rel}")
  if(EXISTS "${sentinel}")
    return()
  endif()
  if(XFER_AUTO_SUBMODULE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    find_package(Git REQUIRED)
    execute_process(
      COMMAND "${GIT_EXECUTABLE}" ls-files --error-unmatch "third_party/${name}"
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
      RESULT_VARIABLE tracked_res
      OUTPUT_QUIET ERROR_QUIET
    )
    if(tracked_res EQUAL "0")
      execute_process(
        COMMAND "${GIT_EXECUTABLE}" submodule update --init "third_party/${name}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE res
      )
      if(NOT res EQUAL "0")
        message(FATAL_ERROR "Failed to initialize git submodule third_party/${name}.")
      endif()
    endif()
  endif()
  if(NOT EXISTS "${sentinel}")
    message(FATAL_ERROR
      "Missing dependency '${name}' (expected third_party/${sentinel_rel}).\n"
      "Git clone: git submodule update --init --recursive\n"
      "Source ZIP / unregistered submodule: ./scripts/bootstrap_deps.sh (Linux) or .\\scripts\\bootstrap_deps.ps1 (Windows)."
    )
  endif()
endfunction()
