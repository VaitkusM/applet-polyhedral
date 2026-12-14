// Scene objects of this applet: what the stock objects of the framework do
// not offer — meshes and lines that keep colours of their own whatever the
// shading of the surface is, and the vertices of the cage as handles.
#pragma once

#include <af/af.hh>

#include <array>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace ph {

// A mesh drawn plainly in its own colour, with flat faces (a polyhedron): the
// cage, the auxiliary polyhedron, the chamfers.  The display options of the
// surface (curvature maps, wireframe, ...) do not apply to it.
class FlatMesh : public af::Object {
public:
  using af::Object::Object;

  af::Vec3 color{0.5, 0.5, 0.5};
  double opacity = 1.0;

  void setMesh(const af::TriMesh& mesh) {
    // Every triangle gets vertices of its own, with the normal of the
    // triangle: no shading across the edges of the polyhedron.
    mesh_ = {};
    normals_.clear();
    for (const auto& t : mesh.triangles) {
      const af::Vec3 &a = mesh.points[t[0]], &b = mesh.points[t[1]], &c = mesh.points[t[2]];
      af::Vec3 normal = (b - a).cross(c - a);
      if (normal.norm() > 0) normal.normalize();
      const af::Index first = af::Index(mesh_.points.size());
      for (const af::Vec3* p : {&a, &b, &c}) {
        mesh_.points.push_back(*p);
        normals_.push_back(normal);
      }
      mesh_.triangles.push_back({first, first + 1, first + 2});
    }
    dirty_ = true;
    touch();
  }

  af::Box3 bounds() const override { return mesh_.bounds(); }

  void draw(const af::DrawContext& context) override {
    if (dirty_) {
      buffers_.set(mesh_, normals_);
      dirty_ = false;
    }
    if (buffers_.empty()) return;
    af::Style plain = context.style;
    plain.shading = af::Shading::Plain;
    plain.color = color;
    plain.solid = true;
    plain.wireframe = false;
    plain.surfaceOpacity = opacity;
    context.renderer.drawMesh(buffers_, plain);
  }

private:
  af::TriMesh mesh_;
  std::vector<af::Vec3> normals_;
  af::MeshBuffers buffers_;
  bool dirty_ = true;
};

// Line segments in several colours (the ribbons, one colour per side).
class ColoredLines : public af::Object {
public:
  using af::Object::Object;

  float width = 4.0f;  // in pixels, times Style::curveScale

  void clear() {
    groups_.clear();
    touch();
  }
  // Append a polyline through `points` in the given colour.
  void addPolyline(const af::Vec3& color, std::span<const af::Vec3> points, bool closed = false) {
    Group& group = groups_[{color.x(), color.y(), color.z()}];
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
      group.endpoints.push_back(points[i]);
      group.endpoints.push_back(points[i + 1]);
    }
    if (closed && points.size() > 2) {
      group.endpoints.push_back(points.back());
      group.endpoints.push_back(points.front());
    }
    group.dirty = true;
    touch();
  }

  af::Box3 bounds() const override {
    af::Box3 box;
    for (const auto& [color, group] : groups_)
      for (const af::Vec3& p : group.endpoints) box.extend(p);
    return box;
  }

  void draw(const af::DrawContext& context) override {
    for (auto& [color, group] : groups_) {
      if (group.dirty) {
        group.buffers.setSegments(group.endpoints);
        group.dirty = false;
      }
      context.renderer.drawLines(group.buffers, {color[0], color[1], color[2]},
                                 width * context.style.curveScale, af::look::kLineDepthBias, context.style);
    }
  }

private:
  struct Group {
    std::vector<af::Vec3> endpoints;
    af::LineBuffers buffers;
    bool dirty = true;
  };
  std::map<std::array<double, 3>, Group> groups_;
};

// The edges of the cage; its vertices are handles while `editable` is set.
// A dragged vertex is only recorded here — the applet's onEdit() hands it to
// the construction and rebuilds everything, this object included.
class CageNet : public af::LinesObject {
public:
  using af::LinesObject::LinesObject;

  bool editable = false;

  void setCage(std::span<const af::Vec3> vertices, std::span<const std::vector<std::vector<af::Index>>> faces) {
    vertices_.assign(vertices.begin(), vertices.end());
    clear();
    for (const auto& face : faces) {
      for (const auto& loop : face) {
        std::vector<af::Vec3> points;
        for (af::Index i : loop) points.push_back(vertices_[i]);
        addPolyline(points, true);
      }
    }
  }
  const std::vector<af::Vec3>& vertices() const { return vertices_; }

  af::Box3 bounds() const override {
    af::Box3 box;
    for (const af::Vec3& p : vertices_) box.extend(p);
    return box;
  }
  std::span<const af::Vec3> handles(const af::Style&) const override {
    return editable ? std::span<const af::Vec3>(vertices_) : std::span<const af::Vec3>();
  }
  void moveHandle(std::size_t index, const af::Vec3& position) override {
    if (index < vertices_.size()) vertices_[index] = position;
  }

private:
  std::vector<af::Vec3> vertices_;
};

}  // namespace ph
