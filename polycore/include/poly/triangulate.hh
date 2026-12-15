// Triangulation of planar polygons with holes: the faces of the cage and of
// the auxiliary polyhedron, for display.
#pragma once

#include "poly/design.hh"

#include <af/geom/mesh.hh>

#include <array>
#include <span>
#include <vector>

namespace poly {

/// Append the triangles of a face to `mesh`.  `face` holds the outer loop and
/// the holes as indices into mesh.points, the outer loop counter-clockwise
/// seen from the side its triangles are to face.  The face should be planar;
/// a slightly warped one is triangulated in its mean plane.  The
/// triangulation (a conforming Delaunay one, by Triangle) may add points in
/// the interior of the face: they are appended to mesh.points.
/// Throws Error for a face that cannot be triangulated (fewer than three
/// vertices, no area, crossing edges).
void addTriangulatedFace(af::TriMesh& mesh, const Loops& face);

/// The triangles of a face that has only the vertices of the face as corners
/// (its constrained Delaunay triangulation): indices into `points`, counter-
/// clockwise as the outer loop.  Throws Error as addTriangulatedFace does.
std::vector<std::array<Index, 3>> triangulateFaceVertices(std::span<const Vec3> points, const Loops& face);

/// The faces of a polyhedron over `points` as one mesh.  Faces that cannot
/// be triangulated are left out.  The first points.size() points of the
/// result are `points`.
af::TriMesh triangulatePolyhedron(std::span<const Vec3> points, std::span<const Loops> faces);

}  // namespace poly
