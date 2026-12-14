# Data shipped with the applet

| Path | What |
|---|---|
| `scheme/molihua.scm` | The construction: the Scheme program of [molihua](https://github.com/salvipeter/molihua) (commit `fa37f55`), with the changes listed in its header. On the desktop the applet reads it from here — edit it and press `R`. |
| `models/*.obj` | The sample cages of molihua, unchanged: Wavefront OBJ, with `#h N` after a face that has `N` holes. Many names are Hungarian (`bogre` mug, `kanna` jug, `csillag` star, `haziko` little house, `fogo` handle, `…_osztott` split); the `catmark_…` and `loop_…` ones are subdivision test meshes. A few are there because they are hard: `catmark_rook_closed` and `cube-split` fail in part, in the original as here. |

The directory is packaged into the browser build as it is; a cage added to
`models/` appears under *File > Samples* after the next configure.
