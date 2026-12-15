// The convex division of the faces, Catmull-Clark and Doo-Sabin subdivision.
#include <poly/subdivide.hh>

#include "helpers.hh"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace {

poly::Design cage(const std::string& name) {
  poly::Designer designer(test::script());
  try {
    designer.loadModel(test::model(name));
  } catch (const poly::SchemeError&) {   // the construction failed; the cage is there
  }
  return designer.design();
}

// Every directed edge once, and its opposite as well.
bool closedManifold(const poly::PolyMesh& mesh) {
  std::map<std::pair<poly::Index, poly::Index>, int> use;
  for (const auto& face : mesh.faces)
    for (std::size_t i = 0; i < face.size(); ++i) ++use[{face[i], face[(i + 1) % face.size()]}];
  return std::all_of(use.begin(), use.end(), [&](const auto& edge) {
    return edge.second == 1 && use.contains({edge.first.second, edge.first.first});
  });
}

// Enclosed volume and area of the triangulated mesh.
double volume(const poly::PolyMesh& mesh) {
  const af::TriMesh triangles = poly::triangulate(mesh).mesh;
  double sum = 0;
  for (const auto& t : triangles.triangles)
    sum += triangles.points[t[0]].dot(triangles.points[t[1]].cross(triangles.points[t[2]])) / 6;
  return sum;
}

double area(const poly::PolyMesh& mesh) {
  const af::TriMesh triangles = poly::triangulate(mesh).mesh;
  double sum = 0;
  for (const auto& t : triangles.triangles)
    sum += 0.5 * (triangles.points[t[1]] - triangles.points[t[0]]).cross(triangles.points[t[2]] - triangles.points[t[0]]).norm();
  return sum;
}

bool isConvex(const poly::PolyMesh& mesh, const std::vector<poly::Index>& face) {
  poly::Vec3 normal = poly::Vec3::Zero();
  for (std::size_t i = 0, n = face.size(); i < n; ++i)
    normal += mesh.points[face[i]].cross(mesh.points[face[(i + 1) % n]]);
  for (std::size_t i = 0, n = face.size(); i < n; ++i) {
    const poly::Vec3 in = mesh.points[face[i]] - mesh.points[face[(i + n - 1) % n]];
    const poly::Vec3 out = mesh.points[face[(i + 1) % n]] - mesh.points[face[i]];
    if (in.cross(out).dot(normal) < -1e-8 * in.norm() * out.norm() * normal.norm()) return false;
  }
  return true;
}

}  // namespace

TEST_CASE("the convex faces of a cube are its faces") {
  const poly::Design cube = cage("cube");
  const poly::PolyMesh mesh = poly::convexFaces(cube.vertices, cube.faces, poly::FaceSplit::ConvexParts);
  REQUIRE(mesh.faces.size() == 6);
  for (std::size_t f = 0; f < 6; ++f) {
    CHECK(mesh.faces[f] == cube.faces[f][0]);
    CHECK(mesh.origin[f] == f);
  }
  CHECK(poly::dividingEdges(mesh).empty());
  CHECK(volume(mesh) == doctest::Approx(8.0));
}

TEST_CASE("concave faces and faces with holes are divided into convex parts over their own vertices") {
  for (const char* name : {"L-shape", "teaser", "torus2", "letter-a", "trebol", "wheel"}) {
    CAPTURE(name);
    const poly::Design design = cage(name);
    const poly::PolyMesh triangles = poly::convexFaces(design.vertices, design.faces, poly::FaceSplit::Triangles);
    const poly::PolyMesh parts = poly::convexFaces(design.vertices, design.faces, poly::FaceSplit::ConvexParts);
    CHECK(triangles.points.size() == design.vertices.size());
    CHECK(parts.points.size() == design.vertices.size());
    CHECK(parts.faces.size() > design.faces.size());
    CHECK(parts.faces.size() < triangles.faces.size());
    CHECK(closedManifold(triangles));
    CHECK(closedManifold(parts));
    for (const auto& face : parts.faces) CHECK(isConvex(parts, face));
    // The parts cover the faces: the same polyhedron.
    CHECK(area(parts) == doctest::Approx(area(triangles)));
    CHECK(volume(parts) == doctest::Approx(volume(triangles)));
    CHECK(volume(parts) > 0);
    // One artificial edge less for every merged pair.
    CHECK(poly::dividingEdges(triangles).size() - poly::dividingEdges(parts).size() ==
          triangles.faces.size() - parts.faces.size());
    for (std::size_t f = 0; f < parts.faces.size(); ++f) CHECK(parts.origin[f] < design.faces.size());
  }
}

TEST_CASE("an L-shaped face becomes two convex parts") {
  // An L of six vertices, extruded: the two L faces are divided once each.
  const std::string obj = "v 0 0 0\nv 2 0 0\nv 2 1 0\nv 1 1 0\nv 1 2 0\nv 0 2 0\n"
                          "v 0 0 1\nv 2 0 1\nv 2 1 1\nv 1 1 1\nv 1 2 1\nv 0 2 1\n"
                          "f 6 5 4 3 2 1\nf 7 8 9 10 11 12\n"
                          "f 1 2 8 7\nf 2 3 9 8\nf 3 4 10 9\nf 4 5 11 10\nf 5 6 12 11\nf 6 1 7 12\n";
  poly::Designer designer(test::script());
  designer.loadModel(obj);
  const poly::Design& design = designer.design();
  const poly::PolyMesh parts = poly::convexFaces(design.vertices, design.faces, poly::FaceSplit::ConvexParts);
  CHECK(parts.faces.size() == 10);
  CHECK(poly::dividingEdges(parts).size() == 2);
  const poly::PolyMesh triangles = poly::convexFaces(design.vertices, design.faces, poly::FaceSplit::Triangles);
  CHECK(triangles.faces.size() == 14);
  CHECK(volume(parts) == doctest::Approx(3.0));
}

TEST_CASE("Catmull-Clark subdivision of a cube") {
  const poly::Design cube = cage("cube");
  const poly::PolyMesh base = poly::convexFaces(cube.vertices, cube.faces, poly::FaceSplit::ConvexParts);
  const poly::PolyMesh once = poly::catmullClark(base);
  CHECK(once.points.size() == 8 + 6 + 12);
  REQUIRE(once.faces.size() == 24);
  CHECK(closedManifold(once));
  for (std::size_t f = 0; f < 24; ++f) {
    CHECK(once.faces[f].size() == 4);
    CHECK(once.origin[f] == f / 4);
  }
  // A corner (+-1, +-1, +-1) goes to (+-5/9, ...); a face point is the
  // centre of a face, an edge point at 3/4 of the distance of the edge.
  for (std::size_t v = 0; v < 8; ++v)
    for (int c = 0; c < 3; ++c) CHECK(std::abs(once.points[v][c]) == doctest::Approx(5.0 / 9));
  for (std::size_t f = 0; f < 6; ++f) CHECK(once.points[8 + f].norm() == doctest::Approx(1.0));
  for (std::size_t e = 0; e < 12; ++e) CHECK(once.points[14 + e].norm() == doctest::Approx(0.75 * std::sqrt(2.0)));

  // Further steps: four times the faces, a closed surface that shrinks
  // towards the limit (which is close to a sphere).
  int done = 0;
  const poly::PolyMesh fine = poly::subdivide(base, poly::SubdivisionScheme::CatmullClark, 4, 1000000, &done);
  CHECK(done == 4);
  CHECK(fine.faces.size() == 6 * 256);
  CHECK(closedManifold(fine));
  CHECK(volume(fine) > 0.3 * 8);
  CHECK(volume(fine) < volume(once));
  const poly::Surface surface = poly::triangulate(fine);
  CHECK(surface.mesh.triangles.size() == 2 * fine.faces.size());
  CHECK(surface.faceMesh(0).triangles.size() == 2 * 256);
}

TEST_CASE("Doo-Sabin subdivision of a cube") {
  const poly::Design cube = cage("cube");
  const poly::PolyMesh base = poly::convexFaces(cube.vertices, cube.faces, poly::FaceSplit::ConvexParts);
  const poly::PolyMesh once = poly::dooSabin(base);
  CHECK(once.points.size() == 24);
  REQUIRE(once.faces.size() == 6 + 12 + 8);
  CHECK(closedManifold(once));
  // The points: 9/16, 3/16, 3/16, 1/16 of the corners of a face, so on the
  // face, half way to its centre.
  for (const poly::Vec3& p : once.points) {
    std::array<double, 3> c{std::abs(p[0]), std::abs(p[1]), std::abs(p[2])};
    std::sort(c.begin(), c.end());
    CHECK(c[0] == doctest::Approx(0.5));
    CHECK(c[1] == doctest::Approx(0.5));
    CHECK(c[2] == doctest::Approx(1.0));
  }
  std::size_t fromFaces = 0, triangles = 0;
  for (std::size_t f = 0; f < once.faces.size(); ++f) {
    fromFaces += once.origin[f] != poly::kNoFace;
    triangles += once.faces[f].size() == 3;
  }
  CHECK(fromFaces == 6);
  CHECK(triangles == 8);
  // The cube with its corners and edges cut off: 8 - 12 * (1/4) - 8 * ... > 0, oriented outwards.
  CHECK(volume(once) > 5.0);
  CHECK(volume(once) < 8.0);

  const poly::PolyMesh fine = poly::subdivide(base, poly::SubdivisionScheme::DooSabin, 4);
  CHECK(closedManifold(fine));
  CHECK(volume(fine) > 0);
  CHECK(volume(fine) < volume(once));
}

TEST_CASE("an n-sided face under Doo-Sabin keeps its centroid") {
  const poly::Design design = cage("trebol");
  const poly::PolyMesh base = poly::convexFaces(design.vertices, design.faces, poly::FaceSplit::ConvexParts);
  const poly::PolyMesh once = poly::dooSabin(base);
  for (std::size_t f = 0; f < base.faces.size(); ++f) {
    REQUIRE(once.faces[f].size() == base.faces[f].size());
    poly::Vec3 before = poly::Vec3::Zero(), after = poly::Vec3::Zero();
    for (poly::Index i : base.faces[f]) before += base.points[i] / double(base.faces[f].size());
    for (poly::Index i : once.faces[f]) after += once.points[i] / double(once.faces[f].size());
    CHECK((before - after).norm() < 1e-12);
  }
}

TEST_CASE("subdivision of cages with complex faces gives closed surfaces") {
  for (const char* name : {"teaser", "torus2", "letter-b", "bogre"}) {
    for (const auto split : {poly::FaceSplit::Triangles, poly::FaceSplit::ConvexParts}) {
      for (const auto scheme : {poly::SubdivisionScheme::CatmullClark, poly::SubdivisionScheme::DooSabin}) {
        CAPTURE(name);
        const poly::Design design = cage(name);
        const poly::PolyMesh base = poly::convexFaces(design.vertices, design.faces, split);
        const poly::PolyMesh fine = poly::subdivide(base, scheme, 3);
        CHECK(closedManifold(fine));
        CHECK(volume(fine) > 0);
        CHECK(volume(fine) < volume(base));
        for (const poly::Vec3& p : fine.points) CHECK(p.allFinite());
      }
    }
  }
}

TEST_CASE("subdivision stops at the limit of faces, and refuses open polyhedra") {
  const poly::Design cube = cage("cube");
  const poly::PolyMesh base = poly::convexFaces(cube.vertices, cube.faces, poly::FaceSplit::ConvexParts);
  int done = -1;
  const poly::PolyMesh limited = poly::subdivide(base, poly::SubdivisionScheme::CatmullClark, 6, 400, &done);
  CHECK(done == 3);
  CHECK(limited.faces.size() == 384);

  poly::PolyMesh open = base;
  open.faces.pop_back();
  open.origin.pop_back();
  CHECK_THROWS_AS(poly::catmullClark(open), poly::Error);
  CHECK_THROWS_AS(poly::dooSabin(open), poly::Error);
  poly::PolyMesh flipped = base;
  std::reverse(flipped.faces[0].begin(), flipped.faces[0].end());
  CHECK_THROWS_AS(poly::catmullClark(flipped), poly::Error);

  CHECK(poly::subdivisionSchemeOf("doo-sabin") == poly::SubdivisionScheme::DooSabin);
  CHECK(poly::faceSplitOf(poly::keyOf(poly::FaceSplit::Triangles)) == poly::FaceSplit::Triangles);
  CHECK_THROWS_AS(poly::subdivisionSchemeOf("loop"), poly::Error);
}
