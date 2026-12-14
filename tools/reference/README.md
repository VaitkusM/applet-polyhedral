# Reference results

`polycore/tests/reference.txt` holds what the **original** program computes —
[molihua](https://github.com/salvipeter/molihua)'s `molihua.scm` at commit
`fa37f55`, run by Guile, the interpreter it was developed with — for every
model in `data/models` and a set of parameter variants (`cases.txt`). The unit
test `polycore/tests/test_reference.cc` runs the same cases through polycore
(the adapted script in `data/scheme`, run by s7) and compares.

A line of the file is one model in one case, reduced to checksums: numbers of
vertices, offset vertices and ribbon control points, how many coordinates are
not finite, weighted sums of the offset vertices and of the ribbon control
points, and a hash of all index lists. `guile-reference.scm` explains them.
The sums are compared with a relative tolerance of 1e-9; the two interpreters
agree to about 1e-13.

The reference is generated with the one repair the applet makes to the script
applied (the cubic blend accepting a third argument, see the header of
`data/scheme/molihua.scm`); without it the original fails for three of the
fifteen blend types.

To regenerate (needs [Guile](https://www.gnu.org/software/guile/) 3 and a
checkout of molihua):

```sh
cd tools/reference
for model in ../../data/models/*.obj; do
  guile --no-auto-compile guile-reference.scm /path/to/molihua/molihua.scm \
        ../../data/models cases.txt "$(basename "$model" .obj)" 2> /dev/null
done > ../../polycore/tests/reference.txt
```

It takes about two minutes. A change of the file should be explainable: by a
new model, a new case, or a deliberate change of the construction.
