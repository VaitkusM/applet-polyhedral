# applet-polyhedral — polyhedral design with ribbon-based multi-sided patches,
# in the browser and on the desktop.
#
# Targets
#   polycore            the construction (run by an embedded Scheme interpreter),
#                       the patches and the file formats; no graphics
#                       (see polycore/include/poly/)
#   polycli             command-line tool: cage in, ribbons / mesh out   (polycore/cli)
#   polycore_tests      unit tests, run by ctest                         (polycore/tests)
#   applet-polyhedral   the applet                                       (src/)
#
# Build:  cmake --preset native && cmake --build --preset native && ctest --preset native
#         (and the same with `web` after `source extern/applet-framework/tools/env.sh`)

cmake_minimum_required(VERSION 3.24)
project(applet-polyhedral VERSION 0.1.0 LANGUAGES C CXX)

option(PH_BUILD_TESTS "Build polycore's unit tests and command-line tool" ON)

# The framework is a git submodule; point AF_FRAMEWORK_DIR elsewhere to build
# against a local checkout while developing both together.
set(AF_FRAMEWORK_DIR "${PROJECT_SOURCE_DIR}/extern/applet-framework" CACHE PATH
    "applet-framework source directory")
if(NOT EXISTS "${AF_FRAMEWORK_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "extern/ is empty: run `git submodule update --init` (not --recursive).")
endif()
set(AF_BUILD_TESTS OFF CACHE BOOL "" FORCE)      # the framework tests itself in its own CI
set(AF_FETCH_DOCTEST ${PH_BUILD_TESTS} CACHE BOOL "" FORCE)   # ... but polycore's tests need doctest
set(AF_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

# The framework defines Eigen3::Eigen (the one Eigen of this build), doctest,
# af_flags, af_geom, af and af_add_applet().
add_subdirectory("${AF_FRAMEWORK_DIR}" applet-framework)
include(cmake/ThirdParty.cmake)

if(PH_BUILD_TESTS)
  enable_testing()
endif()
add_subdirectory(polycore)

# The cages that come with the applet (data/models), as a list the applet can
# offer: a browser build has no directory to look into.  Written anew only
# when the list changes.
file(GLOB sample_files CONFIGURE_DEPENDS RELATIVE "${PROJECT_SOURCE_DIR}/data/models"
     "${PROJECT_SOURCE_DIR}/data/models/*.obj")
list(SORT sample_files)
set(samples "// Written by CMakeLists.txt from data/models: do not edit.\n#pragma once\n\nnamespace ph {\n\n")
string(APPEND samples "inline constexpr const char* kSamples[] = {\n")
foreach(sample ${sample_files})
  string(APPEND samples "    \"${sample}\",\n")
endforeach()
string(APPEND samples "};\n\n// The model the applet starts with: the teaser of the paper.\n")
string(APPEND samples "inline constexpr const char* kDefaultSample = \"teaser.obj\";\n\n}  // namespace ph\n")
file(WRITE "${PROJECT_BINARY_DIR}/generated/samples.hh.new" "${samples}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E copy_if_different
  "${PROJECT_BINARY_DIR}/generated/samples.hh.new" "${PROJECT_BINARY_DIR}/generated/samples.hh")

# The licence notices of everything the applet is built from, in one file
# that is published beside the page (the About window of the applet points to
# it).  Written anew only when its text changes.
set(notices "applet-polyhedral\n\n")
string(APPEND notices
  "NOT FREE FOR COMMERCIAL USE.  The patch domains are meshed by Triangle\n"
  "(J. R. Shewchuk), which is free for private, research and institutional\n"
  "use and may be distributed as part of a commercial system only by\n"
  "arrangement with its author; see its notice below.\n\n"
  "The applet's own code is under the MIT licence.  It is built from, and\n"
  "contains, the components whose notices follow.\n")
foreach(notice LICENSE LICENSES/molihua.txt LICENSES/applet-framework.txt
               LICENSES/framework-components.txt LICENSES/s7.txt LICENSES/libcdgbs.txt
               LICENSES/libgeom.txt LICENSES/OpenMesh.txt LICENSES/Eigen.txt LICENSES/Triangle.txt)
  file(READ "${PROJECT_SOURCE_DIR}/${notice}" text)
  string(APPEND notices "\n\n======================================================================\n"
                        "${notice}\n"
                        "======================================================================\n\n${text}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/${notice}")
endforeach()
file(WRITE "${PROJECT_BINARY_DIR}/generated/licenses.txt.new" "${notices}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E copy_if_different
  "${PROJECT_BINARY_DIR}/generated/licenses.txt.new" "${PROJECT_BINARY_DIR}/generated/licenses.txt")

if(AF_BUILD_GUI)
  af_add_applet(applet-polyhedral
    TITLE "Polyhedral design"
    SOURCES src/main.cc src/model.cc src/display.cc src/interface.cc src/commands.cc
    DATA data
    # Published beside the page: the notices, and a page that shows how the
    # applet is embedded in another one (docs/embedding.md).
    FILES "${PROJECT_BINARY_DIR}/generated/licenses.txt" web/embed-demo.html web/embed-poster.png
    LIBS polycore)
  target_include_directories(applet-polyhedral PRIVATE "${PROJECT_BINARY_DIR}/generated")
endif()
