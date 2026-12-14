#include "poly/export.hh"

#include <cstdio>

namespace poly {

namespace {

// Shortest text that reads back as the same double.
void append(std::string& out, double x) {
  char buffer[32];
  std::snprintf(buffer, sizeof buffer, "%.17g", x);
  double back = 0;
  for (int digits = 6; digits < 17; ++digits) {
    char shorter[32];
    std::snprintf(shorter, sizeof shorter, "%.*g", digits, x);
    if (std::sscanf(shorter, "%lf", &back) == 1 && back == x) {
      out += shorter;
      return;
    }
  }
  out += buffer;
}

void appendPoint(std::string& out, const Vec3& p) {
  for (int c = 0; c < 3; ++c) {
    out += ' ';
    append(out, p[c]);
  }
}

}  // namespace

std::string meshToObj(const af::TriMesh& mesh) {
  std::string out;
  for (const Vec3& p : mesh.points) {
    out += 'v';
    appendPoint(out, p);
    out += '\n';
  }
  for (const auto& t : mesh.triangles)
    out += "f " + std::to_string(t[0] + 1) + " " + std::to_string(t[1] + 1) + " " + std::to_string(t[2] + 1) + "\n";
  return out;
}

std::string meshToStl(const af::TriMesh& mesh, std::string_view name) {
  std::string out = "solid " + std::string(name) + "\n";
  for (const auto& t : mesh.triangles) {
    const Vec3 &a = mesh.points[t[0]], &b = mesh.points[t[1]], &c = mesh.points[t[2]];
    Vec3 normal = (b - a).cross(c - a);
    const double length = normal.norm();
    if (length > 0) normal /= length;
    out += "facet normal";
    appendPoint(out, normal);
    out += "\n  outer loop\n";
    for (const Vec3* p : {&a, &b, &c}) {
      out += "    vertex";
      appendPoint(out, *p);
      out += '\n';
    }
    out += "  endloop\nendfacet\n";
  }
  out += "endsolid " + std::string(name) + "\n";
  return out;
}

std::string offsetsToObj(Designer& designer, long face) { return designer.show("show-offsets", face); }
std::string chamfersToObj(Designer& designer, long face) { return designer.show("show-chamfers", face); }
std::string controlsToObj(Designer& designer, long face) { return designer.show("show-controls", face); }

}  // namespace poly
