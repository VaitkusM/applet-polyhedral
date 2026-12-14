// The construction against the original: every line of reference.txt — what
// the original molihua.scm computes under Guile for a model and a variant of
// the parameters — must be what polycore computes.  See tools/reference/.
#include <poly/design.hh>

#include "helpers.hh"

#include <doctest.h>

#include <cmath>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

// The checksums of tools/reference/guile-reference.scm.
struct Checksum {
  std::uint64_t state = 12345;
  double sum = 0, scale = 0;
  long nonFinite = 0;
  std::uint64_t hash = 7;

  void add(double x) {
    state = (1103515245u * state + 12345u) % 2147483648u;
    const double weight = 0.5 + double(state) / 2147483648.0;
    if (!std::isfinite(x)) {
      ++nonFinite;
    } else {
      sum += weight * x;
      scale += weight * std::abs(x);
    }
  }
  void add(const poly::Vec3& p) {
    for (int c = 0; c < 3; ++c) add(p[c]);
  }
  void addIndex(std::uint64_t i) { hash = (hash * 31 + i + 1) % 1000000007u; }
  void addLoop(const std::vector<poly::Index>& loop) {
    for (poly::Index i : loop) addIndex(i);
    addIndex(1000003);
  }
  void addFace(const poly::Loops& face) {
    for (const auto& loop : face) addLoop(loop);
    addIndex(1000004);
  }
};

struct Expected {
  bool error = false;
  std::size_t vertices = 0, offsetVertices = 0, ribbonPoints = 0;
  long nonFinite = 0;
  double offsetSum = 0, ribbonSum = 0, scale = 0;
  std::uint64_t topology = 0;
};

std::vector<std::string> split(const std::string& text, char separator) {
  std::vector<std::string> parts;
  std::istringstream in(text);
  for (std::string part; std::getline(in, part, separator);) parts.push_back(part);
  return parts;
}

// cases.txt: the parameters of every variant.
std::map<std::string, poly::Parameters> readCases() {
  std::map<std::string, poly::Parameters> cases;
  std::istringstream in(test::readFile(std::string(POLY_TOOLS_DIR) + "/reference/cases.txt"));
  for (std::string line; std::getline(in, line);) {
    const std::vector<std::string> words = split(line, ' ');
    if (words.size() < 2 || words[0][0] == '#' || words[0] == "some:") continue;
    poly::Parameters p;
    for (std::size_t i = 2; i < words.size(); ++i) {
      const auto equals = words[i].find('=');
      const std::string name = words[i].substr(0, equals), value = words[i].substr(equals + 1);
      if (name == "fullness") p.fullness = std::stod(value);
      else if (name == "tangent-scale") p.tangentScale = std::stod(value);
      else if (name == "midvector-scale") p.midvectorScale = std::stod(value);
      else if (name == "direction-blend-type") p.blend = poly::directionBlendOf(value);
      else if (name == "edge-based-offsets?") p.edgeBasedOffsets = value == "#t";
      else if (name == "shrink-inwards?") p.shrinkInwards = value == "#t";
      else if (name == "shrink-outwards?") p.shrinkOutwards = value == "#t";
      else if (name == "cubic-cross-degree?") p.cubicCrossDegree = value == "#t";
      else FAIL("unknown parameter in cases.txt: " << name);
    }
    cases[words[0]] = p;
  }
  return cases;
}

}  // namespace

TEST_CASE("the construction reproduces the original on every model") {
  const std::map<std::string, poly::Parameters> cases = readCases();
  REQUIRE(cases.size() >= 20);
  const std::string script = test::script();

  std::istringstream reference(test::readFile(std::string(POLY_TESTS_DIR) + "/reference.txt"));
  std::size_t lines = 0, errors = 0;
  // One interpreter for all cases, as in the applet: nothing may be left
  // behind by one model or parameter set that changes the next.
  poly::Designer designer(script);
  std::string loaded;  // the model the designer holds
  for (std::string line; std::getline(reference, line);) {
    const std::vector<std::string> fields = split(line, '|');
    REQUIRE(fields.size() >= 3);
    const std::string& model = fields[0];
    const std::string& variant = fields[1];
    CAPTURE(model);
    CAPTURE(variant);
    REQUIRE(cases.count(variant) == 1);
    ++lines;

    Expected expected;
    if (fields[2] == "ERROR") {
      expected.error = true;
    } else {
      REQUIRE(fields.size() == 10);
      expected.vertices = std::stoul(fields[2]);
      expected.offsetVertices = std::stoul(fields[3]);
      expected.ribbonPoints = std::stoul(fields[4]);
      expected.nonFinite = std::stol(fields[5]);
      expected.offsetSum = std::stod(fields[6]);
      expected.ribbonSum = std::stod(fields[7]);
      expected.scale = std::stod(fields[8]);
      expected.topology = std::stoull(fields[9]);
    }

    designer.parameters = cases.at(variant);
    bool failed = false;
    try {
      if (model != loaded) {
        loaded = model;
        designer.loadModel(test::model(model));
      } else {
        designer.update();
      }
    } catch (const poly::SchemeError&) {
      failed = true;
    }
    CHECK(failed == expected.error);
    CHECK(designer.design().complete == !expected.error);
    if (failed) {
      ++errors;
      CHECK_FALSE(designer.lastError().empty());
      CHECK_FALSE(designer.design().vertices.empty());  // the cage is still shown
      continue;
    }

    const poly::Design& design = designer.design();
    Checksum sum;
    for (const poly::Vec3& p : design.offsetVertices) sum.add(p);
    const double offsetSum = sum.sum;
    sum.sum = 0;
    std::size_t ribbonPoints = 0;
    for (const auto& face : design.ribbons) {
      for (const auto& loop : face) {
        for (const poly::Ribbon& ribbon : loop) {
          ribbonPoints += ribbon.boundary.size() + ribbon.inner.size();
          for (const poly::Vec3& p : ribbon.boundary) sum.add(p);
          for (const poly::Vec3& p : ribbon.inner) sum.add(p);
        }
      }
    }
    for (const poly::Loops& face : design.offsetFaces) sum.addFace(face);
    for (const auto& chamfer : design.chamfers) sum.addLoop(chamfer);
    for (const poly::Loops& face : design.auxiliaryFaces) sum.addFace(face);

    CHECK(design.vertices.size() == expected.vertices);
    CHECK(design.offsetVertices.size() == expected.offsetVertices);
    CHECK(ribbonPoints == expected.ribbonPoints);
    CHECK(sum.nonFinite == expected.nonFinite);
    CHECK(sum.hash == expected.topology);
    const double tolerance = 1e-9 * (1.0 + expected.scale);
    CHECK(std::abs(offsetSum - expected.offsetSum) <= tolerance);
    CHECK(std::abs(sum.sum - expected.ribbonSum) <= tolerance);
    CHECK(std::abs(sum.scale - expected.scale) <= tolerance);
  }
  CHECK(lines >= 450);
  CHECK(errors == 1);  // catmark_rook_closed: "offset-line: cannot find offset", as in the original
}
