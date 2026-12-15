// Subdivide: the classical recursive subdivision surfaces of a cage, for
// comparison with the patches (Sec. 8.4 of the paper).
//
// Catmull-Clark and Doo-Sabin subdivision assume convex faces: the centroid
// of a concave face, or of one with holes, may lie outside it.  Such faces
// are therefore first divided by artificial edges between their own vertices
// (Sec. 3 and Fig. 2 of the paper): into triangles, or into the convex
// polygons that merging those triangles gives.  No vertex is added, so the
// neighbouring faces are not affected.
//
//   poly::PolyMesh base = poly::convexFaces(design.vertices, design.faces, poly::FaceSplit::ConvexParts);
//   poly::PolyMesh fine = poly::subdivide(base, poly::SubdivisionScheme::CatmullClark, 3);
//   poly::Surface surface = poly::triangulate(fine);
#pragma once

#include "poly/design.hh"
#include "poly/surface.hh"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace poly {

/// "No face": the origin of the faces of a Doo-Sabin mesh that come from an
/// edge or a vertex.
inline constexpr Index kNoFace = Index(-1);

/// A polyhedron with simple polygons as faces.
struct PolyMesh {
  std::vector<Vec3> points;
  /// Each face counter-clockwise seen from outside.
  std::vector<std::vector<Index>> faces;
  /// For every face, the face of the cage it descends from, or kNoFace.
  std::vector<Index> origin;
  /// Empty, or for every face 0 or 1: the corner at which the diagonal starts
  /// that triangulate() divides a quadrilateral by.  Catmull-Clark steps set
  /// it so that the diagonals of a regular region are parallel: the vertices
  /// of the triangles then all have six neighbours, which the estimates of
  /// curvature on the mesh need to be even.
  std::vector<char> diagonal;
};

/// How a face that is not convex, or has holes, is divided.
enum class FaceSplit {
  /// Into triangles: its constrained Delaunay triangulation (Fig. 2a).
  Triangles,
  /// Into convex polygons: the triangles, merged across their common edges
  /// as long as the result is convex (Fig. 2b).
  ConvexParts,
};
/// "triangles" / "convex", for options and scripts; faceSplitOf throws Error.
const char* keyOf(FaceSplit split);
FaceSplit faceSplitOf(std::string_view key);

enum class SubdivisionScheme {
  /// Catmull & Clark 1978: bicubic B-splines away from extraordinary points.
  CatmullClark,
  /// Doo & Sabin 1978: biquadratic B-splines, with the original weights.
  DooSabin,
};
/// "catmull-clark" / "doo-sabin"; subdivisionSchemeOf throws Error.
const char* keyOf(SubdivisionScheme scheme);
SubdivisionScheme subdivisionSchemeOf(std::string_view key);

namespace limits {
inline constexpr int kMinSubdivisionLevel = 0, kMaxSubdivisionLevel = 6;
/// subdivide() stops before the step that would give more faces than this.
inline constexpr std::size_t kMaxSubdivisionFaces = 400000;
}  // namespace limits

/// The cage with its convex faces as they are and the others divided.
/// Throws Error for a face that cannot be triangulated.
PolyMesh convexFaces(std::span<const Vec3> vertices, std::span<const Loops> faces, FaceSplit split);

/// The edges of a mesh between two faces of the same origin: after
/// convexFaces(), the artificial edges.  Each once, as two point indices.
std::vector<std::array<Index, 2>> dividingEdges(const PolyMesh& mesh);

/// One step of subdivision.  The mesh must be a closed, oriented manifold
/// polyhedron (every edge between exactly two faces that run along it in
/// opposite directions): Error otherwise.
///
/// Catmull-Clark: the points are the vertex points (same indices as the old
/// vertices), then one point per face, then one per edge; every face of n
/// sides gives n quadrilaterals, of its origin.
///
/// Doo-Sabin: one point per corner of every face; every face gives a face of
/// as many sides (of its origin), every edge a quadrilateral and every
/// vertex a face of as many sides as it has edges (of no origin).
PolyMesh catmullClark(const PolyMesh& mesh);
PolyMesh dooSabin(const PolyMesh& mesh);

/// `levels` steps, or fewer: as many as stay within `maxFaces` faces.
/// `done`, if given, receives the number of steps made.
PolyMesh subdivide(const PolyMesh& mesh, SubdivisionScheme scheme, int levels,
                   std::size_t maxFaces = limits::kMaxSubdivisionFaces, int* done = nullptr);

/// The mesh as triangles, each face a fan around its first vertex (a
/// quadrilateral: see PolyMesh::diagonal) — right for convex faces, which those of convexFaces() and of the subdivision of
/// such a mesh are.  Surface::triangleFace has the origins (kNoFace too).
Surface triangulate(const PolyMesh& mesh);

}  // namespace poly
