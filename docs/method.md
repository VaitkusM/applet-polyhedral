# The method

The applet implements

> P. Salvi, J. Szörfi, M. Vaitkus, T. Várady: *Topology-preserving polyhedral
> design using ribbon-based multi-sided patches.* Computer-Aided Design 199
> (2026) 104110. [doi:10.1016/j.cad.2026.104110](https://doi.org/10.1016/j.cad.2026.104110)

which develops J. Szörfi, T. Várady: *Polyhedral design with concave and
multi-connected faces* (Tenth Hungarian Conference on Computer Graphics and
Geometry, Budapest, 2022). This page says what the construction does, in the
words of the paper, and where each step is in the code. The papers themselves
are not part of the repository.

## In one paragraph

The input is a closed polyhedron, the **cage** (the paper: *control
polyhedron*): planar faces that may be concave and may have holes. The output
is a smooth surface with *the same topology as the cage*: **one multi-sided
patch per face**, joined to its neighbours with tangent-plane (G1) continuity.
There are three steps: (i) an **auxiliary polyhedron** is computed by cutting
off (chamfering) the edges and the vertices of the cage; (ii) a network of
boundary curves is laid on it, with cross-derivative data along every curve —
together a **ribbon** per side of every face; (iii) the ribbons of each face
are interpolated by a **Generalized B-spline (GBS) patch** over a curved
domain.

Steps (i) and (ii) are a Scheme program, `data/scheme/molihua.scm`, run by the
interpreter built into the applet ([scheme.md](scheme.md)). Step (iii) is the
C++ library [libcdgbs](https://github.com/VaitkusM/libcdgbs).

## Step by step

| Step | Paper | Scheme (`data/scheme/molihua.scm`) | Parameters |
|---|---|---|---|
| Which faces meet at a vertex, in cyclic order | – | `update-topology` | |
| **Offset polygon** of every face: each edge is moved inwards, parallel to itself, by `fullness` × the *maximal offset distance* — half the distance of the closest vertex in that direction, with the polygon limited to the wedge between the two adjacent edges. A concave corner gets two offset vertices | Sec. 5.1, Fig. 4 | `offset-face`, `offset-line`, `create-offset-polygon`, `generate-offsets` | **Fullness** (`fullness`, 0.7). Alternatives of Sec. 8.3: **Edge-based offsets** (`edge-based-offsets?`: one distance per edge, the smaller of its two faces' — `take-edge-min-offsets!`); `fix-offset` (a constant distance) |
| **Chamfers** (the paper: *vertex facets*): the polygon of the offset vertices around a cage vertex. With the offset faces and one quadrilateral per edge they form the auxiliary polyhedron | Sec. 4, 5 | `chamfer`, `auxiliary-polyhedron` | |
| **Correction of tilted chamfers**: a three-sided chamfer may lean away from its corner; then the offsets of the face it leans over are enlarged (never beyond 90 % of the maximum), and those on the other two faces reduced | Sec. 5.2, Fig. 5 | `shrink-chamfer!`, `set-offset-line-by-vertex!` | **Shrink inwards**, **Shrink outwards** (`shrink-inwards?`, `shrink-outwards?`: the two halves, both on) |
| **Preliminary ribbons**: per side of a face a 4 × 2 control grid — a cubic Bézier curve from chamfer centroid to chamfer centroid, and a second row from the chamfers' vertices and edge midpoints. At three-sided chamfers the tangents are scaled by 4/3 (the middle of the curve then lies on the auxiliary polyhedron) | Sec. 6.1, Figs. 7–9 | `generate-ribbon-old` (`generate-ribbon-new` is an experiment) | **Tangent scaling** (`tangent-scale`, 4/3) |
| **G1 between adjacent ribbons**: the outermost cross-derivative control vectors of the two ribbons at an edge are made symmetric, `q'01 = q00 + σ (q01 − q̂01)`, with σ = 1/2, and 4/5 at three-sided chamfers | Sec. 6.1, Eq. (1) | `fix-continuity` → `direction-blend-magic` | **Direction blend** = *Magic* (`direction-blend-type`); `magic-constant` (4/5) |
| **B-spline sides**: at a concave corner consecutive ribbons join C1 and are merged into one B-spline ribbon; the sides of a hole become one closed, periodic ribbon | Sec. 6.2, Fig. 10 | – (libcdgbs) | **B-spline concave edges**, **C1 ribbon merge**, **C1 ribbon inner merge** |
| **GBS patch** per face over a curved domain, with holes placed in the domain | Sec. 7, Eqs. (2)–(5); Appendix | – (libcdgbs, called from `polycore/src/cdgbs_patch.inc`) | the **Patches** section of the sidebar; **Loop scaling factor** for the holes |

The other fourteen *direction blends* (`none`, the `cubic…`, `quartic…` and
`quintic…` families) are experiments of the original program that the paper
does not describe; `none` leaves the preliminary ribbons as they are (no G1),
`cubic-tomi-simple` is Eq. (1) with σ = 1/2 everywhere, the quartic and
quintic ones raise the degree of the ribbons to 4 and 5. *Midvector scaling*
and *Cubic cross-degree* belong to them and have no effect on *Magic*. The
experimental variables at the top of the script (`fix-offset`, `sharp-edges`,
`new-tangent-setting?`, `scale-hole-ribbons?`, …) can be set from the Scheme
console.

## Where code and paper differ

Known differences between `molihua.scm` and the text of the paper — they are
those of the original program, kept as they are:

- **Aggregation of the chamfer corrections.** The paper aggregates the
  corrections of all vertices (maximum of the enlargements, minimum of the
  reductions). The script corrects vertex by vertex and overwrites: the last
  correction of an offset line wins. (The original's to-do list has "shrink
  chamfers bugfix".)
- **Planarity of the chamfers.** The paper replaces non-planar chamfers by
  their projection to a best-fit plane; the script does not, and takes the
  mean of a chamfer's vertices as its centroid.
- **Only three-sided chamfers without concave corners are corrected**, and
  only if the three faces are pairwise non-parallel.
- **σ and the 4/3 scaling depend on the number of vertices of the chamfer**,
  not on the valence of the cage vertex; the two differ at a three-valent
  vertex with a concave corner (four chamfer vertices).
- **Tolerances are absolute** (1e-5, 1e-3, …), so very small or very large
  models behave differently; `tools/scale-obj.awk` rescales a cage.

## Limits

From the original's to-do list and its behaviour: vertices of valence other
than 3 are handled but not corrected; open surfaces are not supported (every
edge needs two faces); faces are expected to be planar (slightly warped ones
work); a few sample cages are there because they fail, in the original as
here — `catmark_rook_closed.obj` ("cannot find offset"), `cube-split.obj`
(coplanar faces at a vertex: some ribbons are not finite, and their patches
are left out).

## Comparison with subdivision

Section 8.4 of the paper compares the patches with the Doo–Sabin and the
Catmull–Clark surfaces of the same cages (Fig. 19). The applet shows them in
place of the patches (*Method* in the sidebar, or `U`), with the same shading
and curvature maps; `polycore/include/poly/subdivide.hh` is the code.

Both schemes work with the centroids of the faces, which for a concave face
or a face with holes may lie outside the face, so such faces are first divided
by artificial edges (Section 3 and Fig. 2 of the paper). Two of the ways
discussed there are implemented, both between the vertices the face already
has, so that the neighbouring faces stay as they are:

- **Triangles** (Fig. 2a): the constrained Delaunay triangulation of the face.
  Many narrow triangles and vertices of high valence.
- **Convex polygons** (Fig. 2b, the default): those triangles, merged across
  their common edges as long as the union is convex. The pair whose union has
  the smallest angles where it is joined is merged first, so that parts with a
  corner near 180° come last. The result is convex, not optimal — as the
  paper says, an optimal division is a hard problem, and different divisions
  give different surfaces. Switching between the two shows how much.

The division by perpendiculars or shortest paths of Fig. 2c adds vertices on
the edges, which divides the neighbouring faces in turn; it is not
implemented. Convex faces are never divided. The artificial edges are drawn in
red with the cage net; *Level* 0 shows the divided cage itself.

The rules are the classical ones: Catmull–Clark with face points at the
centroids, edge points at the mean of the two ends and the two face points,
and vertex points (Q + 2R + (n − 3)S) / n; Doo–Sabin with the weights
(n + 5) / 4n and (3 + 2 cos(2πk / n)) / 4n of the original paper. What is
shown is the mesh after the chosen number of steps (at most six, and at most
400 000 faces), not the limit surface; its normals and curvatures are
estimated on the mesh, as for the patches. In one patch mode the part of the
surface that descends from the selected face is shown — for Doo–Sabin without
the faces that come from the edges and vertices of the cage. Subdivision needs
only the cage, so it also works for cages the construction fails on.
