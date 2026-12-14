# Embedding the applet in a web page

A browser build is a directory of static files
(`build/web/dist/applet-polyhedral/`); GitHub Pages publishes it at
`https://vaitkusm.github.io/applet-polyhedral/` (see the [README](../README.md)).
Any page can show it in an `<iframe>`. The framework's
[embedding guide](https://github.com/VaitkusM/applet-framework/blob/main/docs/embedding.md)
has all the details; this is the short version for this applet, and
[`web/embed-demo.html`](../web/embed-demo.html) — published beside the applet
as `embed-demo.html` — is a complete page to copy from.

## A live figure

```html
<iframe src="https://vaitkusm.github.io/applet-polyhedral/?embed&model=trebol.obj"
        style="width: 100%; aspect-ratio: 16 / 10; border: 0"
        allow="fullscreen" loading="lazy" title="Polyhedral design"></iframe>
```

| In the address | |
|---|---|
| `?embed` | guest mode: the sidebar starts closed, and the wheel scrolls the host page until the applet is clicked |
| `model=NAME.obj` | start with that sample (the names: *File > Samples*, or the command `model.sample`) |
| `file=URL` | start with a cage from that address instead (the server must allow cross-origin requests; GitHub Pages does) |

## Many figures on one page

Load the applets when they are clicked, behind a picture:

```html
<script type="module" src="https://vaitkusm.github.io/applet-polyhedral/embed.js"></script>

<div class="af-applet"
     data-src="https://vaitkusm.github.io/applet-polyhedral/?embed&model=bogre.obj"
     data-poster="mug.png"
     style="width: 100%; aspect-ratio: 16 / 10"></div>
```

A poster is a screenshot of the applet in the state the figure starts in:

```sh
node extern/applet-framework/tools/drive.mjs build/web/dist/applet-polyhedral \
     --query "?embed&model=bogre.obj" --size 800x500 --out mug.png
```

## Figures the page controls

Every embedded applet takes the commands of [scripting.md](scripting.md)
from the page around it — to show a particular state, or to connect it to the
page's own controls:

```html
<div class="af-applet" id="figure" data-src="https://vaitkusm.github.io/applet-polyhedral/?embed" data-autoload></div>
<input id="fullness" type="range" min="0.2" max="0.9" step="0.05" value="0.7">

<script type="module">
  const figure = document.getElementById('figure');
  // Shown as the paper's Fig. 7: the ribbons, without the cage.
  await figure.afApplet.call('display.set', { ribbons: 'net', cage: 'none' });
  document.getElementById('fullness').onchange = (event) =>
    figure.afApplet.call('design.set', { fullness: Number(event.target.value) });
</script>
```

`afApplet.call(name, args)` returns a promise of `{ result, arrays }`; it
loads the applet first if it is still a poster.
