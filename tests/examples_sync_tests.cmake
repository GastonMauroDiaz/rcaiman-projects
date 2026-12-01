cmake_minimum_required(VERSION 3.19)

# Each run uses isolated generated fixtures, never the real example projects.
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef run_id)
set(root "${TEST_ROOT}/${run_id}")
set(source "${root}/assets/examples")
set(build "${root}/build")
set(destination "${build}/examples")
file(MAKE_DIRECTORY "${source}/same_name" "${destination}/old_example")
file(WRITE "${source}/same_name/project.yaml" "new example")
file(WRITE "${source}/same_name/stale.txt" "remove me")

function(sync_examples)
    execute_process(COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE=${source}" "-DDESTINATION=${destination}"
        "-DBUILD_ROOT=${build}" -P "${SYNC_SCRIPT}"
        RESULT_VARIABLE result ERROR_VARIABLE error)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Synchronization failed: ${error}")
    endif()
endfunction()

sync_examples()
if(EXISTS "${destination}/old_example" OR NOT EXISTS "${destination}/same_name/project.yaml")
    message(FATAL_ERROR "The destination must mirror the source")
endif()

file(REMOVE "${source}/same_name/stale.txt")
file(WRITE "${source}/same_name/project.yaml" "replacement with the same name")
sync_examples()
file(READ "${destination}/same_name/project.yaml" contents)
if(EXISTS "${destination}/same_name/stale.txt" OR NOT contents STREQUAL "replacement with the same name")
    message(FATAL_ERROR "Replacing an example must update contents and remove stale files")
endif()

set(source "${root}/empty")
file(MAKE_DIRECTORY "${source}")
sync_examples()
file(GLOB remaining "${destination}/*")
if(remaining)
    message(FATAL_ERROR "An empty source must produce an empty destination")
endif()

file(WRITE "${source}/keep.txt" "source must survive")
execute_process(COMMAND "${CMAKE_COMMAND}"
    "-DSOURCE=${source}" "-DDESTINATION=${source}"
    "-DBUILD_ROOT=${build}" -P "${SYNC_SCRIPT}"
    RESULT_VARIABLE refused OUTPUT_QUIET ERROR_QUIET)
if(refused EQUAL 0 OR NOT EXISTS "${source}/keep.txt")
    message(FATAL_ERROR "The source must never be a synchronization destination")
endif()

file(MAKE_DIRECTORY "${root}/outside/examples")
file(WRITE "${root}/outside/examples/keep.txt" "outside must survive")
execute_process(COMMAND "${CMAKE_COMMAND}"
    "-DSOURCE=${source}" "-DDESTINATION=${root}/outside/examples"
    "-DBUILD_ROOT=${build}" -P "${SYNC_SCRIPT}"
    RESULT_VARIABLE refused OUTPUT_QUIET ERROR_QUIET)
if(refused EQUAL 0 OR NOT EXISTS "${root}/outside/examples/keep.txt")
    message(FATAL_ERROR "Synchronization must never remove files outside the build")
endif()
