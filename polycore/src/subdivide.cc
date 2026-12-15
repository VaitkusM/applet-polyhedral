// Convex division of the faces, Catmull-Clark and Doo-Sabin subdivision.
#include "poly/subdivide.hh"

#include "poly/triangulate.hh"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <unordered_map>

namespace poly {

namespace {

// --- Directed edges -----------------------------------------------------------------------

std::uint64_t keyOfEdge(Index from, Index to) { return (std::uint64_t(from) << 32) | std::uint64_t(to); }

// The corners of a mesh, numbered face by face: corner `first[f] + i` is
// vertex i of face f, and stands for the directed edge from it to the next
// vertex of the face as well.
struct Corners {
  std::vector<Index> first;                           // per face; one more entry at the end
  std::unordered_map<std::uint64_t, Index> ofEdge;    // directed edge -> its corner

  // Throws Error unless the mesh is a closed, oriented manifold polyhedron.
  explicit Corners(const PolyMesh& mesh) {
    first.reserve(mesh.faces.size() + 1);
    std::size_t count = 0;
    for (const auto& face : mesh.faces) {
      if (face.size() < 3) throw Error("a face has fewer than three vertices");
      first.push_back(Index(count));
      count += face.size();
    }
    first.push_back(Index(count));
    ofEdge.reserve(count);
    for (std::size_t f = 0; f < mesh.faces.size(); ++f) {
      const auto& face = mesh.faces[f];
      for (std::size_t i = 0; i < face.size(); ++i) {
        const Index a = face[i], b = face[(i + 1) % face.size()];
        if (a >= mesh.points.size()) throw Error("a face refers to a vertex that does not exist");
        if (a == b || !ofEdge.emplace(keyOfEdge(a, b), Index(first[f] + i)).second)
          throw Error("the polyhedron is not a manifold: more than two faces meet at an edge, "
                      "or the faces are not oriented alike");
      }
    }
    for (const auto& [key, corner] : ofEdge)
      if (!ofEdge.contains(keyOfEdge(Index(key & 0xffffffffu), Index(key >> 32))))
        throw Error("the polyhedron is not closed: an edge belongs to one face only");
  }

  // The corner of the edge that runs the other way.
  Index twin(Index from, Index to) const { return ofEdge.at(keyOfEdge(to, from)); }
};

// --- Convex division ----------------------------------------------------------------------

// Newell's normal of a loop (not normalized): twice its vector area.
Vec3 loopNormal(std::span<const Vec3> points, const std::vector<Index>& loop) {
  Vec3 normal = Vec3::Zero();
  const Vec3& origin = points[loop[0]];
  for (std::size_t i = 0, n = loop.size(); i < n; ++i)
    normal += (points[loop[i]] - origin).cross(points[loop[(i + 1) % n]] - origin);
  return normal;
}

// Whether no corner of the loop turns against `normal` (straight ones may).
bool convex(std::span<const Vec3> points, const std::vector<Index>& loop, const Vec3& normal) {
  constexpr double kTolerance = 1e-9;
  for (std::size_t i = 0, n = loop.size(); i < n; ++i) {
    const Vec3 in = points[loop[i]] - points[loop[(i + n - 1) % n]];
    const Vec3 out = points[loop[(i + 1) % n]] - points[loop[i]];
    if (in.cross(out).dot(normal) < -kTolerance * in.norm() * out.norm() * normal.norm()) return false;
  }
  return true;
}

// The interior angle of a loop at its vertex `at`, seen against `normal`.
double interiorAngle(std::span<const Vec3> points, const std::vector<Index>& loop, std::size_t at, const Vec3& normal) {
  const std::size_t n = loop.size();
  const Vec3 in = points[loop[at]] - points[loop[(at + n - 1) % n]];
  const Vec3 out = points[loop[(at + 1) % n]] - points[loop[at]];
  return std::numbers::pi - std::atan2(in.cross(out).dot(normal) / normal.norm(), in.dot(out));
}

// Merge the triangles of one face into convex polygons: again and again the
// two parts whose union has the smallest angles where they are joined, so
// that corners near 180 degrees — parts that are all but triangles with a
// vertex on a side — come last.  (Any order gives convex parts, and at most
// four times the least possible number of them: Hertel & Mehlhorn 1983.)
std::vector<std::vector<Index>> mergeTriangles(std::span<const Vec3> points,
                                               const std::vector<std::array<Index, 3>>& triangles, const Vec3& normal) {
  std::vector<std::vector<Index>> parts;
  std::unordered_map<std::uint64_t, std::size_t> partOf;   // directed edge -> the part it bounds
  for (const auto& t : triangles) {
    for (int c = 0; c < 3; ++c) partOf[keyOfEdge(t[std::size_t(c)], t[std::size_t((c + 1) % 3)])] = parts.size();
    parts.push_back({t[0], t[1], t[2]});
  }
  // The edges between two triangles, in a fixed order.
  std::vector<std::array<Index, 2>> diagonals;
  for (const auto& [key, part] : partOf) {
    const Index a = Index(key >> 32), b = Index(key & 0xffffffffu);
    if (a < b && partOf.contains(keyOfEdge(b, a))) diagonals.push_back({a, b});
  }
  std::sort(diagonals.begin(), diagonals.end());

  // The union of the parts on the two sides of a diagonal, and the larger of
  // its angles at the ends of the diagonal; empty if it is not convex.
  struct Union {
    std::vector<Index> loop;
    double angle = 0;
  };
  const auto unite = [&](const std::array<Index, 2>& d) {
    Union result;
    const std::size_t p = partOf.at(keyOfEdge(d[0], d[1])), q = partOf.at(keyOfEdge(d[1], d[0]));
    if (p == q) return result;
    // p runs ... a b ..., q runs ... b a ...: p from b round to a, then q
    // from behind a round to before b.
    const auto from = [](const std::vector<Index>& loop, Index start) {
      return std::size_t(std::find(loop.begin(), loop.end(), start) - loop.begin());
    };
    const std::vector<Index> &P = parts[p], &Q = parts[q];
    std::vector<Index> merged;
    for (std::size_t i = 0, s = from(P, d[1]); i < P.size(); ++i) merged.push_back(P[(s + i) % P.size()]);
    for (std::size_t i = 1, s = from(Q, d[0]); i + 1 < Q.size(); ++i) merged.push_back(Q[(s + i) % Q.size()]);
    std::vector<Index> sorted = merged;
    std::sort(sorted.begin(), sorted.end());
    if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end()) return result;   // the parts touch twice
    if (!convex(points, merged, normal)) return result;
    result.angle = std::max(interiorAngle(points, merged, 0, normal), interiorAngle(points, merged, P.size() - 1, normal));
    result.loop = std::move(merged);
    return result;
  };

  while (true) {
    Union best;
    std::size_t chosen = diagonals.size();
    for (std::size_t i = 0; i < diagonals.size(); ++i) {
      Union candidate = unite(diagonals[i]);
      if (candidate.loop.empty() || (chosen < diagonals.size() && !(candidate.angle < best.angle - 1e-9))) continue;
      best = std::move(candidate);
      chosen = i;
    }
    if (chosen == diagonals.size()) break;
    const auto [a, b] = diagonals[chosen];
    const std::size_t p = partOf.at(keyOfEdge(a, b)), q = partOf.at(keyOfEdge(b, a));
    for (std::size_t i = 0; i < parts[q].size(); ++i)
      partOf[keyOfEdge(parts[q][i], parts[q][(i + 1) % parts[q].size()])] = p;
    partOf.erase(keyOfEdge(a, b));
    partOf.erase(keyOfEdge(b, a));
    parts[p] = std::move(best.loop);
    parts[q].clear();
    diagonals.erase(diagonals.begin() + std::ptrdiff_t(chosen));
  }
  std::erase_if(parts, [](const std::vector<Index>& part) { return part.empty(); });
  return parts;
}

Vec3 centroid(const PolyMesh& mesh, const std::vector<Index>& face) {
  Vec3 sum = Vec3::Zero();
  for (Index i : face) sum += mesh.points[i];
  return sum / double(face.size());
}

}  // namespace

const char* keyOf(FaceSplit split) { return split == FaceSplit::Triangles ? "triangles" : "convex"; }

FaceSplit faceSplitOf(std::string_view key) {
  if (key == "triangles") return FaceSplit::Triangles;
  if (key == "convex") return FaceSplit::ConvexParts;
  throw Error("the division of the faces must be \"convex\" or \"triangles\"");
}

const char* keyOf(SubdivisionScheme scheme) {
  return scheme == SubdivisionScheme::CatmullClark ? "catmull-clark" : "doo-sabin";
}

SubdivisionScheme subdivisionSchemeOf(std::string_view key) {
  if (key == "catmull-clark") return SubdivisionScheme::CatmullClark;
  if (key == "doo-sabin") return SubdivisionScheme::DooSabin;
  throw Error("the subdivision scheme must be \"catmull-clark\" or \"doo-sabin\"");
}

PolyMesh convexFaces(std::span<const Vec3> vertices, std::span<const Loops> faces, FaceSplit split) {
  PolyMesh mesh;
  mesh.points.assign(vertices.begin(), vertices.end());
  for (std::size_t f = 0; f < faces.size(); ++f) {
    const Loops& face = faces[f];
    const auto add = [&](std::vector<Index> part) {
      mesh.faces.push_back(std::move(part));
      mesh.origin.push_back(Index(f));
    };
    try {
      if (face.empty() || face[0].size() < 3) throw Error("it has fewer than three vertices");
      for (const auto& loop : face)
        for (Index i : loop)
          if (i >= vertices.size()) throw Error("it refers to a vertex that does not exist");
      const Vec3 normal = loopNormal(vertices, face[0]);
      if (face.size() == 1 && convex(vertices, face[0], normal)) {
        add(face[0]);
        continue;
      }
      const auto triangles = triangulateFaceVertices(vertices, face);
      if (split == FaceSplit::Triangles) {
        for (const auto& t : triangles) add({t[0], t[1], t[2]});
      } else {
        for (auto& part : mergeTriangles(vertices, triangles, normal)) add(std::move(part));
      }
    } catch (const Error& error) {
      throw Error("face " + std::to_string(f + 1) + " cannot be divided: " + error.what());
    }
  }
  return mesh;
}

std::vector<std::array<Index, 2>> dividingEdges(const PolyMesh& mesh) {
  // The face on the left of every directed edge; an edge divides a face of
  // the cage if the faces on its two sides have one origin.
  std::unordered_map<std::uint64_t, Index> left;
  for (std::size_t f = 0; f < mesh.faces.size(); ++f)
    for (std::size_t i = 0, n = mesh.faces[f].size(); i < n; ++i)
      left[keyOfEdge(mesh.faces[f][i], mesh.faces[f][(i + 1) % n])] = Index(f);
  std::vector<std::array<Index, 2>> edges;
  for (const auto& [key, face] : left) {
    const Index a = Index(key >> 32), b = Index(key & 0xffffffffu);
    if (a > b) continue;
    const auto other = left.find(keyOfEdge(b, a));
    if (other != left.end() && mesh.origin[face] != kNoFace && mesh.origin[face] == mesh.origin[other->second])
      edges.push_back({a, b});
  }
  std::sort(edges.begin(), edges.end());
  return edges;
}

PolyMesh catmullClark(const PolyMesh& mesh) {
  const Corners corners(mesh);
  const std::size_t vertexCount = mesh.points.size(), faceCount = mesh.faces.size();
  PolyMesh result;
  result.points.resize(vertexCount + faceCount);

  // Face points: the centroids.
  for (std::size_t f = 0; f < faceCount; ++f) result.points[vertexCount + f] = centroid(mesh, mesh.faces[f]);

  // Edge points: the mean of the two ends and the two face points.  Numbered
  // in the order of the faces, where the edge runs from its lower vertex.
  std::vector<Index> edgePoint(corners.first.back());
  std::vector<Vec3> facePointSum(vertexCount, Vec3::Zero()), midpointSum(vertexCount, Vec3::Zero());
  std::vector<int> valence(vertexCount, 0);
  for (std::size_t f = 0; f < faceCount; ++f) {
    const auto& face = mesh.faces[f];
    for (std::size_t i = 0; i < face.size(); ++i) {
      const Index a = face[i], b = face[(i + 1) % face.size()];
      facePointSum[a] += result.points[vertexCount + f];
      ++valence[a];
      if (a > b) continue;
      const Index twin = corners.twin(a, b);
      const std::size_t g = std::size_t(std::upper_bound(corners.first.begin(), corners.first.end(), twin) -
                                        corners.first.begin()) - 1;
      edgePoint[corners.first[f] + i] = edgePoint[twin] = Index(result.points.size());
      result.points.push_back((mesh.points[a] + mesh.points[b] + result.points[vertexCount + f] +
                               result.points[vertexCount + g]) / 4);
      const Vec3 midpoint = (mesh.points[a] + mesh.points[b]) / 2;
      midpointSum[a] += midpoint;
      midpointSum[b] += midpoint;
    }
  }

  // Vertex points: (Q + 2 R + (n - 3) S) / n, with Q the mean of the face
  // points around the vertex S, R that of the midpoints of its n edges.
  for (std::size_t v = 0; v < vertexCount; ++v) {
    const double n = valence[v];
    result.points[v] = valence[v] == 0 ? mesh.points[v]
                                       : (facePointSum[v] / n + 2 * midpointSum[v] / n + (n - 3) * mesh.points[v]) / n;
  }

  // A quadrilateral at every corner: vertex, edge, face, previous edge.
  // Its diagonal: in a quadrilateral, the diagonal from the vertex to the
  // face point at two opposite corners is parallel to the one between the
  // edge points at the other two; which pair takes which follows the
  // diagonal of the face itself.
  for (std::size_t f = 0; f < faceCount; ++f) {
    const auto& face = mesh.faces[f];
    const std::size_t own = mesh.diagonal.empty() ? 0 : std::size_t(mesh.diagonal[f]);
    for (std::size_t i = 0, n = face.size(); i < n; ++i) {
      result.diagonal.push_back(n == 4 ? char((i + own) % 2) : char(0));
      result.faces.push_back({face[i], edgePoint[corners.first[f] + i], Index(vertexCount + f),
                              edgePoint[corners.first[f] + (i + n - 1) % n]});
      result.origin.push_back(mesh.origin[f]);
    }
  }
  return result;
}

PolyMesh dooSabin(const PolyMesh& mesh) {
  const Corners corners(mesh);
  const std::size_t faceCount = mesh.faces.size();
  PolyMesh result;
  result.points.resize(corners.first.back());

  // A point per corner, and the face of every face.  The weights of Doo and
  // Sabin: (n + 5) / 4n for the corner itself, (3 + 2 cos(2 pi k / n)) / 4n
  // for the vertex k steps away.
  for (std::size_t f = 0; f < faceCount; ++f) {
    const auto& face = mesh.faces[f];
    const std::size_t n = face.size();
    std::vector<double> weight(n);
    for (std::size_t k = 0; k < n; ++k)
      weight[k] = k == 0 ? (double(n) + 5) / (4 * double(n))
                         : (3 + 2 * std::cos(2 * std::numbers::pi * double(k) / double(n))) / (4 * double(n));
    std::vector<Index> inner(n);
    for (std::size_t i = 0; i < n; ++i) {
      Vec3 point = Vec3::Zero();
      for (std::size_t j = 0; j < n; ++j) point += weight[(j + n - i) % n] * mesh.points[face[j]];
      result.points[corners.first[f] + i] = point;
      inner[i] = Index(corners.first[f] + i);
    }
    result.faces.push_back(std::move(inner));
    result.origin.push_back(mesh.origin[f]);
  }

  // The corner after `corner` in its face, and the one before it.
  const auto faceOf = [&](Index corner) {
    return std::size_t(std::upper_bound(corners.first.begin(), corners.first.end(), corner) - corners.first.begin()) - 1;
  };
  const auto step = [&](Index corner, std::size_t by) {
    const std::size_t f = faceOf(corner), n = mesh.faces[f].size();
    return Index(corners.first[f] + (corner - corners.first[f] + by) % n);
  };

  // A quadrilateral per edge a-b, between face A (which runs a -> b) and
  // face B: A's points at b and a, then B's at a and b.
  for (std::size_t f = 0; f < faceCount; ++f) {
    const auto& face = mesh.faces[f];
    for (std::size_t i = 0; i < face.size(); ++i) {
      const Index a = face[i], b = face[(i + 1) % face.size()];
      if (a > b) continue;
      const Index atA = Index(corners.first[f] + i), atB = corners.twin(a, b);   // corners of a in A, of b in B
      result.faces.push_back({step(atA, 1), atA, step(atB, 1), atB});
      result.origin.push_back(kNoFace);
    }
  }

  // A face per vertex: the points of the corners around it.  After the
  // corner of face A comes that of the face across the edge that arrives at
  // the vertex in A.  (A vertex where the surface touches itself has several
  // such rings, and gets a face for each.)
  std::vector<char> visited(corners.first.back(), 0);
  for (std::size_t f = 0; f < faceCount; ++f) {
    const auto& face = mesh.faces[f];
    for (std::size_t i = 0; i < face.size(); ++i) {
      const Index start = Index(corners.first[f] + i);
      if (visited[start]) continue;
      std::vector<Index> ring;
      for (Index corner = start; !visited[corner];) {
        visited[corner] = 1;
        ring.push_back(corner);
        const std::size_t g = faceOf(corner), n = mesh.faces[g].size();
        const std::size_t at = corner - corners.first[g];
        corner = corners.twin(mesh.faces[g][(at + n - 1) % n], mesh.faces[g][at]);
      }
      if (ring.size() < 3) continue;   // a vertex of two edges: its two edge faces close the surface
      result.faces.push_back(std::move(ring));
      result.origin.push_back(kNoFace);
    }
  }
  return result;
}

PolyMesh subdivide(const PolyMesh& mesh, SubdivisionScheme scheme, int levels, std::size_t maxFaces, int* done) {
  PolyMesh result = mesh;
  int steps = 0;
  for (; steps < levels; ++steps) {
    // Faces after the step: one per corner (Catmull-Clark), or one per
    // face, edge and vertex (Doo-Sabin).
    std::size_t cornerCount = 0;
    for (const auto& face : result.faces) cornerCount += face.size();
    const std::size_t next = scheme == SubdivisionScheme::CatmullClark
                                 ? cornerCount
                                 : result.faces.size() + cornerCount / 2 + result.points.size();
    if (next > maxFaces) break;
    result = scheme == SubdivisionScheme::CatmullClark ? catmullClark(result) : dooSabin(result);
  }
  if (done) *done = steps;
  return result;
}

Surface triangulate(const PolyMesh& mesh) {
  Surface surface;
  surface.mesh.points = mesh.points;
  for (std::size_t f = 0; f < mesh.faces.size(); ++f) {
    const auto& face = mesh.faces[f];
    const std::size_t start = face.size() == 4 && !mesh.diagonal.empty() ? std::size_t(mesh.diagonal[f]) : 0;
    for (std::size_t i = 1; i + 1 < face.size(); ++i) {
      surface.mesh.triangles.push_back({face[start], face[(start + i) % face.size()], face[(start + i + 1) % face.size()]});
      surface.triangleFace.push_back(mesh.origin[f]);
    }
  }
  return surface;
}

}  // namespace poly
