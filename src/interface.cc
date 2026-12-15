// The interface: menu bar, sidebar, the Scheme and Domain windows, the keys.
// The sidebar's "Shape" and "Patches" sections are the option panel of the
// original program (molihua/viewer/options.cc), with its labels and limits.
#include "polyhedral.hh"

#include "samples.hh"   // kSamples, kDefaultSample: written by the build from data/models

#include <algorithm>
#include <optional>

namespace ph {

namespace {

// ImGui::InputTextMultiline on a std::string that grows as needed.
int resizeString(ImGuiInputTextCallbackData* data) {
  if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
    auto* text = static_cast<std::string*>(data->UserData);
    text->resize(std::size_t(data->BufTextLen));
    data->Buf = text->data();
  }
  return 0;
}

bool editText(const char* label, std::string& text, const ImVec2& size, ImGuiInputTextFlags flags, bool multiline) {
  flags |= ImGuiInputTextFlags_CallbackResize;
  return multiline ? ImGui::InputTextMultiline(label, text.data(), text.capacity() + 1, size, flags, resizeString, &text)
                   : ImGui::InputText(label, text.data(), text.capacity() + 1, flags, resizeString, &text);
}

// A slider for a double that keeps typed values within its range.
bool slider(const char* label, double& value, double min, double max, const char* format = "%.3f") {
  return ImGui::SliderScalar(label, ImGuiDataType_Double, &value, &min, &max, format, ImGuiSliderFlags_AlwaysClamp);
}

template <class Enum, std::size_t N>
bool choice(const char* label, Enum& value, const char* const (&labels)[N]) {
  int index = int(value);
  if (!ImGui::Combo(label, &index, labels, int(N))) return false;
  value = Enum(index);
  return true;
}

// The next of the `count` choices, in a circle (the keys C, F, D, B).
template <class Enum>
void cycle(Enum& value, int count) {
  value = Enum((int(value) + 1) % count);
}

}  // namespace

// --- Hooks -----------------------------------------------------------------------------------

void Polyhedral::setup() {
  style.color = look::kSurface;
  createObjects();
  // A first look from an oblique direction: most cages have their faces along the axes.
  view.camera.lookAlong({-0.45, -0.5, -0.74}, {0, 1, 0});
  recent_.restore();
  if (!startDesigner()) status(error_);
  registerCommands();
  // Files named in the address of the page or on the command line arrive
  // through onFile(); without any, start with a sample (which is no news for
  // the recent files), complete before the first frame.
  // `?model=torus.obj` (desktop: --model=torus.obj) starts with another of
  // the samples: a page that embeds the applet chooses its model that way.
  if (af::platform::startupFiles().empty()) {
    const std::string sample = af::platform::option("model").value_or(kDefaultSample);
    openSample(sample, false);
    if (!designer_ || !designer_->hasModel()) openSample(kDefaultSample, false);   // no such sample
    finishSurface();
  }
}

void Polyhedral::onEdit(af::Object& object, std::size_t handle) {
  if (&object != cageNet_.get() || !designer_ || handle >= cageNet_->vertices().size()) return;
  try {
    designer_->moveVertex(handle, cageNet_->vertices()[handle]);
    error_.clear();
  } catch (const poly::SchemeError& error) {
    note(error.what());
  } catch (const poly::Error& error) {
    status(error.what());
  }
  showDesign();
  scheduleSurface();
}

void Polyhedral::onKey(ImGuiKey key) {
  const ImGuiIO& io = ImGui::GetIO();
  if (io.KeyCtrl || io.KeySuper) {
    if (key == ImGuiKey_O) {
      if (af::platform::hasFileDialog()) openDialog();
      else status("No file dialog here: drop a file onto the window");
    }
    return;
  }
  if (io.KeyAlt) return;
  const double sign = io.KeyShift ? -1.0 : 1.0;  // Shift + X / Y / Z: from the other side
  switch (key) {
    case ImGuiKey_R: reload(); break;
    case ImGuiKey_O: view.camera.orthographic = !view.camera.orthographic; break;
    case ImGuiKey_H: whiteBackground_ = !whiteBackground_; break;
    case ImGuiKey_T: display_.transparent = !display_.transparent; break;
    case ImGuiKey_P: style.shading = af::Shading::Plain; break;
    case ImGuiKey_M: style.shading = af::Shading::Field; style.field = "mean"; break;
    case ImGuiKey_G: style.shading = af::Shading::Field; style.field = "gauss"; break;
    case ImGuiKey_L: style.shading = af::Shading::Slicing; break;
    case ImGuiKey_I: style.shading = af::Shading::Isophotes; break;
    case ImGuiKey_E: style.shading = af::Shading::Environment; break;
    case ImGuiKey_C: cycle(display_.cage, 4); break;
    case ImGuiKey_A: display_.auxiliary = !display_.auxiliary; break;
    case ImGuiKey_V: display_.offsets = !display_.offsets; break;
    case ImGuiKey_F: cycle(display_.chamfers, 3); break;
    case ImGuiKey_D: cycle(display_.boundaries, 3); applyDisplay(); break;
    case ImGuiKey_B: cycle(display_.ribbons, 3); applyDisplay(); break;
    case ImGuiKey_S: style.solid = !style.solid; break;
    case ImGuiKey_W: style.wireframe = !style.wireframe; break;
    case ImGuiKey_K: display_.miscLines = !display_.miscLines; break;
    case ImGuiKey_U: cycle(kind_, 3); scheduleSurface(); break;
    case ImGuiKey_X: lookAlong({sign, 0, 0}, {0, 1, 0}); break;
    case ImGuiKey_Y: lookAlong({0, sign, 0}, {0, 0, 1}); break;
    case ImGuiKey_Z: lookAlong({0, 0, sign}, {1, 0, 0}); break;
    case ImGuiKey_Slash: if (io.KeyShift) showHelp_ = !showHelp_; break;
    // + and - change the transparency while the surface is transparent, the
    // density of the slices otherwise; the main-row keys act like the keypad.
    case ImGuiKey_KeypadAdd:
    case ImGuiKey_Equal:
      if (display_.transparent) display_.transparency = std::clamp(display_.transparency - 0.1, 0.0, 1.0);
      else style.slicingScale *= 2;
      break;
    case ImGuiKey_KeypadSubtract:
    case ImGuiKey_Minus:
      if (display_.transparent) display_.transparency = std::clamp(display_.transparency + 0.1, 0.0, 1.0);
      else style.slicingScale /= 2;
      break;
    case ImGuiKey_KeypadMultiply:
    case ImGuiKey_8: style.slicingDirection = view.camera.forward(); break;
    default: break;
  }
}

void Polyhedral::gui() {
  // A few patches per frame while any are waiting: the interface stays alive.
  advanceSurface(0.03);

  // What display_ says, applied to the scene.
  config.background = whiteBackground_ ? look::kWhite : look::kBackground;
  style.surfaceOpacity = display_.transparent ? display_.transparency : 1.0;
  cageNet_->visible = display_.cage == CageDisplay::Net || display_.cage == CageDisplay::Both;
  cageNet_->editable = editCage_;
  cageSolid_->visible = display_.cage == CageDisplay::Surface || display_.cage == CageDisplay::Both;
  auxiliarySolid_->visible = display_.auxiliary;
  offsetLines_->visible = display_.offsets;
  boundaryLines_->visible = display_.boundaries != BoundaryDisplay::None;
  ribbonLines_->visible = display_.ribbons != RibbonDisplay::None;
  chamferLines_->visible = display_.chamfers == ChamferDisplay::Net;
  chamferSolid_->visible = display_.chamfers == ChamferDisplay::Surface;
  miscLines_->visible = display_.miscLines;
  dividingLines_->visible = subdivided() && cageNet_->visible;

  menuBar();
  if (showHelp_) {
    ImGui::SetNextWindowSize({560, 0}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Help", &showHelp_)) ImGui::TextWrapped("%s", kHelp);
    ImGui::End();
  }
  if (showAbout_) {
    ImGui::SetNextWindowSize({460, 0}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("About", &showAbout_)) ImGui::TextWrapped("%s", kAbout);
    ImGui::End();
  }
  if (showScheme_) schemeWindow();
  if (showDomain_) domainWindow();

  if (!beginSidebar(kTitle)) return;
  modelSection();
  if (ImGui::CollapsingHeader("Method", ImGuiTreeNodeFlags_DefaultOpen)) methodSection();
  if (ImGui::CollapsingHeader("Shape", ImGuiTreeNodeFlags_DefaultOpen)) shapeSection();
  if (ImGui::CollapsingHeader("Patches")) patchSection();
  if (ImGui::CollapsingHeader("Show", ImGuiTreeNodeFlags_DefaultOpen)) showSection();
  if (ImGui::CollapsingHeader("Surface", ImGuiTreeNodeFlags_DefaultOpen)) surfaceSection();
  if (ImGui::CollapsingHeader("Appearance")) {
    af::panels::markers(style);
    af::panels::color("Surface", style.color);
    ImGui::Checkbox("White background (H)", &whiteBackground_);
  }
  endSidebar();
}

// --- Menu bar ----------------------------------------------------------------------------------

void Polyhedral::menuBar() {
  if (!ImGui::BeginMainMenuBar()) return;
  if (ImGui::BeginMenu("File")) {
    // The desktop build has no file dialog: files are dropped onto the window.
    const bool dialog = af::platform::hasFileDialog();
    if (ImGui::MenuItem("Open...", "Ctrl+O", false, dialog)) openDialog();
    if (!dialog) ImGui::TextDisabled("(drop a file onto the window)");
    if (ImGui::BeginMenu("Samples")) {
      for (const char* sample : kSamples)
        if (ImGui::MenuItem(sample, nullptr, modelIsSample_ && modelFile_.name == sample)) openSample(sample);
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Recent", !recent_.entries().empty())) {
      std::optional<af::RecentFiles::Entry> chosen;  // opened after the loop: opening reorders the list
      for (std::size_t i = 0; i < recent_.entries().size(); ++i) {
        const af::RecentFiles::Entry& entry = recent_.entries()[i];
        ImGui::PushID(int(i));
        if (ImGui::MenuItem(entry.name.c_str(), entry.sample ? "sample" : nullptr)) chosen = entry;
        ImGui::PopID();
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Clear this list")) recent_.clear();
      ImGui::SetItemTooltip("The list, with the files in it, is kept on this computer between sessions:\n"
                            "in the browser's storage for this page, or in a configuration folder on the desktop.");
      ImGui::EndMenu();
      if (chosen) {
        if (chosen->sample) openSample(chosen->name);
        else open(af::File{chosen->name, chosen->data});
      }
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Reload", "R")) reload();
    ImGui::SetItemTooltip("Run the script again and recompute the model from its file");
    const bool complete = designer_ && designer_->design().complete;
    if (ImGui::BeginMenu("Export", complete || (subdivided() && designer_ && designer_->hasModel()))) {
      const char* scope = display_.onePatch ? "of the selected patch" : "of the whole model";
      if (ImGui::MenuItem("Surface as OBJ mesh")) exportFile(Export::SurfaceObj);
      ImGui::SetItemTooltip("%s", scope);
      if (ImGui::MenuItem("Surface as STL")) exportFile(Export::SurfaceStl);
      ImGui::SetItemTooltip("%s", scope);
      ImGui::BeginDisabled(!complete);   // what follows is of the construction
      if (ImGui::MenuItem("Ribbons of the selected patch (.mgbs)")) exportFile(Export::PatchRibbons);
      ImGui::SetItemTooltip("The file libcdgbs reads; the selected patch is the one of one patch mode");
      ImGui::Separator();
      if (ImGui::MenuItem("Offset polygons (OBJ)")) exportFile(Export::Offsets);
      if (ImGui::MenuItem("Chamfers (OBJ)")) exportFile(Export::Chamfers);
      if (ImGui::MenuItem("Control nets of the ribbons (OBJ)")) exportFile(Export::Controls);
      ImGui::EndDisabled();
      ImGui::EndMenu();
    }
    // The picture is taken when this frame is complete.
    if (ImGui::MenuItem("Save picture"))
      capture([](std::string png) { af::platform::saveFile("polyhedral.png", png); });
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("View")) {
    if (ImGui::MenuItem("Fit")) fitView();
    if (ImGui::MenuItem("Along X", "X")) lookAlong({1, 0, 0}, {0, 1, 0});
    if (ImGui::MenuItem("Along Y", "Y")) lookAlong({0, 1, 0}, {0, 0, 1});
    if (ImGui::MenuItem("Along Z", "Z")) lookAlong({0, 0, 1}, {1, 0, 0});
    ImGui::Separator();
    ImGui::MenuItem("Orthographic", "O", &view.camera.orthographic);
    ImGui::MenuItem("White background", "H", &whiteBackground_);
    ImGui::Separator();
    ImGui::MenuItem("Domain of the selected patch", nullptr, &showDomain_);
    ImGui::EndMenu();
  }
  if (ImGui::MenuItem("Scheme")) showScheme_ = !showScheme_;
  if (ImGui::MenuItem("Help")) showHelp_ = !showHelp_;
  if (ImGui::MenuItem("About")) showAbout_ = !showAbout_;
  ImGui::EndMainMenuBar();
}

// --- Sidebar ---------------------------------------------------------------------------------------

void Polyhedral::modelSection() {
  if (!designer_ || !designer_->hasModel()) {
    ImGui::TextDisabled("Nothing loaded. Use File > Open or drop a file.");
  } else {
    const poly::Design& design = designer_->design();
    ImGui::Text("%s: %zu vertices, %zu faces", modelFile_.name.c_str(), design.vertices.size(), design.faces.size());
    // "One patch mode" and "Selected patch", as in the original.
    bool changed = ImGui::Checkbox("One patch mode", &display_.onePatch);
    int selected = int(display_.face) + 1;
    const int faces = std::max(int(design.faces.size()), 1);
    // A number field and two buttons that step by exactly one per click.
    // (Not ImGui's own step buttons: they repeat while held, by the time
    // that has passed — and here no frame is drawn while nothing happens, so
    // one click that is held a moment counts as many.)
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.5f);
    if (ImGui::InputInt("##patch", &selected, 0, 0)) changed = true;
    ImGui::SetItemTooltip("The face (counted from 1) that one patch mode shows,\nwhose domain the Domain window shows,\n"
                          "and whose ribbons File > Export writes");
    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    const ImVec2 square{ImGui::GetFrameHeight(), ImGui::GetFrameHeight()};
    ImGui::SameLine(0, spacing);
    if (ImGui::Button("-##patch", square)) { --selected; changed = true; }
    ImGui::SameLine(0, spacing);
    if (ImGui::Button("+##patch", square)) { ++selected; changed = true; }
    ImGui::SameLine(0, spacing);
    ImGui::TextUnformatted("Selected patch");
    if (changed) display_.face = std::size_t(std::clamp(selected, 1, faces) - 1);
    if (changed) applyDisplay();
  }
  if (!pending_.empty())
    ImGui::Text("Evaluating patches: %zu of %zu", pendingTotal_ - pending_.size(), pendingTotal_);
  if (!error_.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.4f, 1.0f));
    ImGui::TextWrapped("%s", error_.substr(0, error_.find('\n')).c_str());
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("The construction failed; the Console of the Scheme window has the whole message.");
  }
  if (!patchErrors_.empty() && ImGui::TreeNode("patches", "%zu patches could not be evaluated", patchErrors_.size())) {
    for (const std::string& message : patchErrors_) ImGui::TextWrapped("%s", message.c_str());
    ImGui::TreePop();
  }
}

void Polyhedral::methodSection() {
  bool changed = choice("Surface (U)", kind_, kSurfaceLabels);
  ImGui::SetItemTooltip("The surface that is shown: the patches of the construction,\n"
                        "or a subdivision surface of the same cage, for comparison");
  if (subdivided()) {
    changed |= ImGui::SliderInt("Level", &level_, poly::limits::kMinSubdivisionLevel,
                                poly::limits::kMaxSubdivisionLevel, "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Steps of subdivision; 0 shows the cage as it is subdivided:\nwith its complex faces divided");
    changed |= choice("Complex faces", split_, kSplitLabels);
    ImGui::SetItemTooltip("Subdivision needs convex faces. Concave faces and faces with holes are divided\n"
                          "by edges between their own vertices: into triangles, or into the convex polygons\n"
                          "that merging those triangles gives. The edges are drawn in red with the cage net.");
  }
  if (changed) scheduleSurface();
  if (!subdivided()) return;
  if (!subdivisionError_.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.4f, 1.0f));
    ImGui::TextWrapped("%s", subdivisionError_.c_str());
    ImGui::PopStyleColor();
  } else if (designer_ && designer_->hasModel()) {
    const std::size_t faces = designer_->design().faces.size();
    if (dividedFaces_ != faces) ImGui::Text("%zu faces divided into %zu", faces, dividedFaces_);
    ImGui::Text("Level %d: %zu faces", levelDone_, subdivisionFaces_);
    if (levelDone_ < level_) ImGui::TextDisabled("(a further step would give too many)");
  }
}

void Polyhedral::shapeSection() {
  if (!designer_) return;
  poly::Parameters& p = designer_->parameters;
  bool changed = false;
  changed |= ImGui::Checkbox("Edge-based offsets", &p.edgeBasedOffsets);
  ImGui::SetItemTooltip("The same offset distance on both faces of an edge: the smaller one");
  changed |= slider("Fullness", p.fullness, poly::limits::kMinFullness, poly::limits::kMaxFullness, "%.2f");
  ImGui::SetItemTooltip("Size of the offsets: large follows the cage closely, small is rounder");
  changed |= ImGui::Checkbox("Shrink inwards", &p.shrinkInwards);
  ImGui::SameLine();
  changed |= ImGui::Checkbox("Shrink outwards", &p.shrinkOutwards);
  ImGui::SetItemTooltip("The two halves of the correction of tilted chamfers");
  changed |= slider("Tangent scaling", p.tangentScale, poly::limits::kMinScale, poly::limits::kMaxScale);
  ImGui::SetItemTooltip("Scaling of the ribbons at three-sided chamfers; 4/3 in the paper");
  changed |= slider("Midvector scaling", p.midvectorScale, poly::limits::kMinScale, poly::limits::kMaxScale);
  ImGui::SetItemTooltip("Middle cross-derivative of the cubic, quartic and quintic blends; Magic does not use it");
  if (ImGui::BeginCombo("Direction blend", poly::labelOf(p.blend))) {
    for (std::size_t i = 0; i < poly::kDirectionBlendCount; ++i) {
      const auto blend = poly::DirectionBlend(i);
      if (ImGui::Selectable(poly::labelOf(blend), blend == p.blend)) {
        p.blend = blend;
        changed = true;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SetItemTooltip("How the ribbons of the two faces at an edge get a common tangent plane.\n"
                        "Magic is the method of the paper; None leaves them as they are.");
  changed |= ImGui::Checkbox("Cubic cross-degree", &p.cubicCrossDegree);
  ImGui::SetItemTooltip("Quartic and quintic blends: scale the cross-derivatives as for a cubic ribbon");
  if (changed) recompute();
}

void Polyhedral::patchSection() {
  bool changed = false;
  changed |= ImGui::SliderInt("Resolution", &options_.resolution, poly::limits::kMinResolution,
                              poly::limits::kMaxResolution, "%d", ImGuiSliderFlags_AlwaysClamp);
  ImGui::SetItemTooltip("Triangle edges are the diagonal of the model's bounding box divided by this");
  changed |= ImGui::Checkbox("B-spline concave edges", &options_.concaveBSpline);
  ImGui::SetItemTooltip("Sides that join smoothly at a concave corner become one B-spline side");
  ImGui::BeginDisabled(!options_.concaveBSpline);
  changed |= slider("B-spline reparameterization", options_.reparameterization,
                    poly::limits::kMinReparameterization, poly::limits::kMaxReparameterization, "%.2f");
  ImGui::EndDisabled();
  changed |= ImGui::Checkbox("Restricted parameterization", &options_.restricted);
  changed |= ImGui::Checkbox("C1 ribbon merge", &options_.c1Merge);
  changed |= ImGui::Checkbox("C1 ribbon inner merge", &options_.c1InnerMerge);
  ImGui::SetItemTooltip("The sides of a hole as one closed side");
  changed |= ImGui::Checkbox("Cross-reparameterization", &options_.crossReparameterization);
  ImGui::SeparatorText("Loop scaling factor");
  changed |= ImGui::Checkbox("Automatic", &options_.automaticLoopScale);
  ImGui::SetItemTooltip("The size of the holes in the domain of a patch");
  ImGui::BeginDisabled(options_.automaticLoopScale);
  changed |= slider("Factor", options_.loopScale, poly::limits::kMinLoopScale, poly::limits::kMaxLoopScale, "%.2f");
  ImGui::EndDisabled();
  ImGui::Separator();
  changed |= ImGui::Checkbox("Biharmonic surfaces", &options_.biharmonic);
  ImGui::SetItemTooltip("The biharmonic surface over the same domain instead of the GBS patch");
  ImGui::SeparatorText("libcdgbs");
  static constexpr const char* kLibraries[] = {"Current", "Reference (January 2026)"};
  int library = int(options_.library);
  if (ImGui::Combo("Version", &library, kLibraries, IM_ARRAYSIZE(kLibraries))) {
    options_.library = poly::CdgbsLibrary(library);
    changed = true;
  }
  ImGui::SetItemTooltip("The library that evaluates the patches. Reference is the version the original program\n"
                        "was written against: its surfaces, to the bit. Current has the fixes made since;\n"
                        "the two differ on faces with concave corners or holes, slightly.");
  ImGui::BeginDisabled(options_.library != poly::CdgbsLibrary::Current);
  changed |= ImGui::Checkbox("Base-refined weights", &options_.baseRefinedWeights);
  ImGui::SetItemTooltip("Current version only: the blending weights that libcdgbs now uses by default.\n"
                        "They matter for sides with more control points than a cubic Bezier curve:\n"
                        "merged B-spline sides, quartic and quintic blends.");
  ImGui::EndDisabled();
  if (changed) scheduleSurface();
}

void Polyhedral::showSection() {
  bool changed = false;
  choice("Cage (C)", display_.cage, kCageLabels);
  ImGui::Checkbox("Edit vertices", &editCage_);
  ImGui::SetItemTooltip("Shift-click a vertex of the cage net, then Shift-drag an arrow\n"
                        "(Ctrl-drag: in the screen plane)");
  ImGui::Checkbox("Tap selects", &editor.clickSelects);
  ImGui::SetItemTooltip("Select and drag with a plain click or tap, without holding Shift");
  if (auto position = editor.selectedPosition(style); editCage_ && position && editor.selectedObject() == cageNet_) {
    if (ImGui::InputScalarN("Vertex", ImGuiDataType_Double, position->data(), 3, nullptr, nullptr, "%.5g")) {
      cageNet_->moveHandle(editor.selectedHandle(), *position);
      onEdit(*cageNet_, editor.selectedHandle());
    }
  }
  ImGui::Checkbox("Auxiliary polyhedron (A)", &display_.auxiliary);
  ImGui::Checkbox("Offsets (V)", &display_.offsets);
  choice("Chamfers (F)", display_.chamfers, kChamferLabels);
  changed |= choice("Boundaries (D)", display_.boundaries, kBoundaryLabels);
  changed |= choice("Ribbons (B)", display_.ribbons, kRibbonLabels);
  if (display_.ribbons == RibbonDisplay::Surface) {
    // The "ribbon parameters" of the original's Visualization menu.
    changed |= slider("Max. h value", display_.ribbonExtent, limits::kMinRibbonExtent, limits::kMaxRibbonExtent, "%.2f");
    changed |= ImGui::SliderInt("h-resolution", &display_.ribbonAcross, limits::kMinRibbonLines,
                                limits::kMaxRibbonLines, "%d", ImGuiSliderFlags_AlwaysClamp);
    changed |= ImGui::SliderInt("s-resolution", &display_.ribbonAlong, limits::kMinRibbonLines,
                                limits::kMaxRibbonLines, "%d", ImGuiSliderFlags_AlwaysClamp);
  }
  ImGui::Checkbox("Lines of the script (K)", &display_.miscLines);
  ImGui::SetItemTooltip("The segments the script puts into `misc-lines`, for experiments");
  if (changed) applyDisplay();
}

void Polyhedral::surfaceSection() {
  // Shading, solid / wireframe and the options of the shading; the "control
  // net" of the framework has no meaning here.
  af::panels::display(style, {}, false);
  ImGui::Checkbox("Transparent (T)", &display_.transparent);
  if (display_.transparent) af::panels::opacity("Opacity", display_.transparency);
}

// --- Scheme window -----------------------------------------------------------------------------------

void Polyhedral::schemeWindow() {
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowSize({std::min(720.0f, 0.6f * viewport->WorkSize.x), 0.7f * viewport->WorkSize.y},
                           ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos({view.rect.x + 24.0f, view.rect.y + 24.0f}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Scheme", &showScheme_)) {
    ImGui::End();
    return;
  }
  if (!designer_) {
    ImGui::TextWrapped("%s", error_.c_str());
    ImGui::End();
    return;
  }
  if (ImGui::BeginTabBar("scheme")) {
    if (ImGui::BeginTabItem("Script")) {
      // The construction itself.  Run evaluates the text below as the new
      // script and recomputes the model with it.
      bool run = ImGui::Button("Run");
      ImGui::SetItemTooltip("Evaluate this text and recompute the model (Ctrl+Enter in the text)");
      ImGui::SameLine();
      if (ImGui::Button("Revert")) scriptText_ = scriptOnDisk_;
      ImGui::SetItemTooltip("Back to the script the applet came with (press Run to use it)");
      ImGui::SameLine();
      if (ImGui::Button("Save")) af::platform::saveFile("molihua.scm", scriptText_);
      if (af::platform::hasFileDialog()) {
        ImGui::SameLine();
        if (ImGui::Button("Open..."))
          af::platform::openFile(".scm", [this](af::File file) { open(std::move(file)); });
      }
      ImGui::SameLine();
      if (scriptText_ != scriptRun_) ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "edited: not run yet");
      else ImGui::TextDisabled("%s", poly::Scheme::version().c_str());
      run |= editText("##script", scriptText_, ImGui::GetContentRegionAvail(),
                      ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_EnterReturnsTrue, true);
      if (run) runScript(scriptText_);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Console")) {
      // One expression at a time, in the interpreter that holds the model:
      // (set! magic-constant 0.9), (vector-length faces), (chamfer 0), ...
      const float inputHeight = ImGui::GetFrameHeightWithSpacing();
      ImGui::BeginChild("log", {0, -inputHeight}, ImGuiChildFlags_Borders);
      ImGui::TextWrapped("%s", consoleLog_.c_str());
      if (consoleScroll_) {
        ImGui::SetScrollHereY(1.0f);
        consoleScroll_ = false;
      }
      ImGui::EndChild();
      ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 4);
      bool evaluate = editText("##input", consoleInput_, {}, ImGuiInputTextFlags_EnterReturnsTrue, false);
      if (evaluate) ImGui::SetKeyboardFocusHere(-1);  // go on typing
      ImGui::SameLine();
      evaluate |= ImGui::Button("Eval");
      if (evaluate) runConsole();
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  ImGui::End();
}

// --- Domain window -------------------------------------------------------------------------------------

void Polyhedral::domainWindow() {
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  const float size = std::clamp(0.36f * std::min(viewport->WorkSize.x, viewport->WorkSize.y), 220.0f, 460.0f);
  ImGui::SetNextWindowSize({size, size + 2.5f * ImGui::GetFrameHeight()}, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos({viewport->WorkPos.x + viewport->WorkSize.x - size - 12.0f, viewport->WorkPos.y + 12.0f},
                          ImGuiCond_FirstUseEver);
  if (ImGui::Begin("Domain", &showDomain_)) {
    ImGui::Text("Patch %zu", display_.face + 1);
    ImGui::SetItemTooltip("The domain of the selected patch: the planar region, with its mesh,\n"
                          "that the patch is the image of");
    viewWidget(domainView_, look::kDomainBackground,
               [this](af::Renderer& renderer) { domainScene_.draw(renderer, domainView_, domainStyle_); });
    if (fitDomain_ && !domainScene_.bounds().empty()) {  // after viewWidget(): the view's rectangle is known
      domainView_.fit(domainScene_.bounds());
      fitDomain_ = false;
    }
  }
  ImGui::End();
}

}  // namespace ph
