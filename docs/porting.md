# Porting notes

What was ported, from what, what is the same, what is not, and how that was
checked. The original is [molihua](https://github.com/salvipeter/molihua) at
commit `fa37f55` (2026-06-29): `molihua.scm`, the Qt viewer in `viewer/`
(derived from geo-framework), `run.scm` with the helpers `mgbs2obj`,
`combine-ribbons` and the awk scripts.

## What became what

| Original | Here |
|---|---|
| `molihua.scm` | `data/scheme/molihua.scm`, adapted (below) |
| `scheme-wrapper.cc` (Guile, s7 or Chibi, chosen at build time) | `poly::Scheme`: s7, on every platform |
| `ph-gb.cc`: `PHGB::reload` (reads the script's variables) | `poly::Designer` (`polycore/src/design.cc`) |
| `ph-gb.cc`: `PHGB::updateBaseMesh` (libcdgbs, merging) | `poly::evaluatePatch`, `poly::mergePatches` (`polycore/src/surface.cc`) |
| `triangulator.cc` | `poly::addTriangulatedFace` |
| `ph-gb.cc`: `PHGB::draw`, `object.cc`, `visualization.cc` | `src/display.cc`, `src/objects.hh` and the framework's renderer |
| `options.cc` (the option panel) | the *Model*, *Shape* and *Patches* sections of the sidebar, same labels, defaults and limits |
| `viewer.cc`, `window.cc` (keys, menus, dialogs) | `src/interface.cc`; the dialogs of the *Visualization* menu are in the sidebar |
| `domain-window.cc` | *View > Domain of the selected patch* |
| `run.scm`, `mgbs2obj.cc`, `obj2stl.awk` | `polycli`, and *File > Export* |
| `combine-ribbons.cc` | not ported: a conversion of `.mgbs` files (reading one with libcdgbs, sides merged, and writing it again) that needs nothing of the construction |
| `flip-orientation.awk`, `scale-obj.awk`, `obj2stl.awk` | `tools/`, unchanged |
| jet fitting (CGAL, optional) | not ported, as in applet-simple3d |

## The script

`data/scheme/molihua.scm` is the original file with these changes (also
listed in its header):

1. **A repair.** `direction-blend` takes a third argument. Since the change
   that gave holes their own scaling (`d288b35`), `fix-continuity` passes
   three arguments to every blend, and the blend types *Cubic*, *Cubic -
   simple* and *Cubic - no alpha* end in "wrong number of arguments" in the
   original.
2. `eq?` → `eqv?`, `memq` → `memv` where vertex indices are compared. Whether
   `eq?` holds for equal integers is up to the interpreter; in s7 it does not
   above 8191, so large models would fail. No result changes.
3. `read-obj` is split into `read-obj-port`, `read-obj` and
   `read-obj-string`; `load-model` into `update-model`, `set-model!`,
   `load-model` and `load-model-string`: a model can come from memory and be
   recomputed after a change.
4. Every `write-…` procedure has a `show-…` twin that prints to the current
   output port, so that a host without files can collect the text.
   `show-offsets` prints the loops of a face with `for-each` instead of `map`
   (whose order is unspecified).

The parameters that the original viewer set from its option panel are set the
same way, as floats (`tangent-scale` is `1.3333333333333333`, not `4/3`).

## The interpreter

The original is developed with Guile; the applet needs an interpreter that
runs in a browser, and uses s7, which the original also supports. Where the
two differ in a way the construction notices, s7 is made to behave like Guile
([scheme.md](scheme.md) has the table): division by an inexact zero, `min` /
`max` of mixed exactness, `equal?` on NaN and signed zeros — and no fused
multiply-add, on any platform.

The last one is not cosmetic. The construction takes decisions by the sign of
quantities that are zero up to rounding. Example: face 151 of
`catmark_righthanded-scaled.obj` is a warped quadrilateral with two opposite
edges both perpendicular to a third; the "intersection" of the two edges'
lines is then a point *on* the third edge, and whether it counts as lying
inside the wedge (`in-wedge-region?`: a cross product compared with 0)
decides between an offset of zero width and a normal one. Guile gets the
former; s7 compiled with fused multiply-add (the default on arm64) the
latter; s7 compiled without, the former again. So the applet is compiled
without (`-ffp-contract=off`, `cmake/ThirdParty.cmake`), and desktop and
browser agree with each other and with Guile.

What remains different from Guile: s7 has no big integers. Exact rational
arithmetic that overflows 64 bits continues in floating point (in Guile it
stays exact). No sample comes near that.

### How it was checked

`polycore/tests/reference.txt` holds the results of the **original**
`molihua.scm` under Guile 3.0.11 for all 82 sample cages with the default
parameters, and for 15 of them with each of the other 14 direction blends and
11 more parameter variants — 457 cases, as checksums of all offset vertices,
all ribbon control points and all index lists
([tools/reference/](../tools/reference/README.md)).
`polycore/tests/test_reference.cc` runs the same cases through
`poly::Designer` and requires the same topology and the same numbers to a
relative 1e-9 (they agree to about 1e-13), natively and in WebAssembly. This
includes the cases that go wrong in the original: `catmark_rook_closed`
fails with the same error, and `cube-split` produces the same number of
non-finite coordinates.

## libcdgbs

The original was written against libcdgbs `9c78f0b` (2026-01-25); the library
has changed a lot since. The applet contains **both**: that version
(`extern/libcdgbs-reference`) and the current one, `8663d2e` (2026-12-12,
`extern/libcdgbs`, the version of applet-multisided), and *Patches > libcdgbs
> Version* switches between them while it runs (`design.set {libcdgbs:
"reference"}`, `polycli --libcdgbs reference`). The current one is the
default.

**Reference** gives the surfaces of the original. This was checked: the same
ribbons were given to a separate, unmodified build of `9c78f0b` and to the
applet's built-in copy, and every coordinate and every triangle of every
patch was compared — identical, for 9 cages (198 patches), as GBS patches and
as biharmonic surfaces.

**Current** is called the same way with the same arguments. All 41 commits
between the two versions were built and run on the ribbons of 80 sample
cages; four of them change results on the path the applet uses:

| Commit | What | Affects | Can be switched back |
|---|---|---|---|
| `ccf3461` "fix windowed h constraints" | a bug fix in the parameterization: the ramp of the constraint is linear in the curve parameter, not in the sample index | patches with merged (B-spline) sides, and patches with holes | no |
| `039fa91` "Auto h-widths" | a fix of the automatic widths | patches with holes | no |
| `9f327d2` cut-free periodic parameter for holes | another way to compute the periodic parameter around a hole | patches with holes | `legacy_periodic_cut` (GBS only) |
| `fffdc44` "Base-refined weights are the default" | a new default for the blending weights | sides with more control points than a cubic Bézier curve: merged sides, and **every** patch of the quartic and quintic blends (0.6–1.3 % of the patch size) | `base_refined_mu = false` |

With the current library the applet sets `base_refined_mu = false`, so that
the patches are blended as when the original was written; *Base-refined
weights* (`--base-refined-weights`, `baseRefinedWeights`) turns the library's
new default on. It leaves `legacy_periodic_cut` off: with it, 8 of the 85
patches with holes are closer to the old results and 3 are farther.

Current, with these settings, against Reference on the 80 cages at the
default options (distances between the surfaces, relative to the diagonal of
the patch):

- of 2116 patches without holes, 1923 are bitwise identical; the other 193 —
  those with merged sides — differ by 2.2e-3 in the median, 1.4e-2 at most;
- all 85 patches with holes differ, by about 9e-4 in the median and 3e-3 to
  4e-3 at the 90th percentile, and their meshes have other numbers of
  vertices;
- the boundary curves of all patches are the same (to 2.4e-15), so the
  patches join as before.

### Two versions in one program

Both versions define the same symbols, so the reference one is compiled with
its namespaces (`libcdgbs`, `GeomUtil`, `MatrixUtil`) and its few free
functions renamed by preprocessor definitions (`ph_libcdgbs_reference` in
`cmake/ThirdParty.cmake`); `polycore/src/cdgbs_patch.inc` — the one place
that calls the library — is compiled once against each
(`cdgbs_current.cc`, `cdgbs_reference.cc`). libgeom, OpenMesh, Triangle and
Eigen are shared: both versions use the same commits of them. If an update
of `extern/libcdgbs` adds a function outside of its namespaces that the
reference version also has, the link fails with "duplicate symbol", and the
name is added to the list in `ThirdParty.cmake`.

Two differences in how the library is called, with either version:

- The original calls `load_ribbons_and_evaluate`, which ignores the results
  of its steps. A patch whose parameterization fails (face 6 of `wall.obj`,
  two faces of `loop_tetrahedron.obj`; in both versions of the library) was
  displayed as a broken mesh; here the same steps are called one by one —
  with either version; the results are the same, see above — and such a
  patch is left out and listed under *patches could not be evaluated*.
- The original passes an unset `std::optional` as the reparameterization when
  *B-spline concave edges* is off (undefined behaviour); here the value of
  the slider is passed, which the library does not use in that case.

## The viewer

Same keys, same colours, same option panel. Differences:

- The surface's normals and curvatures are the framework's (the same
  formulas as geo-framework's); isophotes are computed in the shader.
- Faces of the cage and of the auxiliary polyhedron are triangulated in the
  plane of all their vertices (the original: of the first three, which
  turned faces with a concave first corner over), and the point that marks a
  hole for Triangle is a point inside the hole (the original: the mean of
  its vertices, which need not be).
- *One patch mode* and the *Selected patch* are a matter of the display; the
  script's `only-one-patch` is set only while a file of one patch is written.
  (In the original the viewer stored the patch number counted from 1 in a
  variable that the script's writers read as counted from 0.)
- *Reload* (R) evaluates the script and recomputes the model from the file as
  it was read; a browser cannot re-read a local file. On the desktop the
  script is re-read from `data/scheme/molihua.scm` if it changed.
- The construction is recomputed when a parameter changes, without
  evaluating the script again — so values set in the console
  (`magic-constant`, …) stay until the script is run.

## Not done

- **Windows** has not been built. The CMake files carry the settings MSVC
  needs for the libraries (as applet-multisided's do) and for s7
  (`HAVE_COMPLEX_NUMBERS=0`), untested.
- The time limit of the interpreter does not stop every endless loop
  ([scheme.md](scheme.md)).
