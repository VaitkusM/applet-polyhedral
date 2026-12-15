// Polygons with holes, triangulated by Triangle.  After the original viewer's
// triangulator.cc, with three differences: the plane of the face is found
// from all of its vertices instead of the first three (which may be
// collinear, or form a concave corner and turn the face over); the point
// that marks a hole is one that is certainly inside it (the mean of the
// vertices of a concave hole need not be); errors are reported.
#include "poly/triangulate.hh"

#include <triangle.h>

#include <cmath>
#include <map>
#include <stdexcept>

namespace poly {

namespace {

using Point2 = std::array<double, 2>;

// Twice the signed area of a polygon.
double area2(const std::vector<Point2>& polygon) {
  double sum = 0;
  for (std::size_t i = 0, n = polygon.size(); i < n; ++i) {
    const Point2 &a = polygon[i], &b = polygon[(i + 1) % n];
    sum += a[0] * b[1] - b[0] * a[1];
  }
  return sum;
}

// Even-odd rule.
bool inside(const std::vector<Point2>& polygon, const Point2& p) {
  bool in = false;
  for (std::size_t i = 0, n = polygon.size(), j = n - 1; i < n; j = i++) {
    const Point2 &a = polygon[i], &b = polygon[j];
    if ((a[1] > p[1]) != (b[1] > p[1]) && p[0] < (b[0] - a[0]) * (p[1] - a[1]) / (b[1] - a[1]) + a[0]) in = !in;
  }
  return in;
}

// A point strictly inside a simple polygon: the centroid of its vertices if
// that is inside, else a point just beside the middle of an edge.
Point2 interiorPoint(const std::vector<Point2>& polygon) {
  Point2 mean{0, 0};
  for (const Point2& p : polygon) {
    mean[0] += p[0] / double(polygon.size());
    mean[1] += p[1] / double(polygon.size());
  }
  if (inside(polygon, mean)) return mean;
  for (double step : {1e-2, 1e-4, 1e-6}) {
    for (std::size_t i = 0, n = polygon.size(); i < n; ++i) {
      const Point2 &a = polygon[i], &b = polygon[(i + 1) % n];
      const Point2 middle{0.5 * (a[0] + b[0]), 0.5 * (a[1] + b[1])};
      const Point2 normal{-(b[1] - a[1]) * step, (b[0] - a[0]) * step};
      for (double side : {1.0, -1.0}) {
        const Point2 p{middle[0] + side * normal[0], middle[1] + side * normal[1]};
        if (inside(polygon, p)) return p;
      }
    }
  }
  return mean;
}

// The arrays Triangle allocates for its output, released at the end.
struct TriangleOutput {
  triangulateio io{};
  ~TriangleOutput() {
    const auto release = [](void* memory) { trifree(static_cast<int*>(memory)); };
    release(io.pointlist);
    release(io.pointattributelist);
    release(io.pointmarkerlist);
    release(io.trianglelist);
    release(io.triangleattributelist);
    release(io.segmentlist);
    release(io.segmentmarkerlist);
  }
};

}  // namespace

namespace {

// The triangles of a face over `all` (see addTriangulatedFace).  `exact`:
// only the vertices of the face are used; otherwise points may be added in
// its interior: they are appended to `added`, and numbered from all.size().
std::vector<std::array<Index, 3>> triangulate(std::span<const Vec3> all, const Loops& face, bool exact,
                                              std::vector<Vec3>& added) {
  if (face.empty() || face[0].size() < 3) throw Error("a face needs at least three vertices");
  for (const auto& loop : face)
    for (Index i : loop)
      if (i >= all.size()) throw Error("a face refers to a vertex that does not exist");

  // The plane: through the first vertex, with Newell's normal of the outer
  // loop (the sum of the cross products of consecutive vertices), which is
  // the normal the construction uses as well.
  const Vec3 origin = all[face[0][0]];
  Vec3 normal = Vec3::Zero();
  for (std::size_t i = 0, n = face[0].size(); i < n; ++i)
    normal += (all[face[0][i]] - origin).cross(all[face[0][(i + 1) % n]] - origin);
  if (!(normal.norm() > 0) || !normal.allFinite()) throw Error("a face has no area");
  normal.normalize();
  // In-plane axes (u, v) with u x v = normal: triangles that are
  // counter-clockwise in the plane are counter-clockwise seen from outside.
  int smallest = std::abs(normal[0]) < std::abs(normal[1]) ? 0 : 1;
  if (std::abs(normal[2]) < std::abs(normal[smallest])) smallest = 2;
  Vec3 axis = Vec3::Zero();
  axis[smallest] = 1;
  const Vec3 u = normal.cross(axis).normalized();
  const Vec3 v = normal.cross(u);

  // The distinct vertices of the face, numbered for Triangle.
  std::vector<double> points;
  std::map<Index, int> localOf;
  std::vector<Index> globalOf;
  for (const auto& loop : face) {
    for (Index i : loop) {
      if (localOf.contains(i)) continue;
      localOf[i] = int(globalOf.size());
      globalOf.push_back(i);
      points.push_back((all[i] - origin).dot(u));
      points.push_back((all[i] - origin).dot(v));
    }
  }
  const int pointCount = int(globalOf.size());

  // The loops as segments, and a point inside every hole.
  std::vector<int> segments;
  std::vector<double> holes;
  for (std::size_t l = 0; l < face.size(); ++l) {
    const auto& loop = face[l];
    std::vector<Point2> polygon;
    for (std::size_t i = 0; i < loop.size(); ++i) {
      const int a = localOf.at(loop[i]);
      segments.push_back(a);
      segments.push_back(localOf.at(loop[(i + 1) % loop.size()]));
      polygon.push_back({points[std::size_t(2 * a)], points[std::size_t(2 * a + 1)]});
    }
    if (l == 0) {
      if (!(std::abs(area2(polygon)) > 0)) throw Error("a face has no area");
    } else if (loop.size() >= 3) {
      const Point2 p = interiorPoint(polygon);
      holes.push_back(p[0]);
      holes.push_back(p[1]);
    }
  }

  triangulateio in{};
  in.pointlist = points.data();
  in.numberofpoints = pointCount;
  in.segmentlist = segments.data();
  in.numberofsegments = int(segments.size() / 2);
  in.holelist = holes.empty() ? nullptr : holes.data();
  in.numberofholes = int(holes.size() / 2);

  TriangleOutput out;
  // Q: quiet; p: the segments are the boundary of a polygon; z: indices from
  // 0; Y: no new points on the boundary (the neighbouring faces keep their
  // edges); D: conforming Delaunay, which may add points inside.  Without
  // D the triangulation is the constrained Delaunay one of the vertices.
  char conforming[] = "QpzYD", constrained[] = "Qpz";
  try {
    ::triangulate(exact ? constrained : conforming, &in, &out.io, nullptr);
  } catch (const std::exception& error) {  // this port of Triangle throws instead of exiting
    throw Error(std::string("a face could not be triangulated: ") + error.what());
  }

  // (Triangle adds a point where two segments cross, whatever it is asked.)
  if (exact && out.io.numberofpoints != pointCount) throw Error("the edges of a face cross");
  for (int i = pointCount; i < out.io.numberofpoints; ++i) {
    globalOf.push_back(Index(all.size() + added.size()));
    added.push_back(origin + u * out.io.pointlist[2 * i] + v * out.io.pointlist[2 * i + 1]);
  }
  std::vector<std::array<Index, 3>> triangles;
  for (int t = 0; t < out.io.numberoftriangles; ++t) {
    std::array<Index, 3> triangle;
    for (int c = 0; c < 3; ++c) triangle[std::size_t(c)] = globalOf.at(std::size_t(out.io.trianglelist[3 * t + c]));
    triangles.push_back(triangle);
  }
  return triangles;
}

}  // namespace

void addTriangulatedFace(af::TriMesh& mesh, const Loops& face) {
  std::vector<Vec3> added;
  const auto triangles = triangulate(mesh.points, face, false, added);
  mesh.points.insert(mesh.points.end(), added.begin(), added.end());
  mesh.triangles.insert(mesh.triangles.end(), triangles.begin(), triangles.end());
}

std::vector<std::array<Index, 3>> triangulateFaceVertices(std::span<const Vec3> points, const Loops& face) {
  std::vector<Vec3> added;
  return triangulate(points, face, true, added);
}


af::TriMesh triangulatePolyhedron(std::span<const Vec3> points, std::span<const Loops> faces) {
  af::TriMesh mesh;
  mesh.points.assign(points.begin(), points.end());
  for (const Loops& face : faces) {
    // A face that fails must not leave half of itself behind.
    const std::size_t pointCount = mesh.points.size(), triangleCount = mesh.triangles.size();
    try {
      addTriangulatedFace(mesh, face);
    } catch (const Error&) {
      mesh.points.resize(pointCount);
      mesh.triangles.resize(triangleCount);
    }
  }
  return mesh;
}

}  // namespace poly
