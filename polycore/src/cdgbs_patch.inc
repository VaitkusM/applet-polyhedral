// The evaluation of one patch by libcdgbs.  This file is compiled twice, once
// against each of the two versions of the library the applet contains (see
// surface.hh, SurfaceOptions::library, and cmake/ThirdParty.cmake):
//
//   cdgbs_current.cc     extern/libcdgbs            -> detail::evaluateWithCurrent
//   cdgbs_reference.cc   extern/libcdgbs-reference  -> detail::evaluateWithReference
//
// which define POLY_CDGBS_EVALUATE as the name of the function, and
// POLY_CDGBS_REFERENCE for the older library.  The call is the one of the
// original viewer (molihua/viewer/ph-gb.cc, PHGB::updateBaseMesh): the same
// ribbons, the same parameters.
#include "cdgbs.hh"

#include <libcdgbs/SurfGBS.hpp>

#include <cmath>
#include <iostream>
#include <sstream>

namespace poly::detail {

namespace {

// libcdgbs reports on std::cout and std::cerr.  While one of these exists,
// what it prints is kept out of the terminal and of the browser's console;
// what it wrote to std::cerr is kept as the reason of a failure.
class Quiet {
public:
  Quiet() : cout_(std::cout.rdbuf(&discarded_)), cerr_(std::cerr.rdbuf(&messages_)) {}
  ~Quiet() {
    std::cout.rdbuf(cout_);
    std::cerr.rdbuf(cerr_);
  }
  Quiet(const Quiet&) = delete;
  Quiet& operator=(const Quiet&) = delete;

  // The last line written to std::cerr.
  std::string lastMessage() const {
    std::string text = messages_.str();
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    const auto line = text.find_last_of('\n');
    return line == std::string::npos ? text : text.substr(line + 1);
  }

private:
  std::stringbuf discarded_;
  std::stringbuf messages_;
  std::streambuf *cout_, *cerr_;
};

}  // namespace

PatchSurface POLY_CDGBS_EVALUATE(const std::vector<std::vector<Ribbon>>& loops, double edgeLength,
                                 const SurfaceOptions& options) {
  using libcdgbs::SurfGBS;
  PatchSurface result;
  // (libcdgbs does not survive a patch without sides, or with fewer than
  // three around its outside.)
  if (loops.empty() || loops[0].size() < 3) {
    result.error = "the face has fewer than three ribbons";
    return result;
  }
  for (const auto& loop : loops) {
    if (loop.empty()) {
      result.error = "a hole of the face has no ribbons";
      return result;
    }
  }
  if (!(edgeLength > 0) || !std::isfinite(edgeLength)) {
    result.error = "the model has no size";
    return result;
  }

  // A ribbon as a Bezier surface of degree (d, 1), control points column by
  // column: first row, second row of each.
  std::vector<std::vector<SurfGBS::Ribbon>> ribbons(loops.size());
  for (std::size_t l = 0; l < loops.size(); ++l) {
    for (const Ribbon& ribbon : loops[l]) {
      if (!ribbon.finite()) {
        result.error = "a ribbon of the face is not finite (a degenerate configuration)";
        return result;
      }
      Geometry::PointVector points;
      for (std::size_t j = 0; j < ribbon.boundary.size(); ++j) {
        points.emplace_back(ribbon.boundary[j].x(), ribbon.boundary[j].y(), ribbon.boundary[j].z());
        points.emplace_back(ribbon.inner[j].x(), ribbon.inner[j].y(), ribbon.inner[j].z());
      }
      ribbons[l].emplace_back(ribbon.degree(), 1, points);
    }
  }

  SurfGBS::InputParams params(edgeLength,
                              /* merge_smooth_corners */ options.concaveBSpline,
                              /* deform_value */ options.reparameterization,
                              /* restrict_params */ options.restricted,
                              /* c1_merge */ options.c1Merge,
                              /* global_inner_loop_scale */ options.automaticLoopScale ? -1.0 : options.loopScale,
                              /* use_h_widths */ options.crossReparameterization,
                              /* arclength_sampling */ true,
                              /* merge_inner_c1 */ options.c1InnerMerge,
                              /* ribbon_init_placement */ false);

#ifndef POLY_CDGBS_REFERENCE
  // (The reference library has no such choice: it blends the old way.)
  params.base_refined_mu = options.baseRefinedWeights;
#endif

  libcdgbs::Mesh mesh;
  SurfGBS surf;
  const Quiet quiet;
  // The steps of SurfGBS::load_ribbons_and_evaluate(), which the original
  // called — one by one, because that function drops what they return, and a
  // step that fails leaves a mesh that is not a surface.
  const char* failed = nullptr;
  try {
    surf.load_ribbons(ribbons, params);
    if (!surf.compute_domain_boundary()) failed = "the boundary of the domain";
    else if (!surf.compute_domain_mesh()) failed = "the mesh of the domain";
    else if (!surf.compute_local_parameters()) failed = "the parameterization";
    else if (!surf.compute_blend_functions()) failed = "the blending functions";
    else if (!surf.evaluate_mesh(mesh, true, options.biharmonic ? SurfGBS::BIHARMONIC : SurfGBS::GBS))
      failed = "the surface";
  } catch (const std::exception& error) {
    // Triangle (in the port used here) and the solvers report by throwing.
    result.error = std::string("the patch could not be evaluated (") + error.what() + ")";
    return result;
  }
  if (failed || mesh.n_faces() == 0) {
    result.error = std::string("libcdgbs could not compute ") + (failed ? failed : "the surface");
    if (const std::string message = quiet.lastMessage(); !message.empty()) result.error += ": " + message;
    return result;
  }

  result.mesh.points.reserve(mesh.n_vertices());
  for (auto v : mesh.vertices()) {
    const auto& p = mesh.point(v);
    result.mesh.points.emplace_back(p[0], p[1], p[2]);
  }
  for (const Vec3& p : result.mesh.points) {
    if (!p.allFinite()) {
      result.mesh = {};
      result.error = "the patch has points that are not finite";
      return result;
    }
  }
  result.mesh.triangles.reserve(mesh.n_faces());
  for (auto f : mesh.faces()) {
    std::array<Index, 3> triangle{};
    std::size_t corner = 0;
    for (auto v : f.vertices())
      if (corner < 3) triangle[corner++] = Index(v.idx());
    result.mesh.triangles.push_back(triangle);
  }
  // The surface mesh is the domain mesh with other positions.
  if (surf.meshDomain.n_vertices() == mesh.n_vertices()) {
    result.domain.reserve(mesh.n_vertices());
    for (auto v : surf.meshDomain.vertices()) {
      const auto& p = surf.meshDomain.point(v);
      result.domain.emplace_back(p[0], p[1], 0.0);
    }
  }
  return result;
}

}  // namespace poly::detail
