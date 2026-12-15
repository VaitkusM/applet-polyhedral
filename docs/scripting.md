# Scripting

The applet can be driven from JavaScript, Python and Julia through
**commands**, as every applet of the framework; its
[scripting guide](https://github.com/VaitkusM/applet-framework/blob/main/docs/scripting.md)
explains how commands are called from each language, and lists the built-in
ones (`style.set`, `camera.set`, `screenshot`, `file.load`, …). This page is
about the commands this applet adds. Each describes itself:
`app.help("design.set")` in Python, `af.help('design.set')` in JavaScript.

(The *construction* is changed in another way — in Scheme, in the applet's
own editor: [scheme.md](scheme.md).)

## Try it

Add `?python` to the address of the applet's page; in the console that
appears, `app` is the applet:

```python
app.call("model.sample", {"name": "trebol.obj"})
app.call("design.set", {"fullness": 0.5})
app.call("display.set", {"ribbons": "net", "cage": "none"})
app.style(shading="field", field="mean")

# The ribbons of face 1 as numpy arrays, and the surface as a mesh.
result, arrays = app.call("ribbons.get", {"face": 1}, return_arrays=True)
arrays["boundary"]                       # (N, 3): the boundary curves' control points
result, mesh = app.call("surface.get", return_arrays=True)
mesh["points"], mesh["triangles"]

# A sweep of the fullness, one picture each.
for fullness in (0.3, 0.5, 0.7, 0.9):
    app.call("design.set", {"fullness": fullness})
    open(f"fullness-{fullness}.png", "wb").write(app.screenshot())
```

The same from JavaScript, in the developer console of the page:

```js
af.call('design.set', { fullness: 0.5, blend: 'magic' }).result;
const stl = af.call('export', { what: 'stl' }).result;      // { name, text }
```

## The commands

Faces and patches are counted **from 1**, as in the interface; vertices and
the indices inside arrays from 0, as everywhere in the framework. A command
that cannot do what it is asked changes nothing and reports why. The
commands of this applet that change the model return when all patches have
been evaluated; the built-in `file.load` returns at once, and the commands
that read results wait for them.

| Command | Arguments | Result |
|---|---|---|
| `design.get` | | the model's name and size, `complete`, `error`, `patchErrors`, `surfaceError`, and every parameter of `design.set` |
| `design.set` | any of the shape parameters `fullness`, `tangentScale`, `midvectorScale`, `blend`, `edgeBasedOffsets`, `shrinkInwards`, `shrinkOutwards`, `cubicCrossDegree` and of the patch options `resolution`, `concaveBSpline`, `reparameterization`, `restricted`, `c1Merge`, `c1InnerMerge`, `crossReparameterization`, `automaticLoopScale`, `loopScale`, `biharmonic`, `libcdgbs` (`"current"` or `"reference"`), `baseRefinedWeights`, and of the surface shown: `surface` (`"patches"`, `"catmull-clark"` or `"doo-sabin"`), `subdivisionLevel`, `faceSplit` (`"convex"` or `"triangles"`) | as `design.get` |
| `display.set` | any of `cage`, `auxiliary`, `offsets`, `chamfers`, `boundaries`, `ribbons`, `ribbonExtent`, `ribbonAlong`, `ribbonAcross`, `miscLines`, `patch`, `onePatch`, `transparent`, `transparency`, `whiteBackground`, `domain` | all of them (call it without arguments to read them) |
| `model.sample` | `name?` | loads that sample; `samples`: the names of all |
| `model.get` | | `faces` (loops of vertex numbers); array `vertices` |
| `model.moveVertex` | `index`, `position` | |
| `ribbons.get` | `face` | `sides` (loop, side, degree, first row); arrays `boundary`, `inner` |
| `surface.get` | `face?` | the surface that is shown — patches or subdivision —: arrays `points`, `triangles`, and `faces` (the face of every triangle) or, for one face of the patches, `domain` |
| `export` | `what` (`"obj"`, `"stl"`, `"mgbs"`, `"offsets"`, `"chamfers"`, `"controls"`), `face?` | `name`, `text` |
| `script.get` | | `text`, `shipped`, `running` |
| `script.reset` | | back to the script the applet came with |
| `recent` | `open?`, `clear?` | `files` |

A cage is loaded with the built-in `file.load` (`name` ending in `.obj`, the
bytes as `data`). A `.scm` file sent the same way is put into the Scheme
editor and not run.

### No command evaluates Scheme

The framework's rule is that commands only set and get: a page that embeds
an applet, or a link to it, must not be able to run code in it. The Scheme
script is therefore changed only in the applet's own Scheme window.
`script.get` reads it, `script.reset` restores the shipped one.

## Testing

`tools/smoke.js` calls the commands above, with good and with bad arguments,
in a browser build:

```sh
node extern/applet-framework/tools/drive.mjs build/web/dist/applet-polyhedral --script tools/smoke.js
```

The framework's own client tests check the layout of the commands'
descriptions (`AF_DIST=build/web/dist/applet-polyhedral python -m pytest
extern/applet-framework/script/python`).
