// Loading, the construction and the patches.
#include "polyhedral.hh"

#include <poly/export.hh>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cstring>

namespace ph {

namespace {

constexpr const char* kScriptPath = "scheme/molihua.scm";

// The extension of a file name, in lower case, without the dot.
std::string extensionOf(const std::string& name) {
  const auto dot = name.find_last_of('.');
  std::string extension = dot == std::string::npos ? "" : name.substr(dot + 1);
  std::transform(extension.begin(), extension.end(), extension.begin(),
                 [](unsigned char c) { return char(std::tolower(c)); });
  return extension;
}

// A file name without its extension.
std::string stemOf(const std::string& name) {
  const auto dot = name.find_last_of('.');
  return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

// A mesh without the points no triangle uses.
af::TriMesh compact(const af::TriMesh& mesh) {
  af::TriMesh result;
  std::vector<af::Index> indexOf(mesh.points.size(), af::Index(-1));
  for (const auto& triangle : mesh.triangles) {
    std::array<af::Index, 3> t;
    for (std::size_t c = 0; c < 3; ++c) {
      if (indexOf[triangle[c]] == af::Index(-1)) {
        indexOf[triangle[c]] = af::Index(result.points.size());
        result.points.push_back(mesh.points[triangle[c]]);
      }
      t[c] = indexOf[triangle[c]];
    }
    result.triangles.push_back(t);
  }
  return result;
}

// The first line of a message: what fits the status line.
std::string firstLine(const std::string& text) { return text.substr(0, text.find('\n')); }

}  // namespace

Polyhedral::Polyhedral() : af::App({.title = kTitle, .background = look::kBackground}) {}

bool Polyhedral::startDesigner() {
  const auto file = af::platform::readData(AF_DATA_DIR, kScriptPath);
  if (!file) {
    error_ = std::string("The script ") + kScriptPath + " is missing from the applet's data.";
    return false;
  }
  scriptOnDisk_ = scriptText_ = scriptRun_ = file->data;
  try {
    designer_ = std::make_unique<poly::Designer>(scriptText_);
  } catch (const poly::SchemeError& error) {
    error_ = error.what();
    return false;
  }
  return true;
}

void Polyhedral::note(const std::string& failure) {
  error_ = failure;
  consoleLog_ += failure + "\n";
  consoleScroll_ = true;
  status(firstLine(failure));
}

void Polyhedral::load(af::File file, bool sample, bool remember) {
  if (extensionOf(file.name) == "scm") {
    // A script that arrives from outside — dropped, named in the address of
    // the page, sent by a command — is shown, not run: running it is the
    // user's decision (the Run button).
    scriptText_ = std::move(file.data);
    showScheme_ = true;
    status(file.name + " is in the Scheme editor; press Run to use it");
    return;
  }
  if (!designer_) throw af::Error(error_);
  try {
    designer_->loadModel(file.data);
    error_.clear();
    status("Loaded " + file.name);
  } catch (const poly::Error& error) {
    // Not a polyhedron: the model shown stays.
    throw af::Error("Could not open " + file.name + ": " + error.what());
  } catch (const poly::SchemeError& error) {
    // A polyhedron the construction fails on: its cage is shown, with the reason.
    note(error.what());
  }
  if (remember) recent_.add(file, sample);
  modelFile_ = std::move(file);
  modelIsSample_ = sample;
  if (display_.face >= designer_->design().faces.size()) display_.face = 0;
  // Nothing of the previous model's surface is of use.
  patches_.clear();
  patchInputs_.clear();
  patchReady_.clear();
  surface_ = {};
  editor.clear();
  showDesign();
  scheduleSurface();
  showSurface();
  resetView();
}

void Polyhedral::open(af::File file, bool sample, bool remember) {
  try {
    load(std::move(file), sample, remember);
  } catch (const af::Error& error) {
    status(error.what());
  }
}

void Polyhedral::openSample(const std::string& name, bool remember) {
  if (auto file = af::platform::readData(AF_DATA_DIR, "models/" + name)) open(std::move(*file), true, remember);
  else status("Missing sample " + name);
}

void Polyhedral::openDialog() {
  af::platform::openFile(kFileTypes, [this](af::File file) { open(std::move(file)); });
}

void Polyhedral::recompute(bool wait) {
  if (!designer_ || !designer_->hasModel()) return;
  try {
    designer_->update();
    error_.clear();
  } catch (const poly::SchemeError& error) {
    note(error.what());
  }
  showDesign();
  scheduleSurface();
  if (wait) finishSurface();
  requestRedraw();
}

bool Polyhedral::runScript(const std::string& text) {
  if (!designer_) return false;
  bool good = true;
  try {
    designer_->setScript(text);
    error_.clear();
    status("The script has been run");
  } catch (const poly::SchemeError& error) {
    note(error.what());
    good = false;
  }
  scriptRun_ = text;
  showDesign();
  scheduleSurface();
  requestRedraw();
  return good;
}

void Polyhedral::reload() {
  if (!designer_) return;
  // On the desktop the script is a file that may have been edited meanwhile
  // (the way of working of the original program); otherwise the script that
  // is running is run again, which resets what the console changed.
  std::string script = scriptRun_;
  if (auto file = af::platform::readData(AF_DATA_DIR, kScriptPath); file && file->data != scriptOnDisk_) {
    scriptOnDisk_ = scriptText_ = script = file->data;
    status("The script has changed on disk: read again");
  }
  // Not the editor's text: that may have arrived from outside (a dropped
  // file, a link, a command) and runs only when the user presses Run — and
  // this function can be reached by a command (the framework's "key").
  if (!runScript(script) || modelFile_.data.empty()) return;
  // The cage as it was loaded: moved vertices go back.
  try {
    designer_->loadModel(modelFile_.data);
    error_.clear();
  } catch (const std::exception& error) {
    note(error.what());
  }
  editor.clear();
  showDesign();
  scheduleSurface();
}

void Polyhedral::runConsole() {
  if (!designer_ || consoleInput_.empty()) return;
  consoleLog_ += "> " + consoleInput_ + "\n";
  try {
    consoleLog_ += designer_->evaluate(consoleInput_) + "\n";
  } catch (const poly::SchemeError& error) {
    consoleLog_ += std::string(error.what()) + "\n";
  }
  consoleInput_.clear();
  consoleScroll_ = true;
  // The expression may have changed a parameter or a procedure: show what
  // the construction gives now.  (Patches whose ribbons are the same are not
  // evaluated again, so this costs little when nothing changed.)
  recompute();
}

// --- The patches -------------------------------------------------------------------------

bool Polyhedral::PatchInput::operator==(const PatchInput& other) const {
  if (edgeLength != other.edgeLength || !(options == other.options) || ribbons.size() != other.ribbons.size())
    return false;
  const auto sameRow = [](const std::vector<af::Vec3>& a, const std::vector<af::Vec3>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(af::Vec3)) == 0);
  };
  for (std::size_t l = 0; l < ribbons.size(); ++l) {
    if (ribbons[l].size() != other.ribbons[l].size()) return false;
    for (std::size_t s = 0; s < ribbons[l].size(); ++s)
      if (!sameRow(ribbons[l][s].boundary, other.ribbons[l][s].boundary) ||
          !sameRow(ribbons[l][s].inner, other.ribbons[l][s].inner))
        return false;
  }
  return true;
}

void Polyhedral::scheduleSurface() {
  pending_.clear();
  if (!designer_) return;
  const poly::Design& design = designer_->design();
  const std::size_t faces = design.complete ? design.faces.size() : 0;
  if (patches_.size() != faces || shownKind_ != kind_) surfaceStale_ = true;
  patches_.resize(faces);
  patchInputs_.resize(faces);
  patchReady_.resize(faces, 0);
  const double edge = poly::targetEdgeLength(design, options_.resolution);
  for (std::size_t f = 0; f < faces; ++f) {
    PatchInput input{design.ribbons[f], edge, options_};
    if (patchReady_[f] && patchInputs_[f] == input) continue;
    patchInputs_[f] = std::move(input);
    patchReady_[f] = 0;
    // (A subdivision surface is shown: the patch waits until patches are wanted again.)
    if (subdivided()) continue;
    // The face that is looked at alone comes first.
    if (display_.onePatch && f == display_.face) pending_.push_front(f);
    else pending_.push_back(f);
  }
  pendingTotal_ = pending_.size();
  if (subdivided()) {
    showSurface();
    return;
  }
  if (!pending_.empty()) surfaceStale_ = true;
  if (pending_.empty() && surfaceStale_) showSurface();
}

void Polyhedral::advanceSurface(double budgetSeconds) {
  if (pending_.empty()) return;
  const auto start = std::chrono::steady_clock::now();
  while (!pending_.empty()) {
    const std::size_t f = pending_.front();
    pending_.pop_front();
    patches_[f] = poly::evaluatePatch(patchInputs_[f].ribbons, patchInputs_[f].edgeLength, patchInputs_[f].options);
    patchReady_[f] = 1;
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    if (budgetSeconds >= 0 && elapsed.count() > budgetSeconds) break;
  }
  if (pending_.empty()) showSurface();
  requestRedraw();
}

// --- Export --------------------------------------------------------------------------------

std::string Polyhedral::exportName(Export what, long face) const {
  std::string name = modelFile_.name.empty() ? "model" : stemOf(modelFile_.name);
  if (face >= 0) name += "-" + std::to_string(face + 1);
  switch (what) {
    case Export::SurfaceObj: return name + "-surface.obj";
    case Export::SurfaceStl: return name + ".stl";
    case Export::PatchRibbons: return name + ".mgbs";
    case Export::Offsets: return name + "-offsets.obj";
    case Export::Chamfers: return name + "-chamfers.obj";
    case Export::Controls: return name + "-controls.obj";
  }
  return name;
}

af::TriMesh Polyhedral::surfaceMesh(long face) {
  finishSurface();
  if (face < 0) return surface_.mesh;
  if (subdivided()) return compact(surface_.faceMesh(std::size_t(face)));
  return std::size_t(face) < patches_.size() ? patches_[std::size_t(face)].mesh : af::TriMesh{};
}

std::string Polyhedral::exportText(Export what, long face) {
  if (!designer_ || !designer_->hasModel()) throw af::Error("there is no model to export");
  const poly::Design& design = designer_->design();
  if (face >= long(design.faces.size())) throw af::Error("there is no such face");
  // The subdivision surface needs the cage only; the rest, the construction.
  const bool surface = what == Export::SurfaceObj || what == Export::SurfaceStl;
  if (!design.complete && !(surface && subdivided())) throw af::Error("there is no model to export");
  try {
    switch (what) {
      case Export::SurfaceObj:
      case Export::SurfaceStl: {
        const af::TriMesh mesh = surfaceMesh(face);
        if (mesh.triangles.empty()) throw af::Error("there is no surface to export");
        return what == Export::SurfaceObj ? poly::meshToObj(mesh) : poly::meshToStl(mesh);
      }
      case Export::PatchRibbons:
        if (face < 0) throw af::Error("the ribbons are exported face by face: choose one");
        return designer_->patchFile(std::size_t(face));
      case Export::Offsets: return poly::offsetsToObj(*designer_, face);
      case Export::Chamfers: return poly::chamfersToObj(*designer_, face);
      case Export::Controls: return poly::controlsToObj(*designer_, face);
    }
  } catch (const poly::SchemeError& error) {
    throw af::Error(error.what());
  }
  return {};
}

void Polyhedral::exportFile(Export what) {
  // The ribbons of a patch are always those of the selected face; the rest
  // follows one patch mode.
  const long face = what == Export::PatchRibbons ? long(display_.face) : shownFace();
  try {
    const std::string name = exportName(what, face);
    if (af::platform::saveFile(name, exportText(what, face))) status("Saved " + name);
    else status("Could not save " + name);
  } catch (const af::Error& error) {
    status(error.what());
  }
}

}  // namespace ph
