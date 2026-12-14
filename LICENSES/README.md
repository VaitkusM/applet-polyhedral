# Third-party components

applet-polyhedral's own code is under the MIT licence ([../LICENSE](../LICENSE)).
It is built from, and its binaries contain, the components below.

> **Triangle restricts the whole applet.**  Triangle is *not* free software: it
> is free for private, research and institutional use, and may not be
> distributed as part of a commercial system without an arrangement with its
> author.  Since the patches cannot be meshed without it, this applies to
> every build and deployment of applet-polyhedral.

| Component | Used for | Licence | Notice |
|---|---|---|---|
| [molihua](https://github.com/salvipeter/molihua) | the construction (`data/scheme/molihua.scm`), the sample cages (`data/models`), the design of the viewer | used with the permission of its author (the repository has no LICENSE file at its top level; its viewer is MIT) | [molihua.txt](molihua.txt) |
| [applet-framework](https://github.com/VaitkusM/applet-framework) | application, rendering, geometry kernel | MIT | [applet-framework.txt](applet-framework.txt); the components it brings into the build (Dear ImGui, nlohmann/json, stb, its environment map, the Emscripten run-time library and emscripten-glfw in the browser, GLFW and glad on the desktop): [framework-components.txt](framework-components.txt) |
| [s7](https://ccrma.stanford.edu/software/s7/) | the Scheme interpreter that runs the construction | 0-clause BSD | [s7.txt](s7.txt) |
| [libcdgbs](https://github.com/VaitkusM/libcdgbs), in two versions (`extern/libcdgbs`, `extern/libcdgbs-reference`) | the multi-sided (GBS) patches over curved domains | "MIT" according to its README; **the repository has no LICENSE file** | [libcdgbs.txt](libcdgbs.txt) |
| [libgeom](https://github.com/salvipeter/libgeom) | vectors and B-splines of libcdgbs | MIT | [libgeom.txt](libgeom.txt) |
| [OpenMesh](https://www.graphics.rwth-aachen.de/software/openmesh/) | mesh data structure of libcdgbs | BSD 3-Clause | [OpenMesh.txt](OpenMesh.txt) |
| [Eigen](https://eigen.tuxfamily.org) 3.4.1 | linear algebra | MPL 2.0 (built with `EIGEN_MPL2_ONLY`) | [Eigen.txt](Eigen.txt) |
| [Triangle](https://www.cs.cmu.edu/~quake/triangle.html), in [libigl's C++ port](https://github.com/libigl/triangle) | meshing of the patch domains and of the cage's faces | Shewchuk's licence: **non-commercial use only**, notice must be kept | [Triangle.txt](Triangle.txt) |

The build puts all of these notices into one file, `licenses.txt`, which is
published beside the applet's page; the applet's *About* window says so.
