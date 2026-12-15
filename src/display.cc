// From a design and its surface to the objects of the scene.  What is drawn,
// and in which colours, follows the original viewer (molihua/viewer/ph-gb.cc,
// PHGB::draw).
#include "polyhedral.hh"

#include <poly/subdivide.hh>
#include <poly/triangulate.hh>

#include <af/geom/color.hh>
#include <af/geom/curvature.hh>

#include <algorithm>
#include <set>

namespace ph {

namespace {

// A point of a Bezier curve (de Casteljau).
af::Vec3 bezier(std::vector<af::Vec3> points, double u) {
  for (std::size_t k = 1; k < points.size(); ++k)
    for (std::size_t i = 0; i + k < points.size(); ++i) points[i] = (1 - u) * points[i] + u * points[i + 1];
  return points.front();
}

// A point of a ribbon: the Bezier curves of its two rows at `s`, and between
// them linearly at `h` (0 on the boundary, 1 on the inner row).
af::Vec3 ribbonPoint(const poly::Ribbon& ribbon, double s, double h) {
  return (1 - h) * bezier(ribbon.boundary, s) + h * bezier(ribbon.inner, s);
}

}  // namespace

long Polyhedral::shownFace() const { return display_.onePatch ? long(display_.face) : -1; }

void Polyhedral::createObjects() {
  // Drawing order: opaque things first, the translucent chamfers last.
  surfaceObject_ = scene.add<af::MeshObject>("surface");
  cageSolid_ = scene.add<FlatMesh>("cage polyhedron");
  cageSolid_->color = look::kCageSurface;
  auxiliarySolid_ = scene.add<FlatMesh>("auxiliary polyhedron");
  auxiliarySolid_->color = look::kAuxiliary;
  cageNet_ = scene.add<CageNet>("cage");
  cageNet_->color = look::kCageNet;
  dividingLines_ = scene.add<af::LinesObject>("dividing edges");
  dividingLines_->color = look::kDividingEdges;
  dividingLines_->width = look::kDividingWidth;
  offsetLines_ = scene.add<af::LinesObject>("offsets");
  offsetLines_->color = look::kOffsets;
  boundaryLines_ = scene.add<af::LinesObject>("boundaries");
  boundaryLines_->color = look::kBoundaries;
  ribbonLines_ = scene.add<ColoredLines>("ribbons");
  chamferLines_ = scene.add<af::LinesObject>("chamfers");
  chamferLines_->color = look::kChamfers;
  miscLines_ = scene.add<af::LinesObject>("lines of the script");
  miscLines_->color = look::kMiscLines;
  chamferSolid_ = scene.add<FlatMesh>("chamfer surfaces");
  chamferSolid_->color = look::kChamfers;
  chamferSolid_->opacity = look::kChamferOpacity;
  for (af::LinesObject* lines : {static_cast<af::LinesObject*>(cageNet_.get()), offsetLines_.get(),
                                 boundaryLines_.get(), chamferLines_.get(), miscLines_.get()})
    lines->width = look::kLineWidth;
  ribbonLines_->width = look::kLineWidth;

  domainLines_ = domainScene_.add<af::LinesObject>("domain");
  domainLines_->color = look::kDomainLines;
  domainLines_->width = look::kDomainLineWidth;
  domainView_.flat = true;
  domainView_.camera.orthographic = true;
  domainView_.camera.lookAlong({0, 0, -1}, {0, 1, 0});
  domainStyle_.solidMarkers = false;
}

void Polyhedral::showDesign() {
  static const poly::Design kNothing;
  const poly::Design& design = designer_ ? designer_->design() : kNothing;
  // (The script, or the console, may have replaced the cage by a smaller one.)
  if (display_.face >= design.faces.size()) display_.face = 0;
  cageNet_->setCage(design.vertices, design.faces);
  cageSolid_->setMesh(poly::triangulatePolyhedron(design.vertices, design.faces));
  auxiliarySolid_->setMesh(design.complete ? poly::triangulatePolyhedron(design.offsetVertices, design.auxiliaryFaces)
                                           : af::TriMesh{});
  showDetails();
}

void Polyhedral::showDetails() {
  offsetLines_->clear();
  boundaryLines_->clear();
  ribbonLines_->clear();
  chamferLines_->clear();
  miscLines_->clear();
  af::TriMesh chamferMesh;
  if (designer_ && designer_->design().complete) {
    const poly::Design& design = designer_->design();
    const long only = shownFace();
    const auto shown = [&](std::size_t face) { return only < 0 || std::size_t(only) == face; };

    for (std::size_t f = 0; f < design.faces.size(); ++f) {
      if (!shown(f)) continue;
      // The offset polygon of every loop.
      for (const auto& loop : design.offsetFaces[f]) {
        std::vector<af::Vec3> points;
        for (af::Index i : loop) points.push_back(design.offsetVertices[i]);
        offsetLines_->addPolyline(points, true);
      }
      for (const auto& loop : design.ribbons[f]) {
        for (std::size_t side = 0; side < loop.size(); ++side) {
          const poly::Ribbon& ribbon = loop[side];
          if (!ribbon.finite()) continue;  // (a degenerate configuration: nothing to draw)
          // The boundary curve of the side, or its control polygon.
          if (display_.boundaries == BoundaryDisplay::Curve) {
            std::vector<af::Vec3> points;
            for (int i = 0; i <= look::kBoundarySamples; ++i)
              points.push_back(bezier(ribbon.boundary, double(i) / look::kBoundarySamples));
            boundaryLines_->addPolyline(points);
          } else {
            boundaryLines_->addPolyline(ribbon.boundary);
          }
          // The ribbon, each side of a loop in a colour of its own: its
          // control net, or parameter lines of the surface it is.
          const af::Vec3 color = af::hsvToRgb(360.0 * double(side) / double(loop.size()), 1.0, 1.0);
          if (display_.ribbons == RibbonDisplay::Surface) {
            const int along = display_.ribbonAlong, across = display_.ribbonAcross;
            for (int hi = 1; hi <= across; ++hi) {
              std::vector<af::Vec3> points;
              for (int si = 0; si <= along; ++si)
                points.push_back(ribbonPoint(ribbon, double(si) / along, display_.ribbonExtent * hi / across));
              ribbonLines_->addPolyline(color, points);
            }
            for (int si = 0; si <= along; ++si) {
              const double s = double(si) / along;
              const af::Vec3 ends[2] = {ribbonPoint(ribbon, s, 0.0), ribbonPoint(ribbon, s, display_.ribbonExtent)};
              ribbonLines_->addPolyline(color, ends);
            }
          } else {
            ribbonLines_->addPolyline(color, ribbon.boundary);
            ribbonLines_->addPolyline(color, ribbon.inner);
            for (std::size_t j = 0; j < ribbon.boundary.size(); ++j) {
              const af::Vec3 rung[2] = {ribbon.boundary[j], ribbon.inner[j]};
              ribbonLines_->addPolyline(color, rung);
            }
          }
        }
      }
    }

    // The chamfers: all of them, or those at the vertices of the shown face.
    std::set<af::Index> corners;
    if (only >= 0 && std::size_t(only) < design.faces.size())
      for (const auto& loop : design.faces[std::size_t(only)]) corners.insert(loop.begin(), loop.end());
    chamferMesh.points = design.offsetVertices;
    for (std::size_t v = 0; v < design.chamfers.size(); ++v) {
      if (only >= 0 && !corners.contains(af::Index(v))) continue;
      const auto& chamfer = design.chamfers[v];
      std::vector<af::Vec3> points;
      for (af::Index i : chamfer) points.push_back(design.offsetVertices[i]);
      if (!std::all_of(points.begin(), points.end(), [](const af::Vec3& p) { return p.allFinite(); })) continue;
      chamferLines_->addPolyline(points, true);
      for (std::size_t i = 1; i + 1 < chamfer.size(); ++i)  // a fan: chamfers are convex
        chamferMesh.triangles.push_back({chamfer[0], chamfer[i], chamfer[i + 1]});
    }

    for (const auto& line : design.miscLines)
      if (line[0].allFinite() && line[1].allFinite()) miscLines_->addSegments(line);
  }
  chamferSolid_->setMesh(chamferMesh);
}

void Polyhedral::showSurface() {
  dividingLines_->clear();
  subdivisionError_.clear();
  levelDone_ = 0;
  subdivisionFaces_ = dividedFaces_ = 0;
  if (subdivided()) {
    // The cage is all subdivision needs: it works where the construction fails.
    surface_ = {};
    if (designer_ && designer_->hasModel()) {
      const poly::Design& design = designer_->design();
      try {
        const poly::PolyMesh base = poly::convexFaces(design.vertices, design.faces, split_);
        std::vector<af::Vec3> endpoints;
        for (const auto& edge : poly::dividingEdges(base)) {
          endpoints.push_back(base.points[edge[0]]);
          endpoints.push_back(base.points[edge[1]]);
        }
        dividingLines_->addSegments(endpoints);
        dividedFaces_ = base.faces.size();
        const poly::PolyMesh fine =
            poly::subdivide(base,
                            kind_ == SurfaceKind::CatmullClark ? poly::SubdivisionScheme::CatmullClark
                                                               : poly::SubdivisionScheme::DooSabin,
                            level_, poly::limits::kMaxSubdivisionFaces, &levelDone_);
        subdivisionFaces_ = fine.faces.size();
        surface_ = poly::triangulate(fine);
        if (levelDone_ == 0) {
          // The divided cage itself: a polyhedron, so every triangle gets
          // points of its own and is shaded flat.
          poly::Surface flat;
          flat.triangleFace = surface_.triangleFace;
          for (const auto& t : surface_.mesh.triangles) {
            const af::Index first = af::Index(flat.mesh.points.size());
            for (af::Index i : t) flat.mesh.points.push_back(surface_.mesh.points[i]);
            flat.mesh.triangles.push_back({first, first + 1, first + 2});
          }
          surface_ = std::move(flat);
        }
      } catch (const poly::Error& error) {
        subdivisionError_ = error.what();
      }
    }
  } else {
    surface_ = poly::mergePatches(patches_);
  }
  shownKind_ = kind_;
  surfaceNormals_ = af::vertexNormals(surface_.mesh);
  surfaceMean_ = af::meanCurvature(surface_.mesh);
  surfaceGauss_ = af::gaussCurvature(surface_.mesh);
  surfaceStale_ = false;
  patchErrors_.clear();
  for (std::size_t f = 0; !subdivided() && f < patches_.size(); ++f)
    if (patchReady_[f] && !patches_[f].error.empty())
      patchErrors_.push_back("Face " + std::to_string(f + 1) + ": " + patches_[f].error);
  showSurfacePart();
}

void Polyhedral::showSurfacePart() {
  const long only = shownFace();
  // All points stay, also in one patch mode: the normals and curvatures
  // belong to them, and the colour scale stays that of the whole surface.
  surfaceObject_->setMesh(only < 0 ? surface_.mesh : surface_.faceMesh(std::size_t(only)), surfaceNormals_);
  surfaceObject_->setField("mean", surfaceMean_);
  surfaceObject_->setField("gauss", surfaceGauss_);

  // The domain of the selected patch, as the edges of its triangles.
  domainLines_->clear();
  if (display_.face < patches_.size() && patchReady_[display_.face]) {
    const poly::PatchSurface& patch = patches_[display_.face];
    if (patch.domain.size() == patch.mesh.points.size()) {
      std::vector<af::Vec3> endpoints;
      for (const auto& edge : af::uniqueEdges(patch.mesh)) {
        endpoints.push_back(patch.domain[edge[0]]);
        endpoints.push_back(patch.domain[edge[1]]);
      }
      domainLines_->addSegments(endpoints);
    }
  }
  fitDomain_ = true;
  requestRedraw();
}

void Polyhedral::applyDisplay() {
  showDetails();
  showSurfacePart();
}

void Polyhedral::resetView() {
  const af::Box3 box = cageNet_->bounds();
  if (box.empty()) return;
  fitView();
  // 20 stripe pairs across the largest extent, as in the original.
  style.slicingScale = 20.0 / std::max(box.size().maxCoeff(), 1e-12);
}

void Polyhedral::lookAlong(const af::Vec3& direction, const af::Vec3& up) {
  view.camera.lookAlong(direction, up);
  fitView();
}

}  // namespace ph
