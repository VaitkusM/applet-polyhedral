// polycli — the construction from the command line: a cage in, ribbons and
// meshes out.  It does what the original tool chain did with run.scm,
// mgbs2obj and obj2stl.awk, in one program and without temporary files, and
// runs wherever the applet does (under node as well: `node polycli.js ...`).
//
//   polycli cage.obj --stl model.stl
//   polycli cage.obj --fullness 0.5 --blend cubic-tomi-simple --mgbs patch-
//
// `polycli --help` lists the options.
#include <poly/design.hh>
#include <poly/export.hh>
#include <poly/subdivide.hh>
#include <poly/surface.hh>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

const char* const kUsage = R"usage(usage: polycli <cage.obj> [options]

The cage is a Wavefront OBJ file of a closed polyhedron with planar faces. A
face with holes is followed by the comment `#h N`; the next N faces are its
holes, with the opposite orientation.

Shape (defaults as in the paper):
  --fullness X           0.01 .. 0.99 (0.7): large follows the cage closely
  --tangent-scale X      scaling of the ribbons at 3-sided chamfers (4/3)
  --midvector-scale X    middle cross-derivative of some blends (1)
  --blend NAME           direction blend type (magic); --blends lists them
  --edge-based-offsets   one offset distance per edge
  --no-shrink-inwards, --no-shrink-outwards
                         switch off a half of the chamfer correction
  --own-cross-degree     quartic / quintic blends: do not scale the cross
                         derivatives as for a cubic ribbon
  --script FILE          the Scheme file of the construction
                         (default: data/scheme/molihua.scm of the source tree)
  --eval CODE            Scheme code evaluated after the script is loaded,
                         e.g. --eval "(set! magic-constant 0.9)"

Surface:
  --resolution N         triangle edge = bounding box diagonal / N (100)
  --no-bspline           do not merge smoothly joining sides
  --reparameterization X B-spline reparameterization, -1 .. 1 (0.5)
  --unrestricted         no restricted parameterization
  --no-c1-merge, --no-inner-c1-merge, --cross-reparameterization
  --loop-scale X         size of the holes in the domain, 0.1 .. 1 (automatic)
  --biharmonic           biharmonic surfaces instead of GBS patches
  --libcdgbs VERSION     current (default) or reference: the libcdgbs of
                         January 2026 the original was written against
  --base-refined-weights current libcdgbs: its newer blending weights
  --face N               only face N (counted from 1)

Subdivision surface instead of the patches (for --obj, --stl, the summary):
  --subdivide SCHEME     catmull-clark or doo-sabin
  --level N              steps of subdivision, 0 .. 6 (3)
  --triangles            divide concave faces and faces with holes into
                         triangles; default: into convex polygons

Output (any number of them; without any, a summary is printed):
  --obj FILE             the surface as an OBJ mesh
  --stl FILE             the surface as an ASCII STL file
  --mgbs PREFIX          the ribbons of every face: PREFIX<n>.mgbs
  --offsets FILE         the offset polygons, as OBJ
  --chamfers FILE        the chamfers, as OBJ
  --controls FILE        the control nets of the ribbons, as OBJ lines
)usage";

std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw poly::Error("cannot read " + path);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

void writeFile(const std::string& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary);
  out << text;
  if (!out) throw poly::Error("cannot write " + path);
}

double number(const std::string& option, const std::string& text, double min, double max) {
  char* end = nullptr;
  const double value = std::strtod(text.c_str(), &end);
  if (end == text.c_str() || *end != '\0' || !(value >= min && value <= max))
    throw poly::Error(option + " needs a number from " + std::to_string(min) + " to " + std::to_string(max));
  return value;
}

int run(const std::vector<std::string>& args) {
  std::string cage, script = std::string(POLY_DATA_DIR) + "/scheme/molihua.scm";
  std::vector<std::string> code;
  poly::Parameters parameters;
  poly::SurfaceOptions options;
  long face = -1;
  bool subdivided = false;
  poly::SubdivisionScheme scheme = poly::SubdivisionScheme::CatmullClark;
  poly::FaceSplit split = poly::FaceSplit::ConvexParts;
  int level = 3;
  std::string obj, stl, mgbs, offsets, chamfers, controls;

  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& arg = args[i];
    const auto value = [&]() -> const std::string& {
      if (i + 1 >= args.size()) throw poly::Error(arg + " needs a value");
      return args[++i];
    };
    if (arg == "--help" || arg == "-h") {
      std::cout << kUsage;
      return 0;
    } else if (arg == "--blends") {
      for (std::size_t b = 0; b < poly::kDirectionBlendCount; ++b)
        std::cout << poly::symbolOf(poly::DirectionBlend(b)) << "\n";
      return 0;
    } else if (arg == "--fullness") {
      parameters.fullness = number(arg, value(), poly::limits::kMinFullness, poly::limits::kMaxFullness);
    } else if (arg == "--tangent-scale") {
      parameters.tangentScale = number(arg, value(), poly::limits::kMinScale, poly::limits::kMaxScale);
    } else if (arg == "--midvector-scale") {
      parameters.midvectorScale = number(arg, value(), poly::limits::kMinScale, poly::limits::kMaxScale);
    } else if (arg == "--blend") {
      parameters.blend = poly::directionBlendOf(value());
    } else if (arg == "--edge-based-offsets") {
      parameters.edgeBasedOffsets = true;
    } else if (arg == "--no-shrink-inwards") {
      parameters.shrinkInwards = false;
    } else if (arg == "--no-shrink-outwards") {
      parameters.shrinkOutwards = false;
    } else if (arg == "--own-cross-degree") {
      parameters.cubicCrossDegree = false;
    } else if (arg == "--script") {
      script = value();
    } else if (arg == "--eval") {
      code.push_back(value());
    } else if (arg == "--resolution") {
      options.resolution = int(number(arg, value(), poly::limits::kMinResolution, poly::limits::kMaxResolution));
    } else if (arg == "--no-bspline") {
      options.concaveBSpline = false;
    } else if (arg == "--reparameterization") {
      options.reparameterization =
          number(arg, value(), poly::limits::kMinReparameterization, poly::limits::kMaxReparameterization);
    } else if (arg == "--unrestricted") {
      options.restricted = false;
    } else if (arg == "--no-c1-merge") {
      options.c1Merge = false;
    } else if (arg == "--no-inner-c1-merge") {
      options.c1InnerMerge = false;
    } else if (arg == "--cross-reparameterization") {
      options.crossReparameterization = true;
    } else if (arg == "--loop-scale") {
      options.automaticLoopScale = false;
      options.loopScale = number(arg, value(), poly::limits::kMinLoopScale, poly::limits::kMaxLoopScale);
    } else if (arg == "--biharmonic") {
      options.biharmonic = true;
    } else if (arg == "--libcdgbs") {
      options.library = poly::libraryOf(value());
    } else if (arg == "--base-refined-weights") {
      options.baseRefinedWeights = true;
    } else if (arg == "--face") {
      face = long(number(arg, value(), 1, 1e9)) - 1;
    } else if (arg == "--subdivide") {
      scheme = poly::subdivisionSchemeOf(value());
      subdivided = true;
    } else if (arg == "--level") {
      level = int(number(arg, value(), poly::limits::kMinSubdivisionLevel, poly::limits::kMaxSubdivisionLevel));
    } else if (arg == "--triangles") {
      split = poly::FaceSplit::Triangles;
    } else if (arg == "--obj") {
      obj = value();
    } else if (arg == "--stl") {
      stl = value();
    } else if (arg == "--mgbs") {
      mgbs = value();
    } else if (arg == "--offsets") {
      offsets = value();
    } else if (arg == "--chamfers") {
      chamfers = value();
    } else if (arg == "--controls") {
      controls = value();
    } else if (!arg.empty() && arg[0] == '-') {
      throw poly::Error("unknown option " + arg + " (see --help)");
    } else if (cage.empty()) {
      cage = arg;
    } else {
      throw poly::Error("more than one cage given");
    }
  }
  if (cage.empty()) {
    std::cerr << kUsage;
    return 2;
  }

  poly::Designer designer(readFile(script));
  designer.parameters = parameters;
  for (const std::string& text : code) {
    const std::string printed = designer.evaluate(text);
    // (What --eval set — fullness, say — counts; the options given here do not undo it.)
    if (!printed.empty()) std::cerr << printed << "\n";
  }
  try {
    designer.loadModel(readFile(cage));
  } catch (const poly::SchemeError&) {
    if (!subdivided) throw;   // (subdivision needs the cage only, not the construction)
  }
  const poly::Design& design = designer.design();
  if (face >= long(design.faces.size())) throw poly::Error("the cage has only " + std::to_string(design.faces.size()) + " faces");

  if (subdivided) {
    if (!offsets.empty() || !chamfers.empty() || !controls.empty() || !mgbs.empty())
      throw poly::Error("--subdivide writes the surface only (--obj, --stl)");
    const poly::PolyMesh base = poly::convexFaces(design.vertices, design.faces, split);
    int done = 0;
    const poly::PolyMesh fine = poly::subdivide(base, scheme, level, poly::limits::kMaxSubdivisionFaces, &done);
    const poly::Surface surface = poly::triangulate(fine);
    const af::TriMesh mesh = face < 0 ? surface.mesh : surface.faceMesh(std::size_t(face));
    if (!obj.empty()) writeFile(obj, poly::meshToObj(mesh));
    if (!stl.empty()) writeFile(stl, poly::meshToStl(mesh));
    if (obj.empty() && stl.empty())
      std::cout << cage << ": " << design.vertices.size() << " vertices, " << design.faces.size() << " faces, "
                << base.faces.size() << " convex faces; " << poly::keyOf(scheme) << " level " << done << ": "
                << fine.points.size() << " points, " << fine.faces.size() << " faces\n";
    return 0;
  }

  if (!offsets.empty()) writeFile(offsets, poly::offsetsToObj(designer, face));
  if (!chamfers.empty()) writeFile(chamfers, poly::chamfersToObj(designer, face));
  if (!controls.empty()) writeFile(controls, poly::controlsToObj(designer, face));
  if (!mgbs.empty())
    for (std::size_t f = 0; f < design.faces.size(); ++f)
      if (face < 0 || std::size_t(face) == f) writeFile(mgbs + std::to_string(f + 1) + ".mgbs", designer.patchFile(f));

  const bool summary = obj.empty() && stl.empty() && mgbs.empty() && offsets.empty() && chamfers.empty() && controls.empty();
  int failures = 0;
  if (!obj.empty() || !stl.empty() || summary) {
    const double edge = poly::targetEdgeLength(design, options.resolution);
    std::vector<poly::PatchSurface> patches(design.faces.size());
    for (std::size_t f = 0; f < design.faces.size(); ++f) {
      if (face >= 0 && std::size_t(face) != f) continue;
      patches[f] = poly::evaluatePatch(design.ribbons[f], edge, options);
      if (!patches[f].error.empty()) {
        ++failures;
        std::cerr << "face " << f + 1 << ": " << patches[f].error << "\n";
      }
    }
    const poly::Surface surface = poly::mergePatches(patches);
    if (!obj.empty()) writeFile(obj, poly::meshToObj(surface.mesh));
    if (!stl.empty()) writeFile(stl, poly::meshToStl(surface.mesh));
    if (summary) {
      std::size_t ribbons = 0;
      for (const auto& loops : design.ribbons)
        for (const auto& loop : loops) ribbons += loop.size();
      std::cout << cage << ": " << design.vertices.size() << " vertices, " << design.faces.size() << " faces, "
                << ribbons << " ribbons; surface: " << surface.mesh.points.size() << " points, "
                << surface.mesh.triangles.size() << " triangles";
      if (failures) std::cout << "; " << failures << " patches failed";
      std::cout << "\n";
    }
  }
  return failures ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(std::vector<std::string>(argv + 1, argv + argc));
  } catch (const std::exception& error) {
    std::cerr << "polycli: " << error.what() << "\n";
    return 1;
  }
}
