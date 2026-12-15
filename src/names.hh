// What the applet calls things: the choices of the display, their keys for
// scripts, colours, and the texts of the Help and About windows.
#pragma once

#include <af/af.hh>

#include <cstddef>
#include <string>
#include <string_view>

namespace ph {

// --- What is shown besides the surface (keys as in the original viewer) ---------------

enum class CageDisplay { None, Net, Surface, Both };            // C
enum class ChamferDisplay { None, Net, Surface };                // F
enum class BoundaryDisplay { None, ControlPolygon, Curve };      // D
enum class RibbonDisplay { None, Net, Surface };                 // B

inline constexpr const char* kCageLabels[] = {"None", "Net", "Polyhedron", "Both"};
inline constexpr const char* kCageKeys[] = {"none", "net", "surface", "both"};
inline constexpr const char* kChamferLabels[] = {"None", "Net", "Surface"};
inline constexpr const char* kChamferKeys[] = {"none", "net", "surface"};
inline constexpr const char* kBoundaryLabels[] = {"None", "Control polygon", "Curve"};
inline constexpr const char* kBoundaryKeys[] = {"none", "polygon", "curve"};
inline constexpr const char* kRibbonLabels[] = {"None", "Net", "Surface"};
inline constexpr const char* kRibbonKeys[] = {"none", "net", "surface"};

// --- Which surface is shown ------------------------------------------------------------

// The patches of the construction, or a subdivision surface of the cage for
// comparison (U).
enum class SurfaceKind { Patches, CatmullClark, DooSabin };
inline constexpr const char* kSurfaceLabels[] = {"GBS patches", "Catmull-Clark", "Doo-Sabin"};
inline constexpr const char* kSurfaceKeys[] = {"patches", "catmull-clark", "doo-sabin"};
// How subdivision divides concave faces and faces with holes (poly::FaceSplit).
inline constexpr const char* kSplitLabels[] = {"Triangles", "Convex polygons"};
inline constexpr const char* kSplitKeys[] = {"triangles", "convex"};

struct Display {
  CageDisplay cage = CageDisplay::Net;
  bool offsets = false;                                  // V: the offset polygons
  bool auxiliary = false;                                // A: the auxiliary polyhedron
  ChamferDisplay chamfers = ChamferDisplay::None;
  BoundaryDisplay boundaries = BoundaryDisplay::None;
  RibbonDisplay ribbons = RibbonDisplay::None;
  bool miscLines = false;                                // K: the script's `misc-lines`
  // The ribbon surfaces are drawn as parameter lines: up to `ribbonExtent`
  // across (1 = the whole ribbon), on a grid of the two resolutions.
  double ribbonExtent = 1.0;
  int ribbonAlong = 10, ribbonAcross = 5;
  // One patch mode: only face `face` (counted from 0) and what belongs to it.
  bool onePatch = false;
  std::size_t face = 0;
  // Surface transparency (T): the opacity the surface has while it is on.
  bool transparent = false;
  double transparency = 0.5;
};

namespace limits {
inline constexpr double kMinRibbonExtent = 0.1, kMaxRibbonExtent = 1.0;
inline constexpr int kMinRibbonLines = 2, kMaxRibbonLines = 50;
}  // namespace limits

// --- Colours and sizes (those of the original viewer) -----------------------------------

namespace look {
inline const af::Vec3 kBackground{0.33, 0.33, 0.43};
inline const af::Vec3 kWhite{1.0, 1.0, 1.0};
inline const af::Vec3 kSurface{0.745, 0.784, 0.824};
inline const af::Vec3 kCageNet{0.3, 0.3, 1.0};
inline const af::Vec3 kCageSurface{0.3, 0.7, 0.4};
inline const af::Vec3 kAuxiliary{0.0, 0.7, 0.8};
inline const af::Vec3 kOffsets{1.0, 0.7, 0.0};
inline const af::Vec3 kBoundaries{0.0, 0.7, 0.7};
inline const af::Vec3 kChamfers{1.0, 0.0, 0.7};
inline const af::Vec3 kMiscLines{0.0, 0.0, 0.0};
inline const af::Vec3 kDividingEdges{1.0, 0.25, 0.2};   // red, as in Fig. 2 of the paper
inline constexpr float kDividingWidth = 2.0f;
inline const af::Vec3 kDomainBackground{1.0, 1.0, 1.0};
inline const af::Vec3 kDomainLines{0.0, 0.0, 0.0};
inline constexpr double kChamferOpacity = 0.5;
inline constexpr float kLineWidth = 4.0f;       // pixels
inline constexpr float kDomainLineWidth = 1.0f;
inline constexpr int kBoundarySamples = 100;    // segments of a boundary curve
}  // namespace look

// --- Texts ---------------------------------------------------------------------------------

inline constexpr const char* kTitle = "Polyhedral design";

// File types offered by the Open dialog.
inline constexpr const char* kFileTypes = ".obj,.scm";

inline constexpr const char* kHelp =
    "A closed polyhedron (the cage) is turned into a smooth surface: one multi-sided patch per face, "
    "joined with tangent-plane continuity. Faces may be concave and may have holes.\n"
    "\n"
    "For comparison, the sidebar's Method shows the Catmull-Clark or the Doo-Sabin subdivision surface of "
    "the same cage instead. These need convex faces: concave faces and faces with holes are first divided "
    "by edges between their own vertices (drawn in red with the cage net), into convex polygons or into "
    "triangles.\n"
    "\n"
    "Mouse\n"
    "  drag: rotate   right-drag: pan   wheel or middle-drag: zoom\n"
    "  double-click a slider to type its value\n"
    "\n"
    "Keys\n"
    "  R  reload: run the script again and recompute the model\n"
    "  O  orthographic projection       H  white background\n"
    "  T  transparent surface (+ / - change the transparency)\n"
    "  P  plain shading                 M  mean curvature map\n"
    "  G  Gauss curvature map           I  isophote lines\n"
    "  E  environment map\n"
    "  L  slicing map (+ / - change the density, * slices along the view)\n"
    "  C  cage: none / net / polyhedron / both\n"
    "  A  auxiliary polyhedron          V  offset polygons\n"
    "  F  chamfers: none / net / surface\n"
    "  D  boundaries: none / control polygon / curve\n"
    "  B  ribbons: none / net / surface\n"
    "  S  solid                         W  wireframe\n"
    "  K  miscellaneous lines of the script\n"
    "  U  method: patches / Catmull-Clark / Doo-Sabin\n"
    "  X / Y / Z  look along an axis (with Shift: from the other side)\n"
    "  ?  this help\n"
    "\n"
    "Files\n"
    "  The cage is a Wavefront OBJ file. A face with holes is followed by the comment \"#h N\"; the next N "
    "faces are its holes, with the opposite orientation. Open a file, drop it onto the window, or choose a "
    "sample. The results are saved under File > Export.\n"
    "\n"
    "Editing the cage\n"
    "  With \"Edit vertices\" on (and the cage net shown), Shift-click a vertex of the cage, then Shift-drag "
    "one of the arrows, or Ctrl-drag (Cmd-drag on macOS) to move it in the screen plane. The construction "
    "expects planar faces; it tolerates slightly warped ones.\n"
    "\n"
    "Scheme\n"
    "  The construction is a Scheme program, and the Scheme window shows it. Change it and press Run "
    "(Ctrl+Enter) to try a variant while the applet runs; the Console evaluates single expressions, for "
    "example (set! magic-constant 0.9), and recomputes the model. R runs the script again, which undoes "
    "such changes. On the desktop the script is the file data/scheme/molihua.scm: edit it in your own "
    "editor and press R.\n"
    "\n"
    "Scripting\n"
    "  The parameters, the display and the results are also available as commands, from JavaScript, "
    "Python or Julia. In the browser, add ?python to the address of the page for a Python console in "
    "which app is this applet; app.help() lists the commands.";

inline constexpr const char* kAbout =
    "Polyhedral design with ribbon-based multi-sided patches.\n"
    "\n"
    "The method: P. Salvi, J. Sz\xc3\xb6rfi, M. Vaitkus, T. V\xc3\xa1rady, Topology-preserving polyhedral "
    "design using ribbon-based multi-sided patches, Computer-Aided Design 199 (2026) 104110.\n"
    "\n"
    "The construction is the Scheme program of Peter Salvi's molihua "
    "(https://github.com/salvipeter/molihua), which this applet runs with the s7 interpreter; the patches "
    "are evaluated by libcdgbs of M\xc3\xa1rton Vaitkus. Built on applet-framework.\n"
    "\n"
    "The subdivision surfaces: E. Catmull, J. Clark, Recursively generated B-spline surfaces on arbitrary "
    "topological meshes, and D. Doo, M. Sabin, Behaviour of recursive division surfaces near extraordinary "
    "points, both Computer-Aided Design 10 (1978).\n"
    "\n"
    "NOT FREE FOR COMMERCIAL USE: the domains of the patches are meshed by Triangle (J. R. Shewchuk), "
    "which may be part of a commercial system only by arrangement with its author.\n"
    "\n"
    "The licence notices of everything the applet is built from: the file licenses.txt beside this page, "
    "or the LICENSES folder of the source.";

}  // namespace ph
