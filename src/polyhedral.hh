// The applet: ph::Polyhedral.
//
//   polyhedral.hh  the class: its state and what each part does
//   model.cc       loading, the construction, the patches (evaluated a few per frame)
//   display.cc     from a design and its surface to the objects of the scene
//   interface.cc   the menu bar, the sidebar, the Scheme and Domain windows, the keys
//   commands.cc    the script commands
//   names.hh       choices of the display, colours, the Help and About texts
//   objects.hh     scene objects the framework does not have
//
// How a change travels: a parameter, the cage or the script changes ->
// recompute() runs the construction (poly::Designer: Scheme, fast) ->
// showDesign() rebuilds the cage, offsets, chamfers and ribbons in the scene,
// scheduleSurface() queues the faces whose ribbons or options changed ->
// advanceSurface(), called every frame, evaluates queued patches (libcdgbs,
// slow) for a few milliseconds -> when the queue is empty, showSurface()
// merges the patches into the surface that is displayed.
//
// With a subdivision surface chosen instead (kind_), no patch is evaluated:
// scheduleSurface() calls showSurface() at once, which subdivides the cage.
#pragma once

#include "names.hh"
#include "objects.hh"

#include <poly/design.hh>
#include <poly/subdivide.hh>
#include <poly/surface.hh>

#include <af/af.hh>
#include <af/recent.hh>

#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ph {

class Polyhedral : public af::App {
public:
  Polyhedral();

private:
  // --- The construction (model.cc) -------------------------------------------------------

  // The interpreter with the script, the cage and the shape parameters.
  // Created in setup(); null only if the shipped script is missing or broken.
  std::unique_ptr<poly::Designer> designer_;
  // How the patches are computed (the "Patches" section of the sidebar).
  poly::SurfaceOptions options_;

  // The file of the cage, for Reload and for the name of exported files.
  af::File modelFile_;
  bool modelIsSample_ = false;
  af::RecentFiles recent_;  // behind File > Recent

  // The message of the last failure of the script or the construction (shown
  // in the sidebar until something succeeds), and the complaints about
  // single patches.
  std::string error_;
  std::vector<std::string> patchErrors_;

  // The script as shipped / as last read from the data directory, and the
  // text in the editor.  `scriptRun_` is the text the interpreter holds.
  std::string scriptOnDisk_, scriptText_, scriptRun_;
  // The console: what was typed and what came back, and the input line.
  std::string consoleLog_, consoleInput_;
  bool consoleScroll_ = false;

  // Which surface is shown; for the subdivision surfaces, how many steps
  // and how complex faces are divided first (poly/subdivide.hh).
  SurfaceKind kind_ = SurfaceKind::Patches;
  int level_ = 3;
  poly::FaceSplit split_ = poly::FaceSplit::ConvexParts;
  // What the last subdivision gave: the steps made (fewer than level_ if the
  // mesh would have become too large), its size, or why there is none.
  int levelDone_ = 0;
  std::size_t subdivisionFaces_ = 0, dividedFaces_ = 0;
  std::string subdivisionError_;
  SurfaceKind shownKind_ = SurfaceKind::Patches;   // the kind surface_ is of
  bool subdivided() const { return kind_ != SurfaceKind::Patches; }

  // One evaluated patch per face, with what it was computed from: a patch
  // is evaluated again only if that changed.
  struct PatchInput {
    std::vector<std::vector<poly::Ribbon>> ribbons;
    double edgeLength = 0;
    poly::SurfaceOptions options;
    // Bit by bit: ribbons that are not finite (NaN) are "the same" as
    // themselves, and are not evaluated again and again.
    bool operator==(const PatchInput& other) const;
  };
  std::vector<poly::PatchSurface> patches_;
  std::vector<PatchInput> patchInputs_;
  std::vector<char> patchReady_;
  std::deque<std::size_t> pending_;   // faces waiting for evaluation
  std::size_t pendingTotal_ = 0;      // how many there were when the queue was filled
  bool surfaceStale_ = false;         // patches changed since the surface was merged
  poly::Surface surface_;             // all patches, merged
  // Normals and curvatures of the merged surface.  One patch mode shows a
  // part of the surface with these values: estimated across the boundaries
  // of the patches, which is what tells how smoothly they join.
  std::vector<af::Vec3> surfaceNormals_;
  std::vector<double> surfaceMean_, surfaceGauss_;

  // Start the interpreter with the shipped script.  False (with error_ set) on failure.
  bool startDesigner();
  // Load a cage, or put a Scheme file into the editor (it is not run: see
  // docs/scheme.md).  Throws af::Error if the file cannot be used at all.
  void load(af::File file, bool sample = false, bool remember = true);
  void open(af::File file, bool sample = false, bool remember = true);   // load(), failure as status
  void openSample(const std::string& name, bool remember = true);
  void openDialog();
  // Run the construction for the current cage and parameters, then show the
  // result and queue the patches.  `wait`: evaluate them all before returning.
  void recompute(bool wait = false);
  // R: run the script again — the file of the data directory if it changed
  // there, else the text that is running — and recompute the model from its file.
  void reload();
  // Evaluate `text` as the script.  False (with error_ set) on failure.
  bool runScript(const std::string& text);
  void runConsole();
  void note(const std::string& failure);   // set error_ and tell the user

  // Queue the patches that have changed; with a subdivision surface, show it.
  void scheduleSurface();
  void advanceSurface(double budgetSeconds);
  void finishSurface() { advanceSurface(-1.0); }   // all of the queue, now
  bool surfaceReady() const { return pending_.empty() && !surfaceStale_; }

  // What File > Export offers; `text` throws af::Error if there is nothing to write.
  enum class Export { SurfaceObj, SurfaceStl, PatchRibbons, Offsets, Chamfers, Controls };
  // The surface that is shown, or its part of one face, with the points it uses.
  af::TriMesh surfaceMesh(long face);
  std::string exportText(Export what, long face);
  std::string exportName(Export what, long face) const;
  void exportFile(Export what);

  // --- The scene (display.cc) -------------------------------------------------------------

  Display display_;
  bool editCage_ = false;      // the vertices of the cage are handles
  bool whiteBackground_ = false;

  // The objects of the scene, in drawing order.  All exist from setup() on;
  // showDesign() / showSurface() fill them, applyDisplay() shows and hides them.
  std::shared_ptr<af::MeshObject> surfaceObject_;
  std::shared_ptr<FlatMesh> cageSolid_, auxiliarySolid_, chamferSolid_;
  std::shared_ptr<CageNet> cageNet_;
  std::shared_ptr<af::LinesObject> offsetLines_, boundaryLines_, chamferLines_, miscLines_;
  // The artificial edges that divide complex faces for subdivision.
  std::shared_ptr<af::LinesObject> dividingLines_;
  std::shared_ptr<ColoredLines> ribbonLines_;

  // The domain of the selected patch, in a view of its own (the Domain window).
  af::Scene domainScene_;
  af::View domainView_;
  af::Style domainStyle_;
  std::shared_ptr<af::LinesObject> domainLines_;
  bool showDomain_ = false, fitDomain_ = true;

  void createObjects();
  // The design has changed: rebuild the cage and the auxiliary polyhedron,
  // then showDetails().
  void showDesign();
  // Offsets, boundaries, ribbons, chamfers and lines of the script, as
  // display_ wants them (which kind, of which face).
  void showDetails();
  // The patches have changed: merge them — or subdivide the cage —, then
  // showSurfacePart().
  void showSurface();
  // The surface, or the part of it that one patch mode shows; and its domain.
  void showSurfacePart();
  // display_ has changed: showDetails(), showSurfacePart() and what is visible.
  void applyDisplay();
  // Frame the model; adapt the slicing density to its size.
  void resetView();
  void lookAlong(const af::Vec3& direction, const af::Vec3& up);
  // The face one patch mode shows, or -1 for all.
  long shownFace() const;

  // --- Interface (interface.cc) -------------------------------------------------------------

  bool showHelp_ = false, showAbout_ = false, showScheme_ = false;

  void menuBar();
  void modelSection();
  void methodSection();
  void shapeSection();
  void patchSection();
  void showSection();
  void surfaceSection();
  void schemeWindow();
  void domainWindow();

  // --- Hooks ----------------------------------------------------------------------------------

  void setup() override;
  void gui() override;
  void onKey(ImGuiKey key) override;
  void onFile(af::File file) override { load(std::move(file)); }
  void onEdit(af::Object& object, std::size_t handle) override;

  // --- Script commands (commands.cc) ----------------------------------------------------------

  void registerCommands();
  af::Json describe() const;   // the result of "design.get"
};

}  // namespace ph
