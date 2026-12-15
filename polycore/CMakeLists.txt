# polycore — the construction, the patches and the file formats.
#
# The public headers (include/poly/) use only the framework's geometry kernel
# types; s7, libcdgbs, libgeom, OpenMesh and Triangle are private to src/.

# The reference libcdgbs and the one file that calls it see the library under
# other names (cmake/ThirdParty.cmake): a library of its own, so that no
# other file of polycore is compiled with those definitions.
add_library(polycore_reference STATIC src/cdgbs_reference.cc)
target_include_directories(polycore_reference PRIVATE include)
target_link_libraries(polycore_reference PRIVATE af_geom af_flags ph_libcdgbs_reference)
af_enable_warnings(polycore_reference)

add_library(polycore STATIC
  src/cdgbs_current.cc
  src/design.cc
  src/export.cc
  src/scheme.cc
  src/subdivide.cc
  src/surface.cc
  src/triangulate.cc)
target_include_directories(polycore PUBLIC include)
target_link_libraries(polycore PUBLIC af_geom PRIVATE ph_s7 ph_libcdgbs polycore_reference ph_triangle)
af_enable_warnings(polycore)
if(NOT MSVC)
  # As for the libraries (cmake/ThirdParty.cmake): no fused multiply-add, so
  # that all platforms compute the same numbers.
  target_compile_options(polycore PRIVATE -ffp-contract=off)
  target_compile_options(polycore_reference PRIVATE -ffp-contract=off)
endif()

if(NOT PH_BUILD_TESTS)
  return()
endif()

# Command-line programs run under node in the browser build (ctest uses
# CMAKE_CROSSCOMPILING_EMULATOR); NODERAWFS gives them the host's files.
function(polycore_program name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE polycore)
  af_enable_warnings(${name})
  target_compile_definitions(${name} PRIVATE
    POLY_DATA_DIR="${PROJECT_SOURCE_DIR}/data"
    POLY_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests"
    POLY_TOOLS_DIR="${PROJECT_SOURCE_DIR}/tools")
  if(EMSCRIPTEN)
    target_link_options(${name} PRIVATE
      -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=4MB)
  endif()
endfunction()

polycore_program(polycli cli/polycli.cc)

polycore_program(polycore_tests
  tests/main.cc
  tests/test_design.cc
  tests/test_reference.cc
  tests/test_scheme.cc
  tests/test_subdivide.cc
  tests/test_surface.cc)
target_link_libraries(polycore_tests PRIVATE doctest::doctest)
add_test(NAME polycore COMMAND polycore_tests)
