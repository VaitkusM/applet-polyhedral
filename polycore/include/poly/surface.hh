// Surface: the multi-sided patches of a design, as triangle meshes.
//
// Every face of the cage becomes one patch, interpolating the ribbons of its
// sides: a Generalized B-spline (GBS) patch over a curved domain, evaluated
// by libcdgbs.  A face with holes gives a patch with holes; consecutive
// sides that meet smoothly at a concave corner of the face are merged into
// one B-spline side.  (Sec. 6.2, Sec. 7 and the Appendix of the paper.)
//
//   const double edge = poly::targetEdgeLength(design, options.resolution);
//   poly::PatchSurface patch = poly::evaluatePatch(design.ribbons[f], edge, options);
//   poly::Surface whole = poly::mergePatches(patches);
#pragma once

#include "poly/design.hh"

#include <af/geom/mesh.hh>

#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poly {

/// The applet contains libcdgbs twice (docs/porting.md has what differs):
enum class CdgbsLibrary {
  /// The current version (extern/libcdgbs): with the fixes made since.
  Current,
  /// The version the original program was written against, of January 2026
  /// (extern/libcdgbs-reference): the surfaces of the original, to the bit.
  Reference,
};
/// "current" / "reference", for options and scripts; libraryOf throws Error.
const char* keyOf(CdgbsLibrary library);
CdgbsLibrary libraryOf(std::string_view key);

/// How the patches are computed.  The defaults and the limits are those of
/// the original program's option panel; the names in quotes are its labels.
struct SurfaceOptions {
  /// "Resolution": the triangles have edges of about 1 / resolution of the
  /// diagonal of the cage's bounding box.
  int resolution = 100;
  /// "B-Spline concave edges": merge sides that join smoothly (at concave
  /// corners of a face) into one B-spline side.
  bool concaveBSpline = true;
  /// "B-spline reparameterization", in [-1, 1]: how the parameter lines
  /// leave a merged side (libcdgbs: InputParams::deform_value).
  double reparameterization = 0.5;
  /// "Restricted parameterization" (InputParams::restrict_params).
  bool restricted = true;
  /// "C1 ribbon merge" (InputParams::c1_merge).
  bool c1Merge = true;
  /// "C1 ribbon inner merge": treat the sides of a hole as one closed,
  /// periodic side (InputParams::merge_inner_c1).
  bool c1InnerMerge = true;
  /// "Cross-reparameterization" (InputParams::use_h_widths).
  bool crossReparameterization = false;
  /// "Loop scaling factor": the size of the holes in the domain relative to
  /// their development — found automatically, or `loopScale`
  /// (InputParams::global_inner_loop_scale; automatic is passed as -1).
  bool automaticLoopScale = true;
  double loopScale = 0.7;
  /// "Biharmonic surfaces": the biharmonic surface over the same domain and
  /// boundary conditions instead of the GBS patch.
  bool biharmonic = false;
  /// Which libcdgbs evaluates the patches.
  CdgbsLibrary library = CdgbsLibrary::Current;
  /// Current library only; not in the original program: the weights of the control points refined
  /// from those of a base patch (InputParams::base_refined_mu), which
  /// libcdgbs has since made its default.  Off, the patches are blended as
  /// they were when the original was written; see docs/porting.md.
  bool baseRefinedWeights = false;

  bool operator==(const SurfaceOptions&) const = default;
};

namespace limits {
inline constexpr int kMinResolution = 10, kMaxResolution = 1000;
inline constexpr double kMinReparameterization = -1.0, kMaxReparameterization = 1.0;
inline constexpr double kMinLoopScale = 0.1, kMaxLoopScale = 1.0;
}  // namespace limits

/// One evaluated patch.
struct PatchSurface {
  /// The surface; empty if the patch could not be evaluated.
  af::TriMesh mesh;
  /// The domain the patch is defined over, in its plane (z = 0), with the
  /// same triangles: vertex i of `mesh` is the image of domain point i.
  std::vector<Vec3> domain;
  /// Why `mesh` is empty: ribbons that are not finite, or the library's
  /// complaint.  Empty on success.
  std::string error;
};

/// The edge length libcdgbs is asked for at a given resolution.
double targetEdgeLength(const Design& design, int resolution);

/// Evaluate the patch of one face from the ribbons of its loops
/// (Design::ribbons[f]); `edgeLength` is the size of the triangles.  Does
/// not throw: a failure is reported in the result.
PatchSurface evaluatePatch(const std::vector<std::vector<Ribbon>>& loops, double edgeLength,
                           const SurfaceOptions& options);

/// All patches in one mesh, with the vertices on common boundaries welded
/// (points closer than 1e-10 per coordinate are one vertex), so that normals
/// and curvatures are estimated across the boundaries of the patches — which
/// is how their smoothness is judged.
struct Surface {
  af::TriMesh mesh;
  /// For every triangle, the face of the cage whose patch it belongs to.
  std::vector<Index> triangleFace;

  /// The triangles of one face as a mesh of their own, over the same points.
  af::TriMesh faceMesh(std::size_t face) const;
};

/// `patches[f]` is the patch of face f; empty ones are skipped.
Surface mergePatches(std::span<const PatchSurface> patches);

}  // namespace poly
