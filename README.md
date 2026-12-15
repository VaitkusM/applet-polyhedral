# applet-polyhedral

**Polyhedral design with ribbon-based multi-sided patches**, in the browser
and on the desktop: a closed polyhedron — the *cage*, whose faces may be
concave and may have holes — becomes a smooth surface made of one multi-sided
patch per face, with the topology of the cage.

It is a port of Peter Salvi's [molihua](https://github.com/salvipeter/molihua)
to [applet-framework](https://github.com/VaitkusM/applet-framework), and
implements the method of

> P. Salvi, J. Szörfi, M. Vaitkus, T. Várady: *Topology-preserving polyhedral
> design using ribbon-based multi-sided patches.* Computer-Aided Design 199
> (2026) 104110.

**Open it:** <https://vaitkusm.github.io/applet-polyhedral/> — and embedded in
a page: <https://vaitkusm.github.io/applet-polyhedral/embed-demo.html>

> Not free for commercial use: the domain mesher, Triangle, may be part of a
> commercial system only by arrangement with its author. See
> [LICENSES/](LICENSES/README.md); the applet says so under *About*, and the
> notices of everything it is built from are published beside its page as
> `licenses.txt`.

## What it does

- **Reads** a cage as a Wavefront OBJ file. A face with holes is followed by
  the comment `#h N`; the next `N` faces are its holes, with the opposite
  orientation (see `data/models/bogre.obj`). Open a file, drop it onto the
  page, name it in the address (`?file=URL`), or pick one of the 82 samples of
  the original (*File > Samples*).
- **Computes** the offset polygons of the faces, the chamfers at the
  vertices, the ribbons of every side and the patches, and recomputes them as
  you move the sliders: *Fullness*, the chamfer corrections, tangent scaling,
  the fifteen direction blends of the original (*Magic* is the paper's), and
  the options of the patches (B-spline sides at concave corners, the
  parameterization, the size of the holes in the domain, biharmonic surfaces
  instead of GBS patches, and which of two versions of libcdgbs evaluates
  them). Patches are evaluated a few per frame, and only
  those whose ribbons changed.
- **Compares** with recursive subdivision (*Method*): the Catmull–Clark or
  the Doo–Sabin surface of the same cage in place of the patches. These need
  convex faces, so concave faces and faces with holes are first divided by
  edges between their own vertices, into convex polygons or into triangles,
  as Section 3 of the paper discusses: [docs/method.md](docs/method.md#comparison-with-subdivision).
- **Shows** the surface plain, with mean or Gauss curvature, isophotes,
  slicing or an environment map, solid, as wireframe or transparent; the
  cage, the auxiliary polyhedron, offsets, chamfers, boundary curves and
  ribbons; one patch alone, with its domain.
- **Lets you edit** the vertices of the cage (*Show > Edit vertices*).
- **Runs the construction as a Scheme program** that you can change while the
  applet runs — an editor and a console under *Scheme* — as the original
  does: [docs/scheme.md](docs/scheme.md).
- **Exports** the surface (OBJ, STL), the ribbons of a patch (`.mgbs`, for
  libcdgbs), offsets, chamfers and control nets (OBJ), and pictures.
- **Is scriptable** from JavaScript, Python and Julia, and **embeds** in any
  web page: [docs/scripting.md](docs/scripting.md),
  [docs/embedding.md](docs/embedding.md).

| Key | Action | Key | Action |
|---|---|---|---|
| `R` | reload: run the script again, recompute | `C` | cage: none / net / polyhedron / both |
| `P` | plain shading | `A` | auxiliary polyhedron |
| `M` / `G` | mean / Gauss curvature map | `V` | offset polygons |
| `I` / `E` | isophotes / environment map | `F` | chamfers: none / net / surface |
| `L` | slicing map (`*`: along the view) | `D` | boundaries: none / control polygon / curve |
| `+` `-` | slicing density, or transparency | `B` | ribbons: none / net / surface |
| `T` | transparent surface | `K` | lines of the script (`misc-lines`) |
| `S` / `W` | solid / wireframe | `X` `Y` `Z` | look along an axis (Shift: reversed) |
| `O` | orthographic projection | `H` | white background |
| `Ctrl+O` | open a file | `?` | help |
| `U` | method: patches / Catmull–Clark / Doo–Sabin | | |

**Mouse:** drag rotates, right-drag pans, the wheel zooms; a double-click on a
slider lets you type its value.

## Building

```sh
git clone https://github.com/VaitkusM/applet-polyhedral && cd applet-polyhedral
git submodule update --init            # not --recursive: the libraries' own submodules are not needed

# Desktop (CMake >= 3.24, Ninja, a C++20 compiler; on Linux also
# xorg-dev libgl1-mesa-dev libwayland-dev libxkbcommon-dev)
cmake --preset native && cmake --build --preset native && ctest --preset native
./build/native/applet-polyhedral                    # or: ... data/models/torus.obj

# Browser
extern/applet-framework/tools/setup-emsdk.sh        # once: installs the pinned Emscripten SDK into ~/emsdk
source extern/applet-framework/tools/env.sh         # in every new shell
cmake --preset web && cmake --build --preset web && ctest --preset web
python3 -m http.server -d build/web/dist/applet-polyhedral 8000     # http://localhost:8000
```

Everything else is fetched by CMake or is a submodule under `extern/`. A build
from scratch takes a few minutes; later ones are incremental. To look at the
result without a person in front of the screen:

```sh
./build/native/applet-polyhedral --screenshot=shot.png --model=bogre.obj
(cd extern/applet-framework/tools && npm install)   # once
node extern/applet-framework/tools/drive.mjs build/web/dist/applet-polyhedral --script tools/smoke.js
```

### The command-line tool

`polycli` does what the original's `run.scm`, `mgbs2obj` and `obj2stl.awk`
did together — a cage in, ribbons and meshes out:

```sh
./build/native/polycore/polycli data/models/trebol.obj --stl trebol.stl
./build/native/polycore/polycli data/models/bogre.obj --fullness 0.5 --mgbs patch- --offsets offsets.obj
./build/native/polycore/polycli data/models/teaser.obj --subdivide catmull-clark --level 4 --obj teaser-cc.obj
./build/native/polycore/polycli --help
```

(`tools/flip-orientation.awk` and `tools/scale-obj.awk` are the original's
helpers for cages that are inside out or of an unsuitable size.)

## Publishing

The repository publishes itself on GitHub Pages with the framework's reusable
workflow ([.github/workflows/pages.yml](.github/workflows/pages.yml)): set
the repository's Pages source to "GitHub Actions" (Settings → Pages, or
`gh api -X POST repos/VaitkusM/applet-polyhedral/pages -f build_type=workflow`).
Every push to `main` then runs the tests on the desktop and in WebAssembly,
starts the page in a headless browser, and publishes it at
`https://vaitkusm.github.io/applet-polyhedral/`, with `embed-demo.html` beside it.
Any other static web server works as well: copy
`build/web/dist/applet-polyhedral/`.

## How it is organised

| Path | What |
|---|---|
| `data/scheme/molihua.scm` | **the construction**: the original's Scheme program (its header lists the few changes) |
| `data/models/` | the sample cages of the original |
| `polycore/` | everything without graphics, as a library with unit tests: `poly::Scheme` (the embedded s7 interpreter), `poly::Designer` (runs the construction, reads its results), the patches (libcdgbs), triangulated faces, the file formats; `polycli` |
| `src/` | the applet: scene, interface, Scheme window, script commands (`src/polyhedral.hh` is the map) |
| `web/` | the embedding demo page |
| `tools/` | the browser smoke test, the reference generator for the tests, the original's awk helpers |
| `cmake/ThirdParty.cmake` | how the libraries under `extern/` are built |
| `docs/` | [method](docs/method.md) · [Scheme](docs/scheme.md) · [scripting](docs/scripting.md) · [embedding](docs/embedding.md) · [porting notes](docs/porting.md) |
| [AGENTS.md](AGENTS.md) | orientation for coding agents |

The tests compare the construction with the original on every sample: 457
cases computed by the original `molihua.scm` under Guile
([tools/reference/](tools/reference/README.md)).

## Differences from the original

The applet computes what molihua computes — [docs/porting.md](docs/porting.md)
has the details, including what was checked and how. What is different on
purpose:

- One program for the browser and the desktop, no Qt; the construction runs in
  the built-in s7 interpreter (the original: Guile by default).
- The blend types *Cubic*, *Cubic - simple* and *Cubic - no alpha*, which fail
  in the current original with an arity error, work.
- A model that the construction fails on shows its cage and the message
  (the original: "Could not open file"); patches whose ribbons are not finite
  are left out and listed.
- Patches are evaluated a few per frame and cached per face.
- New: the Catmull–Clark and Doo–Sabin subdivision surfaces of the cage, for
  comparison (the paper's Fig. 19 was made with other tools).
- New: editing the vertices of the cage, the Scheme editor and console, STL
  export and the other exports of `run.scm` from the menu, the Gauss map
  range and curvature options of the framework, script commands, embedding.
- Isophotes are computed in the shader instead of read from a texture; the
  curvature colour scale is always the automatic one of the framework unless
  a range is set by hand (*Surface > Range*).
- libcdgbs is there twice: the current version (the default), and the one of
  January 2026 that the original was written against, which reproduces its
  surfaces to the bit. *Patches > libcdgbs > Version* switches; the porting
  notes say what differs (faces with concave corners or holes, by a few
  thousandths of their size).

## Licence

MIT for the applet's own code, see [LICENSE](LICENSE); the components it is
built from, and the restriction that Triangle puts on the whole, are listed in
[LICENSES/](LICENSES/README.md).
