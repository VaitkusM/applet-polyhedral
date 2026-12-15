# Notes for coding agents

Read this first; then `extern/applet-framework/AGENTS.md`, whose rules apply
here too (two targets and one code path, the GL subset, render on demand, no
blocking, commands all-or-nothing, no command that evaluates code).

## Layout

| Path | What |
|---|---|
| `data/scheme/molihua.scm` | The construction (Scheme). The reference implementation of the method; **do not "clean it up"**: every change of a result must be deliberate and shows in the reference test. Its header lists the differences from upstream. |
| `polycore/include/poly/` | Public headers of the graphics-free library: `scheme.hh` (interpreter), `design.hh` (`Designer`, `Design`, `Parameters`), `surface.hh` (patches by libcdgbs), `subdivide.hh` (Catmull–Clark and Doo–Sabin surfaces of the cage, for comparison), `triangulate.hh`, `export.hh`. Framework geometry types only; s7, libcdgbs, OpenMesh, Triangle stay private to `polycore/src/`. |
| `polycore/src/scheme_prelude.hh` | Scheme evaluated at interpreter start: R7RS names s7 lacks, and the numeric fixes that make s7 agree with Guile. |
| `polycore/tests/` | doctest unit tests. `reference.txt` = what the ORIGINAL computes (Guile), regenerated only with `tools/reference/` (see its README). |
| `polycore/cli/polycli.cc` | Command-line tool. |
| `src/` | The applet, class `ph::Polyhedral`: `polyhedral.hh` (state, and a map of the files), `model.cc`, `display.cc`, `interface.cc`, `commands.cc`, `names.hh`, `objects.hh`. |
| `polycore/src/cdgbs_patch.inc` | The only code that calls libcdgbs; compiled twice, against `extern/libcdgbs` (current) and `extern/libcdgbs-reference` (January 2026, pinned for good: it is what "as the original" means — never update it). |
| `cmake/ThirdParty.cmake` | Builds `extern/` libraries from explicit source lists. Emscripten flags never appear here or in `CMakeLists.txt`; third-party targets link `ph_thirdparty_flags`. |
| `tools/smoke.js` | Browser test of every script command. |
| `docs/` | `method.md`, `scheme.md`, `scripting.md`, `embedding.md`, `porting.md`. |

## Build and test (always both targets)

```sh
git submodule update --init                       # once; not --recursive
cmake --preset native && cmake --build --preset native && ctest --preset native
source extern/applet-framework/tools/env.sh       # after tools/setup-emsdk.sh, once
cmake --preset web && cmake --build --preset web && ctest --preset web
(cd extern/applet-framework/tools && npm install) # once
node extern/applet-framework/tools/drive.mjs build/web/dist/applet-polyhedral --script tools/smoke.js
```

See a result: `./build/native/applet-polyhedral --screenshot=/tmp/shot.png
[--model=bogre.obj]`, or `drive.mjs ... --out shot.png --eval
"af.call('display.set', {ribbons: 'net'})"`. A single test case:
`./build/native/polycore/polycore_tests -tc="*reference*"`.

## Rules that are easy to break here

- **Numbers must be the same on every platform.** polycore, s7, libcdgbs and
  Triangle are compiled with `-ffp-contract=off`. The construction decides
  things by the sign of values that are zero up to rounding; a fused
  multiply-add flips them (see `docs/porting.md`). Never add `-ffast-math`.
- **The reference test is the specification** of the construction. If it
  fails after a change to `molihua.scm`, the prelude or `scheme.cc`, the
  change altered results: either that was the point (then regenerate the
  reference *from the original with the same change* and say so in the
  commit), or it is a bug.
- **Two libcdgbs in one program.** The reference one is compiled with its
  global names renamed by `-D` definitions (`ThirdParty.cmake`). After
  updating `extern/libcdgbs`, a "duplicate symbol" at link time means a new
  shared name: add it to that list. Include libcdgbs headers only from
  `cdgbs_patch.inc`.
- **Scheme data is untrusted.** The script can be edited at run time, so
  everything read from the interpreter goes through `Scheme::Value`'s checked
  accessors and may throw `SchemeError`; C++ must never assume a shape.
- **No script command may evaluate Scheme**, and a `.scm` file that arrives
  through `onFile()` is put into the editor, not run (`Polyhedral::load`).
- **Long work is spread over frames.** Patches are evaluated in
  `advanceSurface()` under a time budget; code that needs them all calls
  `finishSurface()` (script commands, exports). Do not evaluate patches
  elsewhere.
- **Hooks do not throw** (except `onFile`): catch `poly::SchemeError` and
  `af::Error` where they occur and call `note()` / `status()`.
- **Faces and patches are counted from 1 in everything a user sees**
  (interface, commands, file names) and from 0 in the code.
- A new script command: register it in `src/commands.cc` with a description
  in the framework's layout, add it to `docs/scripting.md` and `tools/smoke.js`.
- A new sample cage: drop it into `data/models/` (the list the applet offers
  is generated), and regenerate the reference.
