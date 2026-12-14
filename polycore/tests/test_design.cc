// The Designer: cages, parameters, failures, the console, the text output.
#include <poly/design.hh>
#include <poly/export.hh>

#include "helpers.hh"

#include <doctest.h>

#include <string>

using poly::Designer;

namespace {
const char* const kTetrahedron =
    "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nf 1 3 2\nf 1 2 4\nf 2 3 4\nf 3 1 4\n";
}

TEST_CASE("a cage is read and the construction fills the design") {
  Designer designer(test::script());
  CHECK_FALSE(designer.hasModel());
  designer.loadModel(test::model("cube"));
  const poly::Design& design = designer.design();
  CHECK(design.complete);
  CHECK(design.vertices.size() == 8);
  CHECK(design.faces.size() == 6);
  CHECK(design.offsetVertices.size() == 24);
  CHECK(design.chamfers.size() == 8);
  CHECK(design.auxiliaryFaces.size() == 6 + 8 + 12);  // faces, vertices, edges
  CHECK(design.diagonal() == doctest::Approx(std::sqrt(12.0)));
  for (const auto& chamfer : design.chamfers) CHECK(chamfer.size() == 3);
  for (std::size_t f = 0; f < 6; ++f) {
    REQUIRE(design.ribbons[f].size() == 1);
    REQUIRE(design.ribbons[f][0].size() == 4);
    for (const poly::Ribbon& ribbon : design.ribbons[f][0]) {
      CHECK(ribbon.degree() == 3);
      CHECK(ribbon.finite());
    }
  }
  // Consecutive sides share their corner point.
  const auto& loop = design.ribbons[0][0];
  for (std::size_t s = 0; s < 4; ++s)
    CHECK((loop[s].boundary.back() - loop[(s + 1) % 4].boundary.front()).norm() < 1e-12);
}

TEST_CASE("faces with holes and concave corners") {
  Designer designer(test::script());
  designer.loadModel(test::model("bogre"));  // a mug: the handle makes holes
  const poly::Design& design = designer.design();
  std::size_t holes = 0;
  for (std::size_t f = 0; f < design.faces.size(); ++f) {
    holes += design.faces[f].size() - 1;
    CHECK(design.ribbons[f].size() == design.faces[f].size());
    for (std::size_t l = 0; l < design.faces[f].size(); ++l)
      CHECK(design.ribbons[f][l].size() == design.faces[f][l].size());
  }
  CHECK(holes == 3);

  designer.loadModel(test::model("C"));  // concave corners: two offset vertices each
  bool longer = false;
  for (std::size_t f = 0; f < designer.design().faces.size(); ++f)
    longer |= designer.design().offsetFaces[f][0].size() > designer.design().faces[f][0].size();
  CHECK(longer);
}

TEST_CASE("the degree of the ribbons follows the direction blend") {
  Designer designer(test::script());
  designer.loadModel(test::model("cube"));
  const auto degree = [&] { return designer.design().ribbons[0][0][0].degree(); };
  designer.parameters.blend = poly::DirectionBlend::QuarticSimple;
  designer.update();
  CHECK(degree() == 4);
  designer.parameters.blend = poly::DirectionBlend::Quintic;
  designer.update();
  CHECK(degree() == 5);
  designer.parameters.blend = poly::DirectionBlend::Cubic;  // repaired: failed in the original
  designer.update();
  CHECK(degree() == 3);
  CHECK(poly::directionBlendOf("quintic-tomi") == poly::DirectionBlend::QuinticTomi);
  CHECK(std::string(poly::symbolOf(poly::DirectionBlend::Magic)) == "magic");
  CHECK_THROWS_AS(poly::directionBlendOf("magical"), poly::Error);
}

TEST_CASE("files that are not polyhedra are refused and change nothing") {
  Designer designer(test::script());
  designer.loadModel(test::model("cube"));
  for (const char* text : {"", "hello\n", "v 0 0 0\nv 1 0 0\nv 0 1 0\n",            // no faces
                           "v 0 0 0\nv 1 0 0\nv 0 x 0\nf 1 2 3\n",                    // not a number
                           "v 0 0 0\nv 1 0 0\nv 0 1\nf 1 2 3\n",                      // two coordinates
                           "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 7\n",                    // no such vertex
                           "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 0 1 2\n",                    // indices start at 1
                           "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2\n",                      // two vertices
                           "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n#h\nf 1 2 3\n"}) {    // #h without a number
    CAPTURE(text);
    CHECK_THROWS_AS(designer.loadModel(text), poly::Error);
    CHECK(designer.design().complete);
    CHECK(designer.design().vertices.size() == 8);
  }
  // ... also for a script that is run afterwards: it gets the model that was accepted.
  designer.setScript(test::script());
  CHECK(designer.design().complete);
  CHECK(designer.design().vertices.size() == 8);
}

TEST_CASE("results of the wrong shape are reported, also circular ones") {
  Designer designer(test::script());
  designer.loadModel(test::model("cube"));
  // (update-model) of the script is replaced by ones that spoil a result.
  for (const char* spoil : {"(set! misc-lines (let ((l (list (cons '(0 0 0) '(1 1 1))))) (set-cdr! l l) l))",
                            "(set! ribbons 5)", "(vector-set! offset-faces 0 '((0 1 . 2)))",
                            "(vector-set! offset-vertices 0 '(1 2))", "(vector-set! offset-faces 0 '((0 1 99999)))"}) {
    CAPTURE(spoil);
    designer.setScript(test::script());
    designer.evaluate(std::string("(define update-model (let ((original update-model)) (lambda () (original) ") +
                      spoil + ")))");
    CHECK_THROWS_AS(designer.update(), poly::SchemeError);
    CHECK_FALSE(designer.design().complete);
    CHECK(designer.design().vertices.size() == 8);
  }
}

TEST_CASE("parameters set in C++ are what the console sees") {
  Designer designer(test::script());
  designer.parameters.fullness = 0.4;
  designer.parameters.blend = poly::DirectionBlend::Quintic;
  CHECK(designer.evaluate("fullness") == "0.4");
  designer.evaluate("(define magic-constant 0.9)");
  CHECK(designer.parameters.fullness == 0.4);
  CHECK(designer.parameters.blend == poly::DirectionBlend::Quintic);
}

TEST_CASE("a cage the construction fails on is kept, with the reason") {
  Designer designer(test::script());
  // An open surface: one triangle.
  CHECK_THROWS_AS(designer.loadModel("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"), poly::SchemeError);
  CHECK_FALSE(designer.design().complete);
  CHECK(designer.design().vertices.size() == 3);
  CHECK(designer.design().ribbons.empty());
  CHECK_FALSE(designer.lastError().empty());
  // ... and the next good one works.
  designer.loadModel(kTetrahedron);
  CHECK(designer.design().complete);
  CHECK(designer.lastError().empty());
}

TEST_CASE("OBJ details: texture indices, carriage returns, exact and inexact numbers") {
  Designer designer(test::script());
  designer.loadModel("# a comment\r\nv 0 0 0\r\nv 1.0 0 0\r\nv 0 1 0\r\nv 0 0 1\r\n"
                     "vn 0 0 1\r\nf 1/1/1 3/3/1 2/2/1\r\nf 1 2 4\r\nf 2 3 4\r\nf 3 1 4\r\n");
  CHECK(designer.design().complete);
  CHECK(designer.design().faces[0][0] == std::vector<poly::Index>{0, 2, 1});
  // "1" stays an exact integer in the script, "1.0" is a float.
  CHECK(designer.scheme().eval("(car (vector-ref vertices 2))").repr() == "0");
  CHECK(designer.scheme().eval("(car (vector-ref vertices 1))").repr() == "1.0");
}

TEST_CASE("moving a vertex recomputes the model") {
  Designer designer(test::script());
  designer.loadModel(test::model("cube"));
  const poly::Vec3 before = designer.design().ribbons[0][0][0].boundary[0];
  const poly::Vec3 moved = designer.design().vertices[0] + poly::Vec3(0.25, 0.5, -0.125);
  designer.moveVertex(0, moved);
  CHECK(designer.design().vertices[0] == moved);
  CHECK(designer.design().complete);
  CHECK((designer.design().ribbons[0][0][0].boundary[0] - before).norm() > 1e-3);
  CHECK_THROWS_AS(designer.moveVertex(8, moved), poly::Error);
  CHECK_THROWS_AS(designer.moveVertex(0, poly::Vec3(0, 0, std::nan(""))), poly::Error);
  // Reloading the file brings the vertex back.
  designer.loadModel(test::model("cube"));
  CHECK(designer.design().ribbons[0][0][0].boundary[0] == before);
}

TEST_CASE("the console: values, output, parameters that come back") {
  Designer designer(test::script());
  designer.loadModel(test::model("cube"));
  CHECK(designer.evaluate("(vector-length faces)") == "6");
  CHECK(designer.evaluate("(display \"hi\") 'done") == "hi\ndone");
  CHECK_THROWS_AS(designer.evaluate("(car '())"), poly::SchemeError);

  designer.evaluate("(set! fullness 0.5) (set! direction-blend-type 'cubic-tomi-simple) (set! shrink-inwards? #f)");
  CHECK(designer.parameters.fullness == 0.5);
  CHECK(designer.parameters.blend == poly::DirectionBlend::CubicTomiSimple);
  CHECK_FALSE(designer.parameters.shrinkInwards);
  // A value of the wrong kind does not arrive.
  designer.evaluate("(set! fullness 'big)");
  CHECK(designer.parameters.fullness == 0.5);
  designer.update();  // ... and is put right by the next update
  CHECK(designer.design().complete);

  // A private parameter of the script changes the result and survives updates.
  const poly::Vec3 before = designer.design().ribbons[0][0][0].inner[0];
  designer.evaluate("(set! magic-constant 0.9)");
  designer.parameters.blend = poly::DirectionBlend::Magic;
  designer.update();
  const poly::Vec3 changed = designer.design().ribbons[0][0][0].inner[0];
  designer.evaluate("(set! magic-constant 4/5)");
  designer.update();
  CHECK((designer.design().ribbons[0][0][0].inner[0] - changed).norm() > 1e-6);
  (void)before;
}

TEST_CASE("a new script replaces the construction") {
  Designer designer(test::script());
  designer.loadModel(test::model("cube"));
  const poly::Vec3 original = designer.design().offsetVertices[0];
  // A variant: every offset twice as deep.
  std::string variant = test::script();
  const std::string from = "(offset-line segments l p n (/ fullness 2) normal)";
  const auto at = variant.find(from);
  REQUIRE(at != std::string::npos);
  variant.replace(at, from.size(), "(offset-line segments l p n (/ fullness 4) normal)");
  designer.setScript(variant);
  CHECK(designer.design().complete);
  CHECK((designer.design().offsetVertices[0] - original).norm() > 1e-3);
  // A vertex that was moved stays moved when the script is run again.
  const poly::Vec3 moved = designer.design().vertices[0] + poly::Vec3(0.1, 0, 0);
  designer.moveVertex(0, moved);
  designer.setScript(variant);
  CHECK(designer.design().vertices[0] == moved);
  designer.loadModel(test::model("cube"));
  // A script with an error: reported; the previous definitions stay usable.
  CHECK_THROWS_AS(designer.setScript("(define (update-model) (car '()))"), poly::SchemeError);
  CHECK_FALSE(designer.design().complete);
  CHECK(designer.design().vertices.size() == 8);
  designer.setScript(test::script());
  CHECK(designer.design().complete);
  CHECK((designer.design().offsetVertices[0] - original).norm() < 1e-12);
}

TEST_CASE("the text output of the script") {
  Designer designer(test::script());
  CHECK_THROWS_AS(poly::offsetsToObj(designer), poly::Error);  // no model
  designer.loadModel(test::model("cube"));
  const auto count = [](const std::string& text, const std::string& start) {
    std::size_t n = 0;
    for (std::size_t at = 0; at < text.size(); at = text.find('\n', at) + 1) {
      if (text.compare(at, start.size(), start) == 0) ++n;
      if (text.find('\n', at) == std::string::npos) break;
    }
    return n;
  };
  const std::string offsets = poly::offsetsToObj(designer);
  CHECK(count(offsets, "v ") == 24);
  CHECK(count(offsets, "f ") == 6);
  CHECK(count(poly::offsetsToObj(designer, 2), "f ") == 1);
  CHECK(count(poly::chamfersToObj(designer), "f ") == 8);
  CHECK(count(poly::chamfersToObj(designer, 0), "f ") == 4);
  const std::string controls = poly::controlsToObj(designer);
  CHECK(count(controls, "v ") == 24 * 8);
  CHECK(count(controls, "l ") == 24 * 6);
  // An MGBS file: loops, sides, then per side a header, knots and 8 points.
  const std::string patch = designer.patchFile(0);
  CHECK(patch.rfind("1\n4\n3 3 2 0\n0 0 0 0 1 1 1 1\n", 0) == 0);
  CHECK(count(patch, "3 3 2 0") == 4);
  CHECK_THROWS_AS(designer.patchFile(6), poly::Error);
  CHECK_THROWS_AS(poly::offsetsToObj(designer, 6), poly::Error);
  CHECK_THROWS_AS(designer.show("display"), poly::Error);
  CHECK_THROWS_AS(designer.show("show-offsets) (car '()"), poly::Error);
}
