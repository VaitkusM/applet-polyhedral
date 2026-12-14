# Scheme in the applet

The original program, [molihua](https://github.com/salvipeter/molihua), keeps
the construction in a Scheme file that its viewer loads again on every reload:
change the file while the program runs, press `R`, and see what the variant
does. This page says how the applet keeps that way of working — in the
browser too — and why it does it the way it does.

## Using it

**Scheme** in the menu bar opens a window with two tabs.

- **Script** is the construction itself, `molihua.scm`, in an editor. Change
  something — a constant, a formula, a whole procedure — and press **Run**
  (or Ctrl+Enter in the text): the text is evaluated and the model is
  recomputed with it. *Revert* brings back the script the applet came with,
  *Save* hands you the text as a file, *Open...* reads one into the editor.
  A message of the interpreter appears in red in the sidebar and in full in
  the Console.
- **Console** evaluates one expression at a time in the interpreter that
  holds the model, and recomputes the model afterwards:

  ```scheme
  (set! magic-constant 0.9)          ; the 4/5 of the paper's Eq. (1)
  (set! sharp-edges '(((0 . 0) . 1)))  ; with Edge-based offsets on
  (vector-length faces)
  (chamfer 0)
  (set! fullness 0.5)                ; the sliders follow
  ```

  Changes made here stay until the script is run again (which redefines
  everything the script defines).

On the **desktop** the script is also a file, `data/scheme/molihua.scm` of the
source tree: edit it in your own editor and press `R` in the applet, exactly
as with the original. (`R` takes the file if it has changed on disk;
otherwise it runs again the script that is running — not the text of the
editor, which only **Run** evaluates.)

To add what a variant should show, use `misc-lines`: a list of segments
`(point . point)` that *Show > Lines of the script* (K) draws.

### What the script must provide

The applet sets the shape parameters as global variables (`fullness`,
`edge-based-offsets?`, `shrink-inwards?`, `shrink-outwards?`, `tangent-scale`,
`midvector-scale`, `direction-blend-type`, `cubic-cross-degree?`,
`only-one-patch`) and calls and reads, by name:

| | |
|---|---|
| `(read-obj-string text)` | → `(vertices faces)` |
| `(set-model! model)`, `(update-model)` | compute everything |
| `vertices`, `faces`, `offset-vertices`, `offset-faces`, `ribbons`, `misc-lines` | the results, in the form the comments at the top of the script describe |
| `(chamfer i)`, `(auxiliary-polyhedron)`, `(range a b)` | chamfers and the auxiliary polyhedron |
| `(show-offsets)`, `(show-chamfers)`, `(show-controls)`, `(show-patch-mgbs patch)` | the exported files |

Whatever a variant computes, its results must keep these shapes; the applet
checks them and reports what does not fit instead of crashing.

### Limits

- The interpreter runs on the main thread. Code that takes long freezes the
  applet meanwhile. A time limit (30 s) stops most code that does not end —
  everything that passes through a body of several expressions; a loop whose
  body is a single expression is not stopped. In the browser, reload the page.
- A script that arrives from outside — a dropped `.scm` file, `?file=x.scm`
  in the address, the `file.load` command — is put into the editor and **not
  run**: running code is the decision of the person in front of the applet.
  For the same reason there is no script command that evaluates Scheme
  ([scripting.md](scripting.md)).
- The interpreter has no access to the system: no shell commands, no
  environment, no loading of compiled code. Files exist for it only on the
  desktop (in the browser, in the page's memory).

## The interpreter

[s7](https://ccrma.stanford.edu/software/s7/), one of the three interpreters
the original supports (with Guile and Chibi): a single C file without
dependencies that compiles to WebAssembly as it is. `polycore`'s
`poly::Scheme` wraps it (`polycore/include/poly/scheme.hh`).

s7 is not Guile, the interpreter the construction was developed with, and the
construction is sensitive to the difference in four places. They are
corrected so that the applet computes what the original computes
(`polycore/src/scheme_prelude.hh`, `scheme.cc`; the tests compare against
Guile on every sample, see [porting.md](porting.md)):

| | s7 as it is | in the applet (as R7RS and Guile) |
|---|---|---|
| `(/ x 0.0)` | an error | `+inf.0`, `-inf.0` or `+nan.0` |
| `(min 1 2.0)`, `(max …)` | `1` (exact) | `1.0` (inexact) |
| `(equal? +nan.0 +nan.0)`, `(equal? 0.0 -0.0)` | `#f`, `#t` | `#t`, `#f` |
| arithmetic | fused multiply-add where the CPU has it | plain IEEE (`-ffp-contract=off`), the same on every platform |

Of R7RS the interpreter has what s7 has, plus `vector-map`,
`vector-for-each`, `string-map`, `string-for-each`, `exact`, `inexact`,
`square`, `exact-integer?`, `finite?`, the `floor-` / `truncate-` divisions,
`list-copy`, `eof-object`, `with-exception-handler`, `raise`, the
`error-object` accessors, and an `import` that does nothing. Integers are 64
bits wide and exact fractions are pairs of them (no bignums): exact
arithmetic that overflows continues in floating point.

## Why Scheme, and why this way

The task was to keep "fast experimentation with code variants while the app
is running". Two ways were considered.

**1. The framework's own scripting** — commands, called from JavaScript,
Python (Pyodide in the browser) or Julia. It drives an applet from outside:
set this, get that. It cannot change *how* the applet computes; for that the
construction itself would have to live in the scripting language. That means
rewriting 1500 lines of Scheme in Python and proving the rewrite equal to the
reference implementation, after which the two would drift apart with every
experiment made in the original; in the browser it needs a 9 MB download of
Pyodide before anything is computed; and on the desktop there is no Python
console at all. The framework's rules also exclude the shortcut of a command
that evaluates code ("No command evaluates code … and none must be added").
So the command interface is the right tool for what it was made for — the
applet has commands for all its parameters and results
([scripting.md](scripting.md)), and a variant of the construction *can* be
tried from Python by computing ribbons there — but not for this.

**2. A Scheme interpreter in the applet.** The reference implementation runs
unchanged (its header lists the few lines that differ), so the applet
computes what the original computes, and an experiment written for one runs
in the other. s7 is one C file in a WebAssembly module of 4.5 MB in all, and
adds nothing noticeable to the start-up time.

The second was chosen, for this applet only: the interpreter is part of
`polycore`, the editor and console are part of the applet, and the framework
is untouched. Should other applets want a Scheme console, `poly::Scheme`
(two files without dependencies on the rest of polycore) and
`Polyhedral::schemeWindow()` are what would move into the framework.
