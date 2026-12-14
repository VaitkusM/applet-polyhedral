// Patches, their merging, triangulated faces and the mesh files.
#include <poly/export.hh>
#include <poly/surface.hh>
#include <poly/triangulate.hh>

#include "helpers.hh"

#include <doctest.h>

#include <cmath>
#include <map>
#include <string>

namespace {

// How many triangles use each undirected edge.
std::map<std::pair<poly::Index, poly::Index>, int> edgeUse(const af::TriMesh& mesh) {
  std::map<std::pair<poly::Index, poly::Index>, int> use;
  for (const auto& t : mesh.triangles)
    for (int c = 0; c < 3; ++c) {
      const poly::Index a = t[std::size_t(c)], b = t[std::size_t((c + 1) % 3)];
      ++use[{std::min(a, b), std::max(a, b)}];
    }
  return use;
}

double area(const af::TriMesh& mesh) {
  double sum = 0;
  for (const auto& t : mesh.triangles)
    sum += 0.5 * (mesh.points[t[1]] - mesh.points[t[0]]).cross(mesh.points[t[2]] - mesh.points[t[0]]).norm();
  return sum;
}

std::vector<poly::PatchSurface> evaluateAll(const poly::Design& design, const poly::SurfaceOptions& options) {
  std::vector<poly::PatchSurface> patches;
  const double edge = poly::targetEdgeLength(design, options.resolution);
  for (const auto& loops : design.ribbons) patches.push_back(poly::evaluatePatch(loops, edge, options));
  return patches;
}

}  // namespace

TEST_CASE("the patches of a cube form a closed surface inside it") {
  poly::Designer designer(test::script());
  designer.loadModel(test::model("cube"));
  poly::SurfaceOptions options;
  options.resolution = 30;
  CHECK(poly::targetEdgeLength(designer.design(), 30) == doctest::Approx(std::sqrt(12.0) / 30));
  const std::vector<poly::PatchSurface> patches = evaluateAll(designer.design(), options);
  for (const poly::PatchSurface& patch : patches) {
    CHECK(patch.error.empty());
    CHECK(patch.mesh.triangles.size() > 100);
    CHECK(patch.domain.size() == patch.mesh.points.size());
    for (const poly::Vec3& p : patch.domain) CHECK(p.z() == 0);
    // An open disc: boundary edges are used once.
    int boundary = 0;
    for (const auto& [edge, n] : edgeUse(patch.mesh)) boundary += n == 1;
    CHECK(boundary > 8);
  }
  const poly::Surface surface = poly::mergePatches(patches);
  CHECK(surface.triangleFace.size() == surface.mesh.triangles.size());
  // Welded along the patch boundaries: a closed manifold, every edge used twice.
  for (const auto& [edge, n] : edgeUse(surface.mesh)) CHECK(n == 2);
  for (const poly::Vec3& p : surface.mesh.points) CHECK(p.cwiseAbs().maxCoeff() <= 1.0 + 1e-9);
  // Rounder, and so smaller, than the cube (area 24).
  CHECK(area(surface.mesh) < 24.0);
  CHECK(area(surface.mesh) > 6.0);
  // The part of one face.
  const af::TriMesh part = surface.faceMesh(3);
  CHECK(part.points.size() == surface.mesh.points.size());
  CHECK(part.triangles.size() == patches[3].mesh.triangles.size());
}

TEST_CASE("patches with holes and merged sides, and the biharmonic surface") {
  poly::Designer designer(test::script());
  designer.loadModel(test::model("bogre"));
  poly::SurfaceOptions options;
  options.resolution = 40;
  for (bool biharmonic : {false, true}) {
    options.biharmonic = biharmonic;
    const std::vector<poly::PatchSurface> patches = evaluateAll(designer.design(), options);
    for (const poly::PatchSurface& patch : patches) CHECK(patch.error.empty());
    const poly::Surface surface = poly::mergePatches(patches);
    int open = 0;
    for (const auto& [edge, n] : edgeUse(surface.mesh)) open += n != 2;
    CHECK(open == 0);  // the mug with its handle is closed
  }
}

TEST_CASE("the two versions of libcdgbs") {
  CHECK(poly::libraryOf("reference") == poly::CdgbsLibrary::Reference);
  CHECK(std::string(poly::keyOf(poly::CdgbsLibrary::Current)) == "current");
  CHECK_THROWS_AS(poly::libraryOf("old"), poly::Error);

  poly::Designer designer(test::script());
  poly::SurfaceOptions current, reference;
  current.resolution = reference.resolution = 40;
  reference.library = poly::CdgbsLibrary::Reference;

  // Faces of cubic Bezier sides without holes: the same surface, to the bit.
  designer.loadModel(test::model("cube"));
  const auto cubeCurrent = evaluateAll(designer.design(), current);
  const auto cubeReference = evaluateAll(designer.design(), reference);
  for (std::size_t f = 0; f < 6; ++f) {
    CHECK(cubeReference[f].error.empty());
    CHECK(cubeReference[f].mesh.triangles == cubeCurrent[f].mesh.triangles);
    CHECK(cubeReference[f].mesh.points == cubeCurrent[f].mesh.points);
    CHECK(cubeReference[f].domain == cubeCurrent[f].domain);
  }

  // Holes and merged sides: both closed, close to each other, not the same
  // (the fixes the library has had since; docs/porting.md).
  designer.loadModel(test::model("bogre"));
  for (bool biharmonic : {false, true}) {
    current.biharmonic = reference.biharmonic = biharmonic;
    const auto mugCurrent = evaluateAll(designer.design(), current);
    const auto mugReference = evaluateAll(designer.design(), reference);
    std::size_t same = 0;
    for (std::size_t f = 0; f < mugCurrent.size(); ++f) {
      CHECK(mugReference[f].error.empty());
      same += mugReference[f].mesh.points == mugCurrent[f].mesh.points;
    }
    CHECK(same >= mugCurrent.size() - 6);
    CHECK(same < mugCurrent.size());
    const poly::Surface surface = poly::mergePatches(mugReference);
    int open = 0;
    for (const auto& [edge, n] : edgeUse(surface.mesh)) open += n != 2;
    CHECK(open == 0);
    CHECK(area(surface.mesh) == doctest::Approx(area(poly::mergePatches(mugCurrent).mesh)).epsilon(0.01));
  }
  // The newer weights belong to the current library; the reference one ignores the option.
  reference.baseRefinedWeights = true;
  reference.biharmonic = false;
  CHECK(poly::evaluatePatch(designer.design().ribbons[15], 0.1, reference).mesh.points ==
        [&] { reference.baseRefinedWeights = false; return poly::evaluatePatch(designer.design().ribbons[15], 0.1, reference).mesh.points; }());
}

TEST_CASE("the resolution sets the size of the triangles") {
  poly::Designer designer(test::script());
  designer.loadModel(test::model("tetra"));
  const auto& loops = designer.design().ribbons[0];
  const double diagonal = designer.design().diagonal();
  const auto coarse = poly::evaluatePatch(loops, diagonal / 20, {});
  const auto fine = poly::evaluatePatch(loops, diagonal / 60, {});
  CHECK(coarse.error.empty());
  CHECK(fine.mesh.triangles.size() > 4 * coarse.mesh.triangles.size());
}

TEST_CASE("patches that cannot be evaluated say so") {
  poly::Designer designer(test::script());
  designer.loadModel(test::model("cube"));
  auto loops = designer.design().ribbons[0];
  CHECK_FALSE(poly::evaluatePatch({}, 0.1, {}).error.empty());
  CHECK_FALSE(poly::evaluatePatch(loops, 0.0, {}).error.empty());
  CHECK_FALSE(poly::evaluatePatch(loops, std::nan(""), {}).error.empty());
  loops[0][1].inner[2].x() = std::nan("");
  const poly::PatchSurface patch = poly::evaluatePatch(loops, 0.1, {});
  CHECK(patch.mesh.triangles.empty());
  CHECK(patch.error.find("not finite") != std::string::npos);
  // A model with a degenerate part: its other patches are still there.
  designer.loadModel(test::model("cube-split"));
  poly::SurfaceOptions options;
  options.resolution = 20;
  int good = 0, bad = 0;
  for (const poly::PatchSurface& p : evaluateAll(designer.design(), options)) (p.error.empty() ? good : bad)++;
  CHECK(good >= 1);
  CHECK(bad >= 1);
  CHECK(poly::mergePatches({}).mesh.points.empty());
}

TEST_CASE("faces are triangulated in their plane, holes left out") {
  // A 4 x 4 square with a 2 x 2 hole, in the plane z = 1; the hole clockwise.
  af::TriMesh mesh;
  mesh.points = {{0, 0, 1}, {4, 0, 1}, {4, 4, 1}, {0, 4, 1}, {1, 1, 1}, {1, 3, 1}, {3, 3, 1}, {3, 1, 1}};
  poly::addTriangulatedFace(mesh, {{0, 1, 2, 3}, {4, 5, 6, 7}});
  CHECK(area(mesh) == doctest::Approx(16.0 - 4.0));
  for (const auto& t : mesh.triangles) {
    const poly::Vec3 normal = (mesh.points[t[1]] - mesh.points[t[0]]).cross(mesh.points[t[2]] - mesh.points[t[0]]);
    CHECK(normal.z() > 0);  // counter-clockwise seen from +z, as the outer loop
    const poly::Vec3 centre = (mesh.points[t[0]] + mesh.points[t[1]] + mesh.points[t[2]]) / 3;
    CHECK_FALSE((centre.x() > 1 && centre.x() < 3 && centre.y() > 1 && centre.y() < 3));
  }
  for (const poly::Vec3& p : mesh.points) CHECK(p.z() == doctest::Approx(1.0));

  // A concave face whose first corner is the concave one, and a C-shaped hole
  // whose vertex average lies outside of it.
  af::TriMesh concave;
  concave.points = {{1, 1, 0}, {2, 0, 0}, {2, 2, 0}, {0, 2, 0}, {0, 0, 0}};
  poly::addTriangulatedFace(concave, {{0, 1, 2, 3, 4}});
  CHECK(area(concave) == doctest::Approx(3.0));
  for (const auto& t : concave.triangles)
    CHECK((concave.points[t[1]] - concave.points[t[0]]).cross(concave.points[t[2]] - concave.points[t[0]]).z() > 0);

  af::TriMesh holed;
  holed.points = {{0, 0, 0}, {10, 0, 0}, {10, 10, 0}, {0, 10, 0},
                  {2, 2, 0}, {2, 8, 0}, {8, 8, 0}, {8, 7, 0}, {3, 7, 0}, {3, 3, 0}, {8, 3, 0}, {8, 2, 0}};
  poly::addTriangulatedFace(holed, {{0, 1, 2, 3}, {4, 5, 6, 7, 8, 9, 10, 11}});
  CHECK(area(holed) == doctest::Approx(100.0 - (6 + 5 + 4 + 1)));

  af::TriMesh bad;
  bad.points = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}};
  CHECK_THROWS_AS(poly::addTriangulatedFace(bad, {{0, 1, 2}}), poly::Error);   // no area
  CHECK_THROWS_AS(poly::addTriangulatedFace(bad, {{0, 1}}), poly::Error);
  CHECK_THROWS_AS(poly::addTriangulatedFace(bad, {{0, 1, 5}}), poly::Error);
  CHECK(bad.triangles.empty());
}

TEST_CASE("the cage and the auxiliary polyhedron as meshes") {
  poly::Designer designer(test::script());
  designer.loadModel(test::model("bogre"));
  const poly::Design& design = designer.design();
  const af::TriMesh cage = poly::triangulatePolyhedron(design.vertices, design.faces);
  CHECK(cage.points.size() >= design.vertices.size());
  int open = 0;
  for (const auto& [edge, n] : edgeUse(cage)) open += n != 2;
  CHECK(open == 0);  // closed: the holes of the faces are where the handle passes
  const af::TriMesh auxiliary = poly::triangulatePolyhedron(design.offsetVertices, design.auxiliaryFaces);
  CHECK(auxiliary.triangles.size() > cage.triangles.size());
  CHECK(area(auxiliary) < area(cage));
}

TEST_CASE("meshes as OBJ and STL text") {
  af::TriMesh mesh;
  mesh.points = {{0, 0, 0}, {1, 0, 0}, {0, 0.5, 0}, {0.1, 1e-7, 1.0 / 3}};
  mesh.triangles = {{0, 1, 2}, {0, 1, 1}};
  CHECK(poly::meshToObj(mesh) ==
        "v 0 0 0\nv 1 0 0\nv 0 0.5 0\nv 0.1 1e-07 0.3333333333333333\nf 1 2 3\nf 1 2 2\n");
  CHECK(poly::meshToStl(mesh, "two") ==
        "solid two\n"
        "facet normal 0 0 1\n  outer loop\n    vertex 0 0 0\n    vertex 1 0 0\n    vertex 0 0.5 0\n  endloop\nendfacet\n"
        "facet normal 0 0 0\n  outer loop\n    vertex 0 0 0\n    vertex 1 0 0\n    vertex 1 0 0\n  endloop\nendfacet\n"
        "endsolid two\n");
}
