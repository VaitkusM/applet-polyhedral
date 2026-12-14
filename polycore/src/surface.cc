// The patches (evaluated by libcdgbs: cdgbs_patch.inc) and their merging,
// after the original viewer (molihua/viewer/ph-gb.cc, PHGB::updateBaseMesh).
#include "poly/surface.hh"

#include "cdgbs.hh"

#include <cmath>
#include <map>

namespace poly {

namespace {

// Orders points that differ by more than `eps` in some coordinate; points
// within eps of each other in every coordinate are "equal".  (From the
// original, which has it from OpenMesh's STL reader.)
struct WeldOrder {
  double eps;
  bool operator()(const Vec3& a, const Vec3& b) const {
    if (std::abs(a[0] - b[0]) <= eps) {
      if (std::abs(a[1] - b[1]) <= eps) return a[2] < b[2] - eps;
      return a[1] < b[1] - eps;
    }
    return a[0] < b[0] - eps;
  }
};

}  // namespace

const char* keyOf(CdgbsLibrary library) { return library == CdgbsLibrary::Reference ? "reference" : "current"; }

CdgbsLibrary libraryOf(std::string_view key) {
  if (key == "current") return CdgbsLibrary::Current;
  if (key == "reference") return CdgbsLibrary::Reference;
  throw Error("the libcdgbs version must be \"current\" or \"reference\"");
}

double targetEdgeLength(const Design& design, int resolution) {
  return design.diagonal() / double(resolution > 0 ? resolution : 1);
}

PatchSurface evaluatePatch(const std::vector<std::vector<Ribbon>>& loops, double edgeLength,
                           const SurfaceOptions& options) {
  return options.library == CdgbsLibrary::Reference ? detail::evaluateWithReference(loops, edgeLength, options)
                                                    : detail::evaluateWithCurrent(loops, edgeLength, options);
}

af::TriMesh Surface::faceMesh(std::size_t face) const {
  af::TriMesh part;
  part.points = mesh.points;
  for (std::size_t t = 0; t < mesh.triangles.size(); ++t)
    if (triangleFace[t] == face) part.triangles.push_back(mesh.triangles[t]);
  return part;
}

Surface mergePatches(std::span<const PatchSurface> patches) {
  Surface surface;
  std::map<Vec3, Index, WeldOrder> indexOf(WeldOrder{1e-10});
  for (std::size_t f = 0; f < patches.size(); ++f) {
    const af::TriMesh& patch = patches[f].mesh;
    std::vector<Index> merged(patch.points.size());
    for (std::size_t i = 0; i < patch.points.size(); ++i) {
      const auto [found, isNew] = indexOf.try_emplace(patch.points[i], Index(surface.mesh.points.size()));
      if (isNew) surface.mesh.points.push_back(patch.points[i]);
      merged[i] = found->second;
    }
    for (const auto& triangle : patch.triangles) {
      const std::array<Index, 3> t{merged[triangle[0]], merged[triangle[1]], merged[triangle[2]]};
      if (t[0] == t[1] || t[1] == t[2] || t[2] == t[0]) continue;  // collapsed by the welding
      surface.mesh.triangles.push_back(t);
      surface.triangleFace.push_back(Index(f));
    }
  }
  return surface;
}

}  // namespace poly
