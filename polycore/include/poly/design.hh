// Design: a polyhedral cage and what the construction makes of it.
//
// The construction itself is Scheme code (data/scheme/molihua.scm, run by
// poly::Scheme).  A Designer owns the interpreter, hands it the cage and the
// shape parameters, runs it, and copies the results into plain C++ data — a
// Design — for whoever draws, evaluates or exports them:
//
//   poly::Designer designer(scriptText);          // the text of molihua.scm
//   designer.loadModel(objText);                  // throws poly::Error
//   const poly::Design& design = designer.design();
//   design.ribbons[face][loop][side]              // -> poly/surface.hh
//
// Terms, as in the paper (see docs/method.md):
//   cage       the input polyhedron: planar faces, each an outer loop of
//              vertices and any number of inner loops (holes);
//   offset     the smaller copy of a face inside it; its vertices are the
//              "offset vertices";
//   chamfer    the polygon of the offset vertices around one cage vertex (the
//              paper's vertex facet): the corner of the cage is cut off there;
//   ribbon     the control points of one side of one face: the boundary curve
//              of the face's patch along that side, and how the patch leaves it.
#pragma once

#include "poly/scheme.hh"

#include <af/geom/types.hh>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace poly {

using af::Index;
using af::Vec3;

/// Thrown for input that cannot be used (a model the construction fails on,
/// an argument out of range); what() can be shown to the user.
using Error = af::Error;

/// How the ribbons of the two faces at an edge are made to share their tangent
/// planes (`direction-blend-type` in the Scheme code).  Magic is the method of
/// the paper; None leaves the preliminary ribbons as they are (no G1); the
/// others are experiments of the original program and are kept as they were.
enum class DirectionBlend {
  None,
  Cubic,
  CubicSimple,
  CubicNoAlpha,
  CubicTomiSimple,
  CubicPetiSimple,
  Magic,
  CubicLinear,
  CubicLinearC0,
  QuarticSimple,
  QuarticNoAlpha,
  QuarticTomiSimple,
  QuarticTomiNoAlpha,
  Quintic,
  QuinticTomi,
};
inline constexpr std::size_t kDirectionBlendCount = 15;

/// The Scheme symbol of a blend type ("magic", "cubic-tomi-simple", ...).
const char* symbolOf(DirectionBlend blend);
/// Its name in the interface, as in the original program ("Magic", "CubicTomi - simple", ...).
const char* labelOf(DirectionBlend blend);
/// The blend type with the given Scheme symbol; throws Error for an unknown one.
DirectionBlend directionBlendOf(std::string_view symbol);

/// The shape parameters of the construction.  The defaults are those of the
/// original program, and of the paper.
struct Parameters {
  /// Size of the offsets as a fraction of the largest possible, in (0, 1):
  /// with a large value the surface follows the cage closely, with a small
  /// one it is rounder.
  double fullness = 0.7;
  /// Use one offset distance on both faces of an edge: the smaller.
  bool edgeBasedOffsets = false;
  /// The two halves of the correction of tilted chamfers (paper, Sec. 5.2):
  /// moving the offset line of the face the chamfer leans over inwards, and
  /// those of the other two faces outwards.
  bool shrinkInwards = true;
  bool shrinkOutwards = true;
  /// Scaling of the ribbons at 3-sided chamfers (4/3 in the paper).
  double tangentScale = 4.0 / 3.0;
  /// Scaling of the middle cross-derivative of the cubic, quartic and quintic
  /// direction blends; Magic does not use it.
  double midvectorScale = 1.0;
  DirectionBlend blend = DirectionBlend::Magic;
  /// Quartic and quintic blends: scale the cross-derivatives as for a cubic
  /// ribbon.
  bool cubicCrossDegree = true;

  bool operator==(const Parameters&) const = default;
};

/// Limits of the parameters, as in the original program's option panel.
namespace limits {
inline constexpr double kMinFullness = 0.01, kMaxFullness = 0.99;
inline constexpr double kMinScale = 0.01, kMaxScale = 10.0;
}  // namespace limits

/// One side of one face.  Both rows have the same number of control points,
/// degree + 1 (4 for the cubic blends, 5 and 6 for the quartic and quintic
/// ones): `boundary` is the Bezier curve along the side, `inner` the second
/// row.  The ribbon is the surface that is this Bezier curve in one direction
/// and linear from `boundary` to `inner` in the other.
struct Ribbon {
  std::vector<Vec3> boundary;
  std::vector<Vec3> inner;

  std::size_t degree() const { return boundary.size() - 1; }
  /// False if a coordinate is NaN or infinite (a degenerate configuration).
  bool finite() const;
  bool operator==(const Ribbon&) const = default;
};

/// A polygon with holes: loops[0] is the outer loop, the others the holes,
/// each a list of vertex indices.
using Loops = std::vector<std::vector<Index>>;

/// The results of the construction for one cage, as plain data.
struct Design {
  // The cage.  faces[f] has its outer loop counter-clockwise seen from
  // outside and its holes clockwise.
  std::vector<Vec3> vertices;
  std::vector<Loops> faces;

  // The offset polygons: offsetFaces[f][l] indexes offsetVertices.  A concave
  // corner of a face has two offset vertices (one on each side's offset
  // line), listed one after the other, so a loop here may be longer than the
  // loop of the face.
  std::vector<Vec3> offsetVertices;
  std::vector<Loops> offsetFaces;

  // chamfers[v]: the offset vertices around cage vertex v, in order around it.
  std::vector<std::vector<Index>> chamfers;

  // ribbons[f][l][s]: side s (from vertex s to vertex s + 1) of loop l of face f.
  std::vector<std::vector<std::vector<Ribbon>>> ribbons;

  // The auxiliary polyhedron: the offset faces, the chamfers and one
  // quadrilateral per cage edge between them.  Its vertices are the offset
  // vertices.
  std::vector<Loops> auxiliaryFaces;

  // Line segments the script wants shown (`misc-lines`, for experiments).
  std::vector<std::array<Vec3, 2>> miscLines;

  /// True once the construction has succeeded for the cage: everything above
  /// is filled.  False after a failure: only the cage is (if it could be read).
  bool complete = false;

  /// Length of the diagonal of the cage's bounding box (0 without vertices).
  double diagonal() const;
};

class Designer {
public:
  /// Starts an interpreter and evaluates `script`, the text of molihua.scm
  /// (or of a variant of it).  Throws SchemeError if that fails.
  explicit Designer(std::string script);

  // --- The script ------------------------------------------------------------------
  const std::string& script() const { return script_; }
  /// Evaluate another version of the script and compute the model anew with
  /// it.  Throws SchemeError if the script fails to evaluate — the
  /// definitions it made up to that point stay — or the construction does
  /// (see update()).
  void setScript(std::string script);
  /// Evaluate a piece of code (the console): returns what it printed,
  /// followed by the value of its last form.  The shape parameters are read
  /// back afterwards, so (set! fullness 0.5) arrives in `parameters`; the
  /// model is not recomputed (call update()).  Throws SchemeError.
  std::string evaluate(std::string_view code);
  Scheme& scheme() { return scheme_; }

  // --- The cage ----------------------------------------------------------------------
  /// Read a cage: an OBJ file, with `#h N` after a face that has N holes (the
  /// next N faces are its holes).  It is parsed by the script (`read-obj`).
  /// Then update().  Throws Error if the text is not a usable polyhedron —
  /// nothing changes then — and SchemeError if the construction fails for
  /// it: the cage is replaced all the same, and design().complete is false.
  void loadModel(std::string_view objText);
  /// Move a vertex of the cage, then update().
  void moveVertex(std::size_t vertex, const Vec3& position);
  bool hasModel() const { return hasModel_; }

  // --- The construction ----------------------------------------------------------------
  /// The shape parameters; change them and call update().
  Parameters parameters;
  /// Run the construction for the current cage and parameters and read its
  /// results.  Throws SchemeError if it fails: design() then has the cage
  /// only, and lastError() the message.
  void update();
  const Design& design() const { return design_; }
  /// The message of the failure that left the design incomplete, or empty.
  const std::string& lastError() const { return lastError_; }

  // --- Text output of the script (poly/export.hh wraps these) --------------------------
  /// The output of a `show-...` procedure of the script called without
  /// arguments, e.g. "show-offsets"; `face` >= 0 restricts it to one face
  /// (the script's `only-one-patch`).  Throws SchemeError.
  std::string show(std::string_view procedure, long face = -1);
  /// The ribbons of one face as an MGBS file (`show-patch-mgbs`).
  std::string patchFile(std::size_t face);

private:
  void run(const char* code);
  void pushParameters();
  void pullParameters();
  void readCage();
  void readResults();

  Scheme scheme_;
  std::string script_;
  Design design_;
  std::string lastError_;
  bool hasModel_ = false;
};

}  // namespace poly
