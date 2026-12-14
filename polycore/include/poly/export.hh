// Export: the files the original tool chain wrote (run.scm, mgbs2obj,
// obj2stl.awk), as text.
#pragma once

#include "poly/design.hh"

#include <af/geom/mesh.hh>

#include <string>
#include <string_view>

namespace poly {

/// A mesh as a Wavefront OBJ file: `v` and `f` lines.
std::string meshToObj(const af::TriMesh& mesh);

/// A mesh as an ASCII STL file, one facet per triangle with its normal
/// (degenerate triangles get the zero normal).
std::string meshToStl(const af::TriMesh& mesh, std::string_view name = "model");

/// The offset polygons / the chamfers as OBJ polygons over the offset
/// vertices, and the control nets of the ribbons as OBJ lines — written by
/// the script (`show-offsets`, `show-chamfers`, `show-controls`).  `face` >= 0
/// restricts the output to one face.  Throw SchemeError or Error.
std::string offsetsToObj(Designer& designer, long face = -1);
std::string chamfersToObj(Designer& designer, long face = -1);
std::string controlsToObj(Designer& designer, long face = -1);

}  // namespace poly
