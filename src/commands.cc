// The script commands of the applet (see docs/scripting.md for a tour).
//
// They are declarative, as the framework asks: set this, get that.  None of
// them evaluates Scheme code — the script is changed in the Scheme window,
// by the person in front of it.
#include "polyhedral.hh"

#include "samples.hh"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace ph {

namespace {

// --- Reading arguments: every value is checked before anything is changed ---------------

double numberIn(const af::Json& value, const char* name, double min, double max) {
  if (!value.is_number()) throw af::Error(std::string(name) + " must be a number");
  const double x = value.get<double>();
  if (!(x >= min && x <= max))
    throw af::Error(std::string(name) + " must be from " + af::Json(min).dump() + " to " + af::Json(max).dump());
  return x;
}

bool flag(const af::Json& value, const char* name) {
  if (!value.is_boolean()) throw af::Error(std::string(name) + " must be true or false");
  return value.get<bool>();
}

// The index of `value` among `keys`.
template <std::size_t N>
int keyIn(const af::Json& value, const char* name, const char* const (&keys)[N]) {
  std::string list;
  if (value.is_string()) {
    const std::string key = value.get<std::string>();
    for (std::size_t i = 0; i < N; ++i) {
      if (key == keys[i]) return int(i);
      list += std::string(i ? ", " : "") + "\"" + keys[i] + "\"";
    }
  } else {
    for (std::size_t i = 0; i < N; ++i) list += std::string(i ? ", " : "") + "\"" + keys[i] + "\"";
  }
  throw af::Error(std::string(name) + " must be one of " + list);
}

// Refuse keys that no branch has read: a misspelt option must not pass silently.
void requireKnown(const af::Json& args, std::initializer_list<const char*> known) {
  if (!args.is_object()) throw af::Error("the arguments must be an object");
  for (const auto& [key, value] : args.items())
    if (std::find_if(known.begin(), known.end(), [&](const char* k) { return key == k; }) == known.end())
      throw af::Error("unknown option \"" + key + "\"");
}

}  // namespace

af::Json Polyhedral::describe() const {
  af::Json result;
  result["model"] = modelFile_.name;
  if (designer_) {
    const poly::Design& design = designer_->design();
    const poly::Parameters& p = designer_->parameters;
    result["vertices"] = design.vertices.size();
    result["faces"] = design.faces.size();
    result["complete"] = design.complete;
    result["fullness"] = p.fullness;
    result["edgeBasedOffsets"] = p.edgeBasedOffsets;
    result["shrinkInwards"] = p.shrinkInwards;
    result["shrinkOutwards"] = p.shrinkOutwards;
    result["tangentScale"] = p.tangentScale;
    result["midvectorScale"] = p.midvectorScale;
    result["blend"] = poly::symbolOf(p.blend);
    result["cubicCrossDegree"] = p.cubicCrossDegree;
  }
  result["error"] = error_;
  result["patchErrors"] = patchErrors_;
  result["resolution"] = options_.resolution;
  result["concaveBSpline"] = options_.concaveBSpline;
  result["reparameterization"] = options_.reparameterization;
  result["restricted"] = options_.restricted;
  result["c1Merge"] = options_.c1Merge;
  result["c1InnerMerge"] = options_.c1InnerMerge;
  result["crossReparameterization"] = options_.crossReparameterization;
  result["automaticLoopScale"] = options_.automaticLoopScale;
  result["loopScale"] = options_.loopScale;
  result["biharmonic"] = options_.biharmonic;
  result["baseRefinedWeights"] = options_.baseRefinedWeights;
  result["libcdgbs"] = poly::keyOf(options_.library);
  result["surface"] = kSurfaceKeys[int(kind_)];
  result["subdivisionLevel"] = level_;
  result["faceSplit"] = poly::keyOf(split_);
  result["surfaceError"] = subdivisionError_;
  return result;
}

void Polyhedral::registerCommands() {
  af::CommandRegistry& commands = af::commands();

  commands.add("design.get", R"(Get the model's size, the shape parameters and the patch options.
Returns:
  model: string - the name of the cage's file
  vertices, faces: integers - the size of the cage
  complete: true or false - whether the construction succeeded for it
  error: string - why not (empty if it did)
  patchErrors: a list of strings - the patches that could not be evaluated
  fullness, tangentScale, midvectorScale, blend, edgeBasedOffsets, shrinkInwards, shrinkOutwards, cubicCrossDegree: the shape parameters, as design.set takes them
  resolution, concaveBSpline, reparameterization, restricted, c1Merge, c1InnerMerge, crossReparameterization, automaticLoopScale, loopScale, biharmonic, baseRefinedWeights, libcdgbs: the patch options, as design.set takes them
  surface, subdivisionLevel, faceSplit: which surface is shown, as design.set takes them
  surfaceError: string - why there is no subdivision surface (empty if there is one, or patches are shown))",
               [this](const af::Json&, const af::Arrays&) {
                 finishSurface();
                 return af::Reply{describe(), {}};
               });

  commands.add("design.set", R"(Set shape parameters and patch options; the model is recomputed.
Arguments (all optional):
  fullness: number, 0.01 to 0.99 - size of the offsets: large follows the cage closely
  tangentScale: number, 0.01 to 10 - scaling of the ribbons at three-sided chamfers (4/3 in the paper)
  midvectorScale: number, 0.01 to 10 - middle cross-derivative of the cubic, quartic and quintic blends
  blend: string - the direction blend: "magic" (the paper's), "none", "cubic", "cubic-simple", "cubic-no-alpha", "cubic-tomi-simple", "cubic-peti-simple", "cubic-linear", "cubic-linear-c0", "quartic-simple", "quartic-no-alpha", "quartic-tomi-simple", "quartic-tomi-no-alpha", "quintic", "quintic-tomi"
  edgeBasedOffsets: true or false - one offset distance per edge
  shrinkInwards, shrinkOutwards: true or false - the two halves of the chamfer correction
  cubicCrossDegree: true or false - quartic and quintic blends scaled as for a cubic ribbon
  resolution: integer, 10 to 1000 - triangle edge = diagonal of the bounding box / resolution
  concaveBSpline: true or false - merge sides that join smoothly into B-spline sides
  reparameterization: number, -1 to 1 - B-spline reparameterization
  restricted, c1Merge, c1InnerMerge, crossReparameterization: true or false - options of the parameterization
  automaticLoopScale: true or false - find the size of the holes in the domain automatically
  loopScale: number, 0.1 to 1 - their size otherwise
  biharmonic: true or false - biharmonic surfaces instead of GBS patches
  libcdgbs: string - "current", or "reference": the version of January 2026 that the original program used
  baseRefinedWeights: true or false - the newer blending weights of the current libcdgbs
  surface: string - "patches" (the construction), or a subdivision surface of the cage for comparison: "catmull-clark" or "doo-sabin"
  subdivisionLevel: integer, 0 to 6 - the steps of subdivision (fewer are made if the mesh would exceed 400000 faces)
  faceSplit: string - how subdivision divides concave faces and faces with holes first: "convex" (convex polygons) or "triangles"
Returns: all of them, as design.get does.
Example: {"fullness": 0.5, "blend": "magic"})",
               [this](const af::Json& args, const af::Arrays&) {
                 if (!designer_) throw af::Error(error_);
                 requireKnown(args, {"fullness", "tangentScale", "midvectorScale", "blend", "edgeBasedOffsets",
                                     "shrinkInwards", "shrinkOutwards", "cubicCrossDegree", "resolution",
                                     "concaveBSpline", "reparameterization", "restricted", "c1Merge", "c1InnerMerge",
                                     "crossReparameterization", "automaticLoopScale", "loopScale", "biharmonic",
                                     "baseRefinedWeights", "libcdgbs", "surface", "subdivisionLevel", "faceSplit"});
                 SurfaceKind kind = kind_;
                 int level = level_;
                 poly::FaceSplit split = split_;
                 if (args.contains("surface")) kind = SurfaceKind(keyIn(args["surface"], "surface", kSurfaceKeys));
                 if (args.contains("subdivisionLevel")) {
                   if (!args["subdivisionLevel"].is_number_integer()) throw af::Error("subdivisionLevel must be an integer");
                   level = int(numberIn(args["subdivisionLevel"], "subdivisionLevel", poly::limits::kMinSubdivisionLevel,
                                        poly::limits::kMaxSubdivisionLevel));
                 }
                 if (args.contains("faceSplit")) split = poly::FaceSplit(keyIn(args["faceSplit"], "faceSplit", kSplitKeys));
                 poly::Parameters p = designer_->parameters;
                 poly::SurfaceOptions o = options_;
                 namespace lim = poly::limits;
                 if (args.contains("fullness"))
                   p.fullness = numberIn(args["fullness"], "fullness", lim::kMinFullness, lim::kMaxFullness);
                 if (args.contains("tangentScale"))
                   p.tangentScale = numberIn(args["tangentScale"], "tangentScale", lim::kMinScale, lim::kMaxScale);
                 if (args.contains("midvectorScale"))
                   p.midvectorScale = numberIn(args["midvectorScale"], "midvectorScale", lim::kMinScale, lim::kMaxScale);
                 if (args.contains("blend")) {
                   if (!args["blend"].is_string()) throw af::Error("blend must be a string");
                   p.blend = poly::directionBlendOf(args["blend"].get<std::string>());
                 }
                 if (args.contains("edgeBasedOffsets")) p.edgeBasedOffsets = flag(args["edgeBasedOffsets"], "edgeBasedOffsets");
                 if (args.contains("shrinkInwards")) p.shrinkInwards = flag(args["shrinkInwards"], "shrinkInwards");
                 if (args.contains("shrinkOutwards")) p.shrinkOutwards = flag(args["shrinkOutwards"], "shrinkOutwards");
                 if (args.contains("cubicCrossDegree")) p.cubicCrossDegree = flag(args["cubicCrossDegree"], "cubicCrossDegree");
                 if (args.contains("resolution")) {
                   if (!args["resolution"].is_number_integer()) throw af::Error("resolution must be an integer");
                   o.resolution = int(numberIn(args["resolution"], "resolution", lim::kMinResolution, lim::kMaxResolution));
                 }
                 if (args.contains("concaveBSpline")) o.concaveBSpline = flag(args["concaveBSpline"], "concaveBSpline");
                 if (args.contains("reparameterization"))
                   o.reparameterization = numberIn(args["reparameterization"], "reparameterization",
                                                   lim::kMinReparameterization, lim::kMaxReparameterization);
                 if (args.contains("restricted")) o.restricted = flag(args["restricted"], "restricted");
                 if (args.contains("c1Merge")) o.c1Merge = flag(args["c1Merge"], "c1Merge");
                 if (args.contains("c1InnerMerge")) o.c1InnerMerge = flag(args["c1InnerMerge"], "c1InnerMerge");
                 if (args.contains("crossReparameterization"))
                   o.crossReparameterization = flag(args["crossReparameterization"], "crossReparameterization");
                 if (args.contains("automaticLoopScale"))
                   o.automaticLoopScale = flag(args["automaticLoopScale"], "automaticLoopScale");
                 if (args.contains("loopScale"))
                   o.loopScale = numberIn(args["loopScale"], "loopScale", lim::kMinLoopScale, lim::kMaxLoopScale);
                 if (args.contains("biharmonic")) o.biharmonic = flag(args["biharmonic"], "biharmonic");
                 if (args.contains("libcdgbs")) {
                   if (!args["libcdgbs"].is_string()) throw af::Error("libcdgbs must be \"current\" or \"reference\"");
                   o.library = poly::libraryOf(args["libcdgbs"].get<std::string>());
                 }
                 if (args.contains("baseRefinedWeights"))
                   o.baseRefinedWeights = flag(args["baseRefinedWeights"], "baseRefinedWeights");
                 designer_->parameters = p;
                 options_ = o;
                 kind_ = kind;
                 level_ = level;
                 split_ = split;
                 recompute(true);
                 return af::Reply{describe(), {}};
               });

  commands.add("display.set", R"(Choose what is shown besides the surface. (The surface itself: style.set.)
Arguments (all optional):
  cage: string - "none", "net", "surface" or "both"
  auxiliary: true or false - the auxiliary polyhedron
  offsets: true or false - the offset polygons
  chamfers: string - "none", "net" or "surface"
  boundaries: string - "none", "polygon" (control polygons) or "curve"
  ribbons: string - "none", "net" (control nets) or "surface" (parameter lines)
  ribbonExtent: number, 0.1 to 1 - how far across the ribbon surfaces are drawn
  ribbonAlong, ribbonAcross: integers, 2 to 50 - their parameter lines
  miscLines: true or false - the lines of the script
  patch: integer - the selected patch, counted from 1
  onePatch: true or false - show only the selected patch and what belongs to it
  transparent: true or false - the surface is transparent
  transparency: number, 0 to 1 - its opacity then
  whiteBackground: true or false
  domain: true or false - the window with the domain of the selected patch
Returns: all of them.
Example: {"ribbons": "net", "onePatch": true, "patch": 3})",
               [this](const af::Json& args, const af::Arrays&) {
                 requireKnown(args, {"cage", "auxiliary", "offsets", "chamfers", "boundaries", "ribbons", "ribbonExtent",
                                     "ribbonAlong", "ribbonAcross", "miscLines", "patch", "onePatch", "transparent",
                                     "transparency", "whiteBackground", "domain"});
                 Display d = display_;
                 bool white = whiteBackground_, domain = showDomain_;
                 if (args.contains("cage")) d.cage = CageDisplay(keyIn(args["cage"], "cage", kCageKeys));
                 if (args.contains("auxiliary")) d.auxiliary = flag(args["auxiliary"], "auxiliary");
                 if (args.contains("offsets")) d.offsets = flag(args["offsets"], "offsets");
                 if (args.contains("chamfers")) d.chamfers = ChamferDisplay(keyIn(args["chamfers"], "chamfers", kChamferKeys));
                 if (args.contains("boundaries"))
                   d.boundaries = BoundaryDisplay(keyIn(args["boundaries"], "boundaries", kBoundaryKeys));
                 if (args.contains("ribbons")) d.ribbons = RibbonDisplay(keyIn(args["ribbons"], "ribbons", kRibbonKeys));
                 if (args.contains("ribbonExtent"))
                   d.ribbonExtent = numberIn(args["ribbonExtent"], "ribbonExtent", limits::kMinRibbonExtent, limits::kMaxRibbonExtent);
                 for (const auto& [key, target] : {std::pair{"ribbonAlong", &d.ribbonAlong}, std::pair{"ribbonAcross", &d.ribbonAcross}}) {
                   if (!args.contains(key)) continue;
                   if (!args[key].is_number_integer()) throw af::Error(std::string(key) + " must be an integer");
                   *target = int(numberIn(args[key], key, limits::kMinRibbonLines, limits::kMaxRibbonLines));
                 }
                 if (args.contains("miscLines")) d.miscLines = flag(args["miscLines"], "miscLines");
                 if (args.contains("patch")) {
                   const std::size_t faces = designer_ ? designer_->design().faces.size() : 0;
                   if (!args["patch"].is_number_integer() || faces == 0)
                     throw af::Error("patch must be an integer (and a model must be loaded)");
                   d.face = std::size_t(numberIn(args["patch"], "patch", 1, double(faces))) - 1;
                 }
                 if (args.contains("onePatch")) d.onePatch = flag(args["onePatch"], "onePatch");
                 if (args.contains("transparent")) d.transparent = flag(args["transparent"], "transparent");
                 if (args.contains("transparency")) d.transparency = numberIn(args["transparency"], "transparency", 0, 1);
                 if (args.contains("whiteBackground")) white = flag(args["whiteBackground"], "whiteBackground");
                 if (args.contains("domain")) domain = flag(args["domain"], "domain");
                 display_ = d;
                 whiteBackground_ = white;
                 showDomain_ = domain;
                 applyDisplay();
                 af::Reply reply;
                 reply.result = {{"cage", kCageKeys[int(d.cage)]},
                                 {"auxiliary", d.auxiliary},
                                 {"offsets", d.offsets},
                                 {"chamfers", kChamferKeys[int(d.chamfers)]},
                                 {"boundaries", kBoundaryKeys[int(d.boundaries)]},
                                 {"ribbons", kRibbonKeys[int(d.ribbons)]},
                                 {"ribbonExtent", d.ribbonExtent},
                                 {"ribbonAlong", d.ribbonAlong},
                                 {"ribbonAcross", d.ribbonAcross},
                                 {"miscLines", d.miscLines},
                                 {"patch", d.face + 1},
                                 {"onePatch", d.onePatch},
                                 {"transparent", d.transparent},
                                 {"transparency", d.transparency},
                                 {"whiteBackground", white},
                                 {"domain", domain}};
                 return reply;
               });

  commands.add("model.sample", R"(Load one of the cages that come with the applet. Without a name: list them.
Arguments:
  name: string, optional - the file name of the sample, e.g. "torus.obj"
Returns:
  samples: a list of strings - all of them
Example: {"name": "torus.obj"})",
               [this](const af::Json& args, const af::Arrays&) {
                 if (args.contains("name")) {
                   const std::string name = args.at("name").get<std::string>();
                   if (std::find_if(std::begin(kSamples), std::end(kSamples), [&](const char* s) { return name == s; }) ==
                       std::end(kSamples))
                     throw af::Error("there is no sample " + name);
                   auto file = af::platform::readData(AF_DATA_DIR, "models/" + name);
                   if (!file) throw af::Error("Missing sample " + name);
                   load(std::move(*file), true);
                   finishSurface();
                 }
                 af::Reply reply;
                 reply.result["samples"] = af::Json::array();
                 for (const char* sample : kSamples) reply.result["samples"].push_back(sample);
                 return reply;
               });

  commands.add("model.get", R"(Get the cage.
Returns:
  faces: a list with, for each face, the list of its loops (the outer loop first, then the holes), each a list of vertex numbers counted from 0
Returns arrays:
  vertices: N x 3 numbers - the vertices of the cage)",
               [this](const af::Json&, const af::Arrays&) {
                 if (!designer_ || !designer_->hasModel()) throw af::Error("no model is loaded");
                 const poly::Design& design = designer_->design();
                 af::Reply reply;
                 reply.result["faces"] = design.faces;
                 reply.arrays.addPoints("vertices", design.vertices);
                 return reply;
               });

  commands.add("model.moveVertex", R"(Move a vertex of the cage; the model is recomputed.
Arguments:
  index: integer - the vertex, counted from 0
  position: [x, y, z] - where it goes
Example: {"index": 0, "position": [1, 1, -1.2]})",
               [this](const af::Json& args, const af::Arrays&) {
                 if (!designer_ || !designer_->hasModel()) throw af::Error("no model is loaded");
                 const af::Json& index = args.at("index");
                 const af::Json& position = args.at("position");
                 if (!index.is_number_integer() || index.get<std::int64_t>() < 0 ||
                     std::size_t(index.get<std::int64_t>()) >= designer_->design().vertices.size())
                   throw af::Error("there is no such vertex");
                 if (!position.is_array() || position.size() != 3 || !position[0].is_number() ||
                     !position[1].is_number() || !position[2].is_number())
                   throw af::Error("position must be [x, y, z]");
                 const af::Vec3 to(position[0].get<double>(), position[1].get<double>(), position[2].get<double>());
                 if (!to.allFinite()) throw af::Error("position must be finite");
                 try {
                   designer_->moveVertex(std::size_t(index.get<std::int64_t>()), to);
                   error_.clear();
                 } catch (const poly::SchemeError& error) {
                   note(error.what());  // the vertex has moved; the construction says what is wrong
                 }
                 showDesign();
                 scheduleSurface();
                 finishSurface();
                 return af::Reply{};
               });

  commands.add("ribbons.get", R"(Get the ribbons of a face: the control points of every side.
Arguments:
  face: integer - the face, counted from 1
Returns:
  sides: a list with, for every side in order, its loop (0: the outer loop), its side in the loop, its degree and first: the row of the arrays where its degree + 1 control points start
Returns arrays:
  boundary: N x 3 numbers - the first rows of all sides, one after the other: the boundary curves
  inner: N x 3 numbers - the second rows
Example: {"face": 1})",
               [this](const af::Json& args, const af::Arrays&) {
                 if (!designer_ || !designer_->design().complete) throw af::Error("there are no ribbons: " + error_);
                 const poly::Design& design = designer_->design();
                 const af::Json& face = args.at("face");
                 if (!face.is_number_integer()) throw af::Error("face must be an integer");
                 const std::size_t f = std::size_t(numberIn(face, "face", 1, double(design.faces.size()))) - 1;
                 af::Reply reply;
                 reply.result["sides"] = af::Json::array();
                 std::vector<af::Vec3> boundary, inner;
                 for (std::size_t l = 0; l < design.ribbons[f].size(); ++l) {
                   for (std::size_t s = 0; s < design.ribbons[f][l].size(); ++s) {
                     const poly::Ribbon& ribbon = design.ribbons[f][l][s];
                     reply.result["sides"].push_back(
                         {{"loop", l}, {"side", s}, {"degree", ribbon.degree()}, {"first", boundary.size()}});
                     boundary.insert(boundary.end(), ribbon.boundary.begin(), ribbon.boundary.end());
                     inner.insert(inner.end(), ribbon.inner.begin(), ribbon.inner.end());
                   }
                 }
                 reply.arrays.addPoints("boundary", boundary);
                 reply.arrays.addPoints("inner", inner);
                 return reply;
               });

  commands.add("surface.get", R"(Get the surface that is shown as a triangle mesh: all of it, or the part of one face.
Arguments:
  face: integer, optional - the face, counted from 1; without it, the whole surface with common boundary points merged
Returns arrays:
  points: N x 3 numbers
  triangles: M x 3 integers - vertex numbers counted from 0
  faces: M integers - the whole surface: for every triangle its face, counted from 1 (0: a triangle of a Doo-Sabin surface that comes from an edge or a vertex of the cage)
  domain: N x 3 numbers - one patch: the point of the patch's planar domain (z = 0) that each point is the image of (not for a subdivision surface)
Example: {"face": 1})",
               [this](const af::Json& args, const af::Arrays&) {
                 if (subdivided()) {
                   if (!designer_ || !designer_->hasModel()) throw af::Error("no model is loaded");
                   if (!subdivisionError_.empty()) throw af::Error(subdivisionError_);
                 } else if (!designer_ || !designer_->design().complete) {
                   throw af::Error("there is no surface: " + error_);
                 }
                 finishSurface();
                 af::Reply reply;
                 long face = -1;
                 if (args.contains("face")) {
                   if (!args["face"].is_number_integer()) throw af::Error("face must be an integer");
                   const std::size_t f =
                       std::size_t(numberIn(args["face"], "face", 1, double(designer_->design().faces.size()))) - 1;
                   face = long(f);
                   if (!subdivided()) {
                     if (!patches_[f].error.empty()) throw af::Error(patches_[f].error);
                     reply.arrays.addPoints("domain", patches_[f].domain);
                   }
                 } else {
                   std::vector<std::uint32_t> faces;
                   for (af::Index f : surface_.triangleFace) faces.push_back(f + 1);   // (kNoFace + 1 is 0)
                   reply.arrays.add<std::uint32_t>("faces", faces);
                 }
                 const af::TriMesh mesh = surfaceMesh(face);
                 reply.arrays.addPoints("points", mesh.points);
                 std::vector<std::uint32_t> triangles;
                 for (const auto& t : mesh.triangles) triangles.insert(triangles.end(), t.begin(), t.end());
                 reply.arrays.add<std::uint32_t>("triangles", triangles, {mesh.triangles.size(), 3});
                 return reply;
               });

  commands.add("export", R"(Get one of the files of File > Export as text.
Arguments:
  what: string - "obj" (the surface that is shown as OBJ mesh), "stl" (as ASCII STL), "mgbs" (the ribbons of one face, for libcdgbs), "offsets", "chamfers" or "controls" (offset polygons, chamfers, control nets of the ribbons, as OBJ)
  face: integer, optional - only that face, counted from 1 (needed for "mgbs")
Returns:
  name: string - a file name for it
  text: string - the contents
Example: {"what": "stl"})",
               [this](const af::Json& args, const af::Arrays&) {
                 static constexpr const char* kKinds[] = {"obj", "stl", "mgbs", "offsets", "chamfers", "controls"};
                 const Export what = Export(keyIn(args.at("what"), "what", kKinds));
                 long face = -1;
                 if (args.contains("face")) {
                   if (!args["face"].is_number_integer()) throw af::Error("face must be an integer");
                   face = long(numberIn(args["face"], "face", 1, 1e9)) - 1;
                 }
                 af::Reply reply;
                 reply.result["text"] = exportText(what, face);
                 reply.result["name"] = exportName(what, face);
                 return reply;
               });

  commands.add("script.get", R"(Get the Scheme script of the construction, as it is in the editor.
Returns:
  text: string - the script
  shipped: true or false - whether it is the script the applet came with
  running: true or false - whether this text is what the interpreter has run (false: edited since))",
               [this](const af::Json&, const af::Arrays&) {
                 af::Reply reply;
                 reply.result = {{"text", scriptText_}, {"shipped", scriptText_ == scriptOnDisk_},
                                 {"running", scriptText_ == scriptRun_}};
                 return reply;
               });

  commands.add("script.reset", R"(Go back to the script the applet came with, and recompute the model with it.)",
               [this](const af::Json&, const af::Arrays&) {
                 if (!designer_) throw af::Error(error_);
                 scriptText_ = scriptOnDisk_;
                 if (!runScript(scriptOnDisk_)) throw af::Error(error_);
                 finishSurface();
                 return af::Reply{};
               });

  commands.add("recent", R"(Get the recent files (File > Recent). Optionally open one, or empty the list.
Arguments:
  open: integer, optional - open that file of the list again, counted from 0
  clear: true or false, optional - empty the list
Returns:
  files: a list, most recent first, with for each file its name, sample (true for a bundled sample) and bytes (its size)
Example: {"open": 0})",
               [this](const af::Json& args, const af::Arrays&) {
                 if (args.contains("open")) {
                   const std::int64_t index = args["open"].get<std::int64_t>();
                   if (index < 0 || std::size_t(index) >= recent_.entries().size())
                     throw af::Error("there is no such recent file");
                   const af::RecentFiles::Entry entry = recent_.entries()[std::size_t(index)];  // (opening reorders the list)
                   if (entry.sample) {
                     auto file = af::platform::readData(AF_DATA_DIR, "models/" + entry.name);
                     if (!file) throw af::Error("Missing sample " + entry.name);
                     load(std::move(*file), true);
                   } else {
                     load(af::File{entry.name, entry.data});
                   }
                   finishSurface();
                 } else if (args.value("clear", false)) {
                   recent_.clear();
                 }
                 af::Reply reply;
                 reply.result["files"] = af::Json::array();
                 for (const af::RecentFiles::Entry& entry : recent_.entries())
                   reply.result["files"].push_back(
                       {{"name", entry.name}, {"sample", entry.sample}, {"bytes", entry.data.size()}});
                 requestRedraw();
                 return reply;
               });
}

}  // namespace ph
