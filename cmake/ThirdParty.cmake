# ThirdParty.cmake — the libraries behind polycore.
#
# Each library lives in a git submodule under extern/ and is built here from an
# explicit source list; none of the upstream build systems is run (they demand
# CMake 4, a system Eigen, their own nested submodules, precompiled headers, or
# — s7 — have none).  All targets
#   * keep their own language level and compile with warnings off — it is not
#     our code;
#   * use the framework's Eigen (`Eigen3::Eigen`), the only Eigen in the build;
#   * get the framework's exception and SIMD flags, which under Emscripten must
#     be the same in every translation unit (see AfFlags.cmake);
#   * are compiled without floating-point contraction (fused multiply-add), so
#     that arm64, x86-64 and WebAssembly builds compute the same numbers.  This
#     matters twice here: the meshes of the curved domains depend on the last
#     bit, and so do a few sign tests of the Scheme code (docs/porting.md).
#
# Targets: ph_libgeom, ph_openmesh, ph_triangle, ph_libcdgbs,
#          ph_libcdgbs_reference, ph_s7.
# (The same recipe as applet-multisided's cmake/ThirdParty.cmake, for the same
# commits of libgeom, OpenMesh, Triangle and libcdgbs.)

include_guard(GLOBAL)

set(PH_EXTERN "${PROJECT_SOURCE_DIR}/extern")
foreach(module libgeom libcdgbs libcdgbs-reference OpenMesh triangle s7)
  if(NOT EXISTS "${PH_EXTERN}/${module}/.git")
    message(FATAL_ERROR
      "extern/${module} is missing: run `git submodule update --init` (not --recursive).")
  endif()
endforeach()

# The framework's exception and SIMD settings (which must match everywhere),
# without its language level; no warnings; and no fused multiply-adds.
add_library(ph_thirdparty_flags INTERFACE)
target_link_libraries(ph_thirdparty_flags INTERFACE af_abi_flags)
target_compile_options(ph_thirdparty_flags INTERFACE
  $<IF:$<BOOL:${MSVC}>,/w,-w;-ffp-contract=off>)
target_compile_definitions(ph_thirdparty_flags INTERFACE
  $<$<BOOL:${WIN32}>:NOMINMAX;_USE_MATH_DEFINES>)

# ph_third_party(<target> <dir> SOURCES <file>... [INCLUDE <dir>...] [FORCE_INCLUDE <header>...])
#
# A static C++17 library from files relative to <dir> (or absolute).  INCLUDE
# directories are public and marked SYSTEM, so the headers stay silent in our
# own warning-enabled code too.  FORCE_INCLUDE names standard headers that the
# sources use without including them.
function(ph_third_party target dir)
  cmake_parse_arguments(ARG "" "" "SOURCES;INCLUDE;FORCE_INCLUDE" ${ARGN})
  add_library(${target} STATIC)
  foreach(source ${ARG_SOURCES})
    cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${dir}")
    target_sources(${target} PRIVATE "${source}")
  endforeach()
  set_target_properties(${target} PROPERTIES
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
  target_include_directories(${target} SYSTEM PUBLIC ${ARG_INCLUDE})
  target_link_libraries(${target} PRIVATE ph_thirdparty_flags)
  foreach(header ${ARG_FORCE_INCLUDE})
    target_compile_options(${target} PRIVATE
      "$<IF:$<BOOL:${MSVC}>,/FI${header},SHELL:-include ${header}>")
  endforeach()
endfunction()

# --- libgeom: vectors, B-spline curves and surfaces (MIT) ---------------------
ph_third_party(ph_libgeom "${PH_EXTERN}/libgeom"
  INCLUDE "${PH_EXTERN}/libgeom"
  FORCE_INCLUDE iterator
  SOURCES bspline.cc matrix2x2.cc matrix3x3.cc trimesh.cc vector.cc)

# --- OpenMesh: the halfedge mesh of libcdgbs (BSD-3-Clause) --------------------
# Only the kernel and connectivity of OpenMesh/Core; neither its IO module nor
# OpenMesh/Tools is needed.
ph_third_party(ph_openmesh "${PH_EXTERN}/OpenMesh/src/OpenMesh/Core"
  INCLUDE "${PH_EXTERN}/OpenMesh/src"
  SOURCES
    Mesh/ArrayKernel.cc Mesh/BaseKernel.cc Mesh/PolyConnectivity.cc Mesh/TriConnectivity.cc
    System/omstream.cc Utils/BaseProperty.cc)
target_compile_definitions(ph_openmesh PUBLIC OM_STATIC_BUILD)

# --- Triangle: constrained Delaunay meshing -----------------------------------
# libigl's C++ port of J. R. Shewchuk's Triangle.  NOT free software: see
# LICENSES/Triangle.txt.  Its robust predicates rely on exact IEEE double
# arithmetic: no fused multiply-add (-ffp-contract=off), never -ffast-math.
# This port's triexit() throws std::runtime_error instead of calling exit().
# Used by libcdgbs (the patch domains) and by polycore itself (the faces of
# the cage, which may have holes).
ph_third_party(ph_triangle "${PH_EXTERN}/triangle"
  INCLUDE "${PH_EXTERN}/triangle"
  SOURCES triangle.cpp)
target_compile_definitions(ph_triangle PRIVATE TRILIBRARY ANSI_DECLARATORS NO_TIMER)
if(MSVC)
  target_compile_options(ph_triangle PRIVATE /fp:strict)
else()
  target_compile_options(ph_triangle PRIVATE -ffp-contract=off -fno-fast-math)
endif()

# --- libcdgbs: Generalized B-spline patches over curved domains ----------------
# Everything in src/ except the command-line example (Example.cpp) and
# WriteOBJ.cpp, which cmake/libcdgbs_no_obj_writer.cc replaces to keep
# OpenMesh's IO module out of the build.  Upstream builds with a precompiled
# header (<Eigen/Core>, OpenMesh's MeshIO.hh) that happened to provide the
# standard headers force-included here.
ph_third_party(ph_libcdgbs "${PH_EXTERN}/libcdgbs/src"
  INCLUDE "${PH_EXTERN}/libcdgbs/include"
  FORCE_INCLUDE vector numeric iomanip
  SOURCES
    BaseRefinement.cpp ConstrainedRibbon.cpp EvalBiharmonic.cpp GeomUtil.cpp
    LocalParameterization.cpp LoopFlattener.cpp MatrixUtil.cpp MedialTemplate.cpp Mesh.cpp
    PeriodicBSpline.cpp PeriodicRibbon.cpp ReadCGB.cpp ReadGBP.cpp ReadGBS.cpp ReadMGBS.cpp
    ReadMLP.cpp ReadNGBS.cpp RibbonConstraints.cpp SurfGBS.cpp TemplateBlends.cpp
    TemplateControl.cpp TemplateDomain.cpp TemplateLattice.cpp TemplatePatch.cpp
    TemplateSubdivision.cpp TriangleWrapper.cpp WriteMGBS.cpp
    "${PROJECT_SOURCE_DIR}/cmake/libcdgbs_no_obj_writer.cc")
target_link_libraries(ph_libcdgbs
  PUBLIC ph_libgeom ph_openmesh Eigen3::Eigen
  PRIVATE ph_triangle)

# --- libcdgbs once more: the version the original program was written against --
# Commit 9c78f0b (January 2026), so that the applet can show the surfaces of
# the original to the bit (poly::CdgbsLibrary::Reference; docs/porting.md
# says what has changed in the library since).  Two versions of one library
# in one program would define the same symbols, so this one is compiled with
# its namespaces renamed — `libcdgbs`, `GeomUtil`, `MatrixUtil` — and the
# functions it has outside of them (the list below; if a later commit of
# either version adds one, the link fails with "duplicate symbol" and the
# name belongs here).  The definitions are PUBLIC: whoever
# includes these headers (polycore/src/cdgbs_reference.cc, and nothing else)
# must see the same names.  #include <libcdgbs/...> is not affected: macros
# are not replaced inside the name of a header.  libgeom, OpenMesh, Triangle
# and Eigen are shared with the current version; both use the same commits.
ph_third_party(ph_libcdgbs_reference "${PH_EXTERN}/libcdgbs-reference/src"
  INCLUDE "${PH_EXTERN}/libcdgbs-reference/include"
  FORCE_INCLUDE vector numeric iomanip
  SOURCES
    EvalBiharmonic.cpp GeomUtil.cpp LocalParameterization.cpp LoopFlattener.cpp MatrixUtil.cpp
    Mesh.cpp PeriodicBSpline.cpp ReadCGB.cpp ReadGBP.cpp ReadGBS.cpp ReadMGBS.cpp ReadMLP.cpp
    ReadNGBS.cpp SurfGBS.cpp TriangleWrapper.cpp WriteMGBS.cpp
    "${PROJECT_SOURCE_DIR}/cmake/libcdgbs_no_obj_writer.cc")
set(ph_reference_renames "")
foreach(name libcdgbs GeomUtil MatrixUtil sampleInterval cross2D intersect2DLines
             simpson trapezoid arclength getLength closestPointTriangle)
  list(APPEND ph_reference_renames "${name}=${name}_reference")
endforeach()
target_compile_definitions(ph_libcdgbs_reference PUBLIC ${ph_reference_renames})
target_link_libraries(ph_libcdgbs_reference
  PUBLIC ph_libgeom ph_openmesh Eigen3::Eigen
  PRIVATE ph_triangle)

# --- s7: the Scheme interpreter that runs the construction (0-clause BSD) ------
# One C file.  It is built without everything that reaches outside of the
# interpreter, which is what makes the same build work in a browser:
#   WITH_C_LOADER=0       no dlopen() of compiled extensions;
#   WITH_SYSTEM_EXTRAS=0  no (system ...), (getenv ...), directory access.
# s7's own R7RS layer (r7rs.scm) cannot be used: it compiles C glue with the
# system's C compiler at run time.  What the construction needs of R7RS is
# provided by polycore instead (polycore/src/scheme_prelude.hh).
#
# No fused multiply-add here either: molihua.scm decides a few things by the
# sign of numbers that are zero up to rounding, and without contraction s7
# rounds like Guile, the interpreter the original was developed with — and
# like itself on every platform.
add_library(ph_s7 STATIC "${PH_EXTERN}/s7/s7.c")
set_target_properties(ph_s7 PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_include_directories(ph_s7 SYSTEM PUBLIC "${PH_EXTERN}/s7")
target_link_libraries(ph_s7 PRIVATE ph_thirdparty_flags)
target_compile_definitions(ph_s7 PRIVATE WITH_C_LOADER=0 WITH_SYSTEM_EXTRAS=0
  # MSVC has no C99 complex numbers.
  $<$<BOOL:${MSVC}>:HAVE_COMPLEX_NUMBERS=0;HAVE_COMPLEX_TRIG=0>)
if(NOT MSVC AND NOT EMSCRIPTEN AND NOT WIN32)
  target_link_libraries(ph_s7 PUBLIC m)
endif()
