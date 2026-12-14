// Designer: runs the Scheme construction and reads its results.
//
// The reading follows the original viewer (molihua/viewer/ph-gb.cc,
// PHGB::reload): the same global variables of the script, taken apart the
// same way.  The difference is that nothing here trusts their shape — the
// script can be edited while the program runs.
#include "poly/design.hh"

#include <af/geom/types.hh>

#include <cmath>
#include <cstdio>
#include <utility>

namespace poly {

namespace {

struct BlendName {
  DirectionBlend blend;
  const char* symbol;
  const char* label;
};

// In the order of the enumeration, which is the order of the original
// program's list.
constexpr BlendName kBlends[kDirectionBlendCount] = {
    {DirectionBlend::None, "none", "None"},
    {DirectionBlend::Cubic, "cubic", "Cubic"},
    {DirectionBlend::CubicSimple, "cubic-simple", "Cubic - simple"},
    {DirectionBlend::CubicNoAlpha, "cubic-no-alpha", "Cubic - no alpha"},
    {DirectionBlend::CubicTomiSimple, "cubic-tomi-simple", "CubicTomi - simple"},
    {DirectionBlend::CubicPetiSimple, "cubic-peti-simple", "CubicPeti - simple"},
    {DirectionBlend::Magic, "magic", "Magic"},
    {DirectionBlend::CubicLinear, "cubic-linear", "Cubic - linear"},
    {DirectionBlend::CubicLinearC0, "cubic-linear-c0", "Cubic - linear C0"},
    {DirectionBlend::QuarticSimple, "quartic-simple", "Quartic - simple"},
    {DirectionBlend::QuarticNoAlpha, "quartic-no-alpha", "Quartic - no alpha"},
    {DirectionBlend::QuarticTomiSimple, "quartic-tomi-simple", "QuarticTomi - simple"},
    {DirectionBlend::QuarticTomiNoAlpha, "quartic-tomi-no-alpha", "QuarticTomi - no alpha"},
    {DirectionBlend::Quintic, "quintic", "Quintic"},
    {DirectionBlend::QuinticTomi, "quintic-tomi", "QuinticTomi"},
};

using Value = Scheme::Value;

// A point: a list of three numbers.
Vec3 readPoint(const Value& value) {
  Vec3 point;
  Value rest = value;
  for (int i = 0; i < 3; ++i, rest = rest.cdr()) point[i] = rest.car().number();
  return point;
}

// A loop of the offset polygon or of a chamfer: a list of indices, where a
// pair (a . b) stands for the two offset vertices of a concave corner.  The
// pair is flattened in the given order.
std::vector<Index> readIndices(Value list, bool pairsReversed, std::size_t limit) {
  list.length();  // throws unless it is a proper list (a circular one would never end)
  std::vector<Index> indices;
  const auto add = [&](const Value& value) {
    const std::size_t index = value.index();
    if (index >= limit) throw SchemeError("index " + std::to_string(index) + " is out of range");
    indices.push_back(Index(index));
  };
  for (; !list.isNull(); list = list.cdr()) {
    const Value item = list.car();
    if (item.isPair()) {
      add(pairsReversed ? item.cdr() : item.car());
      add(pairsReversed ? item.car() : item.cdr());
    } else {
      add(item);
    }
  }
  return indices;
}

// A list of loops.
Loops readLoops(Value list, std::size_t limit) {
  list.length();
  Loops loops;
  for (; !list.isNull(); list = list.cdr()) loops.push_back(readIndices(list.car(), false, limit));
  return loops;
}

// A double as Scheme reads it back exactly.
std::string literal(double x) {
  if (std::isnan(x)) return "+nan.0";
  if (std::isinf(x)) return x > 0 ? "+inf.0" : "-inf.0";
  char buffer[40];
  std::snprintf(buffer, sizeof buffer, "%.17g", x);
  std::string text = buffer;
  // "1" would be read as an exact integer: keep the number a float.
  if (text.find_first_of(".en") == std::string::npos) text += ".0";
  return text;
}

// Throws Error unless `model` is (vertices faces) with every vertex three
// numbers and every loop at least three existing vertices.
void checkModel(const Value& model) {
  const Value vertices = model.car(), faces = model.cdr().car();
  const std::size_t vertexCount = vertices.vectorLength();
  if (vertexCount == 0 || faces.vectorLength() == 0)
    throw Error("no polyhedron in the file (it needs `v x y z` and `f i j k ...` lines)");
  for (std::size_t i = 0; i < vertexCount; ++i) {
    const Value vertex = vertices.vectorAt(i);
    bool good = !vertex.isNull() && vertex.length() == 3;
    for (std::size_t c = 0; good && c < 3; ++c) good = vertex.at(c).isNumber();
    if (!good) throw Error("vertex " + std::to_string(i + 1) + " is not three numbers");
  }
  for (std::size_t f = 0; f < faces.vectorLength(); ++f) {
    for (Value loops = faces.vectorAt(f); !loops.isNull(); loops = loops.cdr()) {
      const Value loop = loops.car();
      if (loop.isNull() || loop.length() < 3)
        throw Error("face " + std::to_string(f + 1) + " has a loop of fewer than three vertices");
      for (Value rest = loop; !rest.isNull(); rest = rest.cdr()) {
        const Value index = rest.car();
        // (The reader has subtracted 1: a "0" or negative index of the file is -1 or less here.)
        if (!index.isInteger() || !index.isNumber() || index.number() < 0 || index.number() >= double(vertexCount))
          throw Error("face " + std::to_string(f + 1) + " refers to a vertex that does not exist");
      }
    }
  }
}

}  // namespace

const char* symbolOf(DirectionBlend blend) { return kBlends[std::size_t(blend)].symbol; }
const char* labelOf(DirectionBlend blend) { return kBlends[std::size_t(blend)].label; }

DirectionBlend directionBlendOf(std::string_view symbol) {
  for (const BlendName& name : kBlends)
    if (symbol == name.symbol) return name.blend;
  throw Error("unknown direction blend type: " + std::string(symbol));
}

bool Ribbon::finite() const {
  for (const auto* row : {&boundary, &inner})
    for (const Vec3& p : *row)
      if (!p.allFinite()) return false;
  return true;
}

double Design::diagonal() const {
  af::Box3 box;
  for (const Vec3& v : vertices) box.extend(v);
  return box.diagonal();
}

Designer::Designer(std::string script) : script_(std::move(script)) {
  pushParameters();
  scheme_.load(script_, "script");
}

void Designer::setScript(std::string script) {
  script_ = std::move(script);
  scheme_.load(script_, "script");
  // The script may define the shape parameters itself.
  pullParameters();
  // Loading the script has reset its global variables, the cage among them
  // (`(define vertices #f)`): give it the model again, as the original
  // program did on every reload.  `%model` is the host's own variable and
  // holds the cage with the vertices as they have been moved since.
  if (hasModel_) run("(set-model! %model)");
}

std::string Designer::evaluate(std::string_view code) {
  std::string output;
  // The code sees the parameters as they are set here, and what it leaves
  // of them is read back.
  pushParameters();
  try {
    const Value value = scheme_.load(code, "console");
    output = scheme_.takeOutput();
    if (!output.empty() && output.back() != '\n') output += '\n';
    output += value.repr();
  } catch (const SchemeError&) {
    scheme_.takeOutput();
    pullParameters();  // what ran before the error may have set some
    throw;
  }
  pullParameters();
  return output;
}

// The parameters are plain global variables of the script, set before it runs
// — as the original viewer's option panel did.
void Designer::pushParameters() {
  scheme_.define("fullness", parameters.fullness);
  scheme_.define("edge-based-offsets?", parameters.edgeBasedOffsets);
  scheme_.define("shrink-inwards?", parameters.shrinkInwards);
  scheme_.define("shrink-outwards?", parameters.shrinkOutwards);
  scheme_.define("tangent-scale", parameters.tangentScale);
  scheme_.define("midvector-scale", parameters.midvectorScale);
  scheme_.defineSymbol("direction-blend-type", symbolOf(parameters.blend));
  scheme_.define("cubic-cross-degree?", parameters.cubicCrossDegree);
  scheme_.defineFalse("only-one-patch");
}

// Read them back after code of the user ran.  A variable that no longer holds
// a usable value is left as it is in `parameters` (and is put right by the
// next pushParameters()).
void Designer::pullParameters() {
  const auto number = [&](const char* name, double& target) {
    if (!scheme_.defined(name)) return;
    const Value value = scheme_.variable(name);
    if (value.isNumber() && std::isfinite(value.number())) target = value.number();
  };
  const auto flag = [&](const char* name, bool& target) {
    if (scheme_.defined(name)) target = scheme_.variable(name).boolean();
  };
  number("fullness", parameters.fullness);
  flag("edge-based-offsets?", parameters.edgeBasedOffsets);
  flag("shrink-inwards?", parameters.shrinkInwards);
  flag("shrink-outwards?", parameters.shrinkOutwards);
  number("tangent-scale", parameters.tangentScale);
  number("midvector-scale", parameters.midvectorScale);
  flag("cubic-cross-degree?", parameters.cubicCrossDegree);
  if (scheme_.defined("direction-blend-type")) {
    const Value value = scheme_.variable("direction-blend-type");
    if (value.isSymbol()) {
      // An unknown symbol selects the script's default branch, which is Cubic.
      const std::string symbol = value.symbol();
      parameters.blend = DirectionBlend::Cubic;
      for (const BlendName& name : kBlends)
        if (symbol == name.symbol) parameters.blend = name.blend;
    }
  }
}

void Designer::loadModel(std::string_view objText) {
  // Parse with the script's own reader: whether a coordinate is an exact
  // integer or a float is decided there, and the construction is sensitive
  // to it (it compares points with equal?).
  scheme_.define("%model-text", objText);
  const Value model = [&] {
    try {
      return scheme_.eval("(define %candidate (read-obj-string %model-text)) %candidate");
    } catch (const SchemeError& error) {
      // Nothing has changed yet: this is a file that cannot be read, not a
      // construction that failed.
      throw Error(std::string("the file could not be read as a polyhedron (") + error.what() + ")");
    }
  }();

  // Check what was read before the construction meets it: its own messages
  // for a broken file are those of a failed (car ...) somewhere.
  try {
    checkModel(model);
  } catch (const SchemeError& error) {  // not even the shape of a model (an edited reader)
    throw Error(std::string("the file could not be read as a polyhedron (") + error.what() + ")");
  }

  // Accepted: only now does it become the model (`%model` is what a new
  // script is given, see setScript()).
  scheme_.eval("(define %model %candidate)");
  hasModel_ = true;
  design_ = {};
  run("(set-model! %model)");
}

void Designer::moveVertex(std::size_t vertex, const Vec3& position) {
  if (!hasModel_ || vertex >= design_.vertices.size()) throw Error("there is no such vertex");
  if (!position.allFinite()) throw Error("the position must be finite");
  scheme_.eval("(vector-set! vertices " + std::to_string(vertex) + " (list " + literal(position.x()) + " " +
               literal(position.y()) + " " + literal(position.z()) + "))");
  update();
}

void Designer::update() {
  if (hasModel_) run("(update-model)");
}

// Hand the parameters to the script, evaluate `code` — which computes the
// model — and read the results.  On failure the design keeps the cage only:
// the one the script holds if that can be read (`set-model!` stores the cage
// before it computes), else the one shown so far.
void Designer::run(const char* code) {
  lastError_.clear();
  try {
    pushParameters();
    scheme_.eval(code);
    readCage();
    readResults();
  } catch (const SchemeError& error) {
    lastError_ = error.what();
    const Design previous = std::move(design_);
    design_ = {};
    try {
      readCage();
    } catch (const SchemeError&) {
      design_ = {};
      design_.vertices = previous.vertices;
      design_.faces = previous.faces;
    }
    throw;
  }
}

void Designer::readCage() {
  const Value vertices = scheme_.variable("vertices"), faces = scheme_.variable("faces");
  Design design;
  const std::size_t vertexCount = vertices.vectorLength();
  design.vertices.reserve(vertexCount);
  for (std::size_t i = 0; i < vertexCount; ++i) design.vertices.push_back(readPoint(vertices.vectorAt(i)));
  design.faces.reserve(faces.vectorLength());
  for (std::size_t f = 0; f < faces.vectorLength(); ++f)
    design.faces.push_back(readLoops(faces.vectorAt(f), vertexCount));
  design_ = std::move(design);
}

// Everything but the cage.  design_ is replaced only if all of it can be read.
void Designer::readResults() {
  Design design = design_;
  const std::size_t faceCount = design.faces.size(), vertexCount = design.vertices.size();

  // Offset polygons.
  const Value offsetVertices = scheme_.variable("offset-vertices");
  const std::size_t offsetCount = offsetVertices.vectorLength();
  design.offsetVertices.reserve(offsetCount);
  for (std::size_t i = 0; i < offsetCount; ++i)
    design.offsetVertices.push_back(readPoint(offsetVertices.vectorAt(i)));
  const Value offsetFaces = scheme_.variable("offset-faces");
  if (offsetFaces.vectorLength() != faceCount) throw SchemeError("offset-faces does not match faces");
  for (std::size_t f = 0; f < faceCount; ++f)
    design.offsetFaces.push_back(readLoops(offsetFaces.vectorAt(f), offsetCount));

  // Ribbons: per face a list of loops, per loop a list of ribbons, a ribbon
  // being (first-row . second-row), both lists of points.
  const Value ribbons = scheme_.variable("ribbons");
  if (ribbons.vectorLength() != faceCount) throw SchemeError("ribbons does not match faces");
  design.ribbons.resize(faceCount);
  for (std::size_t f = 0; f < faceCount; ++f) {
    ribbons.vectorAt(f).length();  // (proper lists throughout: see readIndices)
    for (Value loops = ribbons.vectorAt(f); !loops.isNull(); loops = loops.cdr()) {
      auto& loop = design.ribbons[f].emplace_back();
      loops.car().length();
      for (Value sides = loops.car(); !sides.isNull(); sides = sides.cdr()) {
        Ribbon& ribbon = loop.emplace_back();
        sides.car().car().length();
        sides.car().cdr().length();
        for (Value row = sides.car().car(); !row.isNull(); row = row.cdr())
          ribbon.boundary.push_back(readPoint(row.car()));
        for (Value row = sides.car().cdr(); !row.isNull(); row = row.cdr())
          ribbon.inner.push_back(readPoint(row.car()));
        if (ribbon.boundary.size() < 2 || ribbon.boundary.size() != ribbon.inner.size())
          throw SchemeError("a ribbon of face " + std::to_string(f + 1) + " does not have two equal rows");
      }
    }
    if (design.ribbons[f].size() != design.faces[f].size())
      throw SchemeError("the ribbons of face " + std::to_string(f + 1) + " do not match its loops");
  }

  // Lines for experiments.
  if (const Value lines = scheme_.variable("misc-lines"); !lines.isFalse()) lines.length();
  for (Value lines = scheme_.variable("misc-lines"); !lines.isFalse() && !lines.isNull(); lines = lines.cdr())
    design.miscLines.push_back({readPoint(lines.car().car()), readPoint(lines.car().cdr())});

  // Chamfers.  (The pair of a concave corner is listed the other way round
  // here than in the offset polygon: the chamfer runs against the face.)
  Value chamfers = scheme_.eval("(map chamfer (range 0 (vector-length vertices)))");
  chamfers.length();
  design.chamfers.reserve(vertexCount);
  for (; !chamfers.isNull(); chamfers = chamfers.cdr())
    design.chamfers.push_back(readIndices(chamfers.car(), true, offsetCount));
  if (design.chamfers.size() != vertexCount) throw SchemeError("there is not one chamfer per vertex");

  // The auxiliary polyhedron, (vertices . faces) with the offset vertices.
  const Value auxiliary = scheme_.eval("(auxiliary-polyhedron)").cdr();
  design.auxiliaryFaces.reserve(auxiliary.vectorLength());
  for (std::size_t f = 0; f < auxiliary.vectorLength(); ++f)
    design.auxiliaryFaces.push_back(readLoops(auxiliary.vectorAt(f), offsetCount));

  design.complete = true;
  design_ = std::move(design);
}

std::string Designer::show(std::string_view procedure, long face) {
  // The name goes into code: it must be an identifier of the expected kind.
  if (procedure.substr(0, 5) != "show-" ||
      procedure.find_first_not_of("abcdefghijklmnopqrstuvwxyz-") != std::string_view::npos)
    throw Error("not a show procedure: " + std::string(procedure));
  if (!design_.complete) throw Error("there is no model to write");
  if (face >= long(design_.faces.size())) throw Error("there is no such face");
  if (face >= 0) scheme_.define("only-one-patch", face);
  try {
    const std::string text =
        scheme_.eval("(with-output-to-string " + std::string(procedure) + ")").string();
    scheme_.defineFalse("only-one-patch");
    return text;
  } catch (...) {
    scheme_.defineFalse("only-one-patch");
    throw;
  }
}

std::string Designer::patchFile(std::size_t face) {
  if (!design_.complete || face >= design_.faces.size()) throw Error("there is no such face");
  return scheme_
      .eval("(with-output-to-string (lambda () (show-patch-mgbs (vector-ref ribbons " + std::to_string(face) + "))))")
      .string();
}

}  // namespace poly
