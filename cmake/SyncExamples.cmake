cmake_minimum_required(VERSION 3.19)

foreach(argument SOURCE DESTINATION BUILD_ROOT)
    if(NOT DEFINED ${argument} OR "${${argument}}" STREQUAL "")
        message(FATAL_ERROR "Missing ${argument} for example synchronization")
    endif()
    if(NOT IS_ABSOLUTE "${${argument}}")
        message(FATAL_ERROR "${argument} must be an absolute path")
    endif()
endforeach()

# Resolve paths before removing anything. Never touch the source, a directory
# outside this build, or a symbolic link in place of the bundled examples.
file(REAL_PATH "${SOURCE}" source_path)
file(REAL_PATH "${DESTINATION}" destination_path)
file(REAL_PATH "${BUILD_ROOT}" build_path)
get_filename_component(destination_name "${DESTINATION}" NAME)
if(WIN32)
    string(TOLOWER "${source_path}" source_path)
    string(TOLOWER "${destination_path}" destination_path)
    string(TOLOWER "${build_path}" build_path)
endif()
string(FIND "${destination_path}/" "${build_path}/" inside_build)
string(FIND "${source_path}/" "${destination_path}/" source_inside_destination)
string(FIND "${destination_path}/" "${source_path}/" destination_inside_source)
if(NOT destination_name STREQUAL "examples"
   OR NOT inside_build EQUAL 0
   OR destination_path STREQUAL build_path
   OR source_inside_destination EQUAL 0
   OR destination_inside_source EQUAL 0
   OR IS_SYMLINK "${DESTINATION}")
    message(FATAL_ERROR "Refusing unsafe example synchronization destination: ${DESTINATION}")
endif()

if(EXISTS "${SOURCE}" AND NOT IS_DIRECTORY "${SOURCE}")
    message(FATAL_ERROR "The example source is not a directory: ${SOURCE}")
endif()

file(REMOVE_RECURSE "${DESTINATION}")
file(MAKE_DIRECTORY "${DESTINATION}")
if(IS_DIRECTORY "${SOURCE}")
    file(COPY "${SOURCE}/" DESTINATION "${DESTINATION}")
endif()
