// smoke.js — the applet's commands, exercised in a browser.  Run it against a
// browser build with the framework's driver:
//
//   node extern/applet-framework/tools/drive.mjs build/web/dist/applet-polyhedral --script tools/smoke.js
//
// It throws (and the driver fails) at the first thing that is not as expected.
const check = (condition, what) => { if (!condition) throw new Error('smoke test: ' + what); };
const call = (name, args) => af.call(name, args).result;
const fails = (name, args) => { try { af.call(name, args); } catch (error) { return true; } return false; };

// The model the applet starts with, complete.
let design = call('design.get');
check(design.model === 'teaser.obj' && design.complete && design.error === '', 'the start-up model is complete');
check(design.fullness === 0.7 && design.blend === 'magic' && design.resolution === 100, 'default parameters');
check(design.patchErrors.length === 0, 'all patches of the start-up model are evaluated');

// Samples.
const samples = call('model.sample').samples;
check(samples.length > 80 && samples.includes('torus.obj'), 'the samples are listed');
call('model.sample', { name: 'cube.obj' });
check(call('design.get').faces === 6, 'a sample is loaded');
check(fails('model.sample', { name: 'no-such.obj' }), 'an unknown sample is refused');

// The cage, the ribbons, the surface.
const model = af.call('model.get');
check(model.arrays.vertices.shape[0] === 8 && model.result.faces.length === 6, 'model.get');
const ribbons = af.call('ribbons.get', { face: 1 });
check(ribbons.result.sides.length === 4 && ribbons.arrays.boundary.shape[0] === 16, 'ribbons.get');
check(fails('ribbons.get', { face: 7 }), 'a face that does not exist is refused');
const surface = af.call('surface.get');
check(surface.arrays.triangles.shape[0] > 1000, 'surface.get');
check(surface.arrays.faces.length === surface.arrays.triangles.shape[0], 'one face per triangle');
const patch = af.call('surface.get', { face: 2 });
check(patch.arrays.domain.shape[0] === patch.arrays.points.shape[0], 'a patch comes with its domain');

// Parameters: applied, validated, all or nothing.
design = call('design.set', { fullness: 0.5, blend: 'cubic-tomi-simple', resolution: 40 });
check(design.fullness === 0.5 && design.blend === 'cubic-tomi-simple' && design.complete, 'design.set');
const coarse = af.call('surface.get').arrays.triangles.shape[0];
check(coarse < surface.arrays.triangles.shape[0], 'a lower resolution gives fewer triangles');
check(fails('design.set', { fullness: 0.6, blend: 'no-such-blend' }), 'an unknown blend is refused');
check(fails('design.set', { fullness: 2 }), 'a fullness out of range is refused');
check(fails('design.set', { fulness: 0.6 }), 'a misspelt option is refused');
check(call('design.get').fullness === 0.5, 'a refused call changes nothing');
design = call('design.set', { blend: 'quintic', biharmonic: true });
check(af.call('ribbons.get', { face: 1 }).result.sides[0].degree === 5, 'quintic ribbons');
check(design.patchErrors.length === 0, 'biharmonic surfaces');
call('design.set', { fullness: 0.7, blend: 'magic', resolution: 100, biharmonic: false });

// The two versions of libcdgbs: the same patch on a face without concave
// corners or holes, to the bit.
const current = af.call('surface.get', { face: 1 }).arrays.points;
design = call('design.set', { libcdgbs: 'reference' });
check(design.libcdgbs === 'reference' && design.patchErrors.length === 0, 'the reference libcdgbs evaluates');
const reference = af.call('surface.get', { face: 1 }).arrays.points;
check(reference.length === current.length && reference.every((x, i) => x === current[i]), 'both libraries agree on a cube');
check(fails('design.set', { libcdgbs: 'older' }), 'an unknown library is refused');
call('design.set', { libcdgbs: 'current' });

// Subdivision surfaces of the cage, in place of the patches.
design = call('design.set', { surface: 'catmull-clark', subdivisionLevel: 2 });
check(design.surface === 'catmull-clark' && design.subdivisionLevel === 2 && design.surfaceError === '', 'Catmull-Clark');
let subdivision = af.call('surface.get');
check(subdivision.arrays.triangles.shape[0] === 6 * 16 * 2 && subdivision.arrays.points.shape[0] === 98, 'two steps on a cube');
check(af.call('surface.get', { face: 1 }).arrays.triangles.shape[0] === 32, 'the part of one face');
check(af.call('surface.get', { face: 1 }).arrays.domain === undefined, 'a subdivision surface has no domain');
design = call('design.set', { surface: 'doo-sabin', subdivisionLevel: 1 });
subdivision = af.call('surface.get');
check(subdivision.arrays.points.shape[0] === 24 && subdivision.arrays.triangles.shape[0] === 6 * 2 + 12 * 2 + 8, 'Doo-Sabin');
check(Array.from(subdivision.arrays.faces).filter((face) => face === 0).length === 32, 'edge and vertex faces belong to no face');
check(call('export', { what: 'stl' }).text.split('facet normal').length - 1 === 44, 'the subdivision surface is exported');
check(fails('design.set', { surface: 'loop' }) && fails('design.set', { subdivisionLevel: 7 }) &&
      fails('design.set', { faceSplit: 'quads' }), 'unknown subdivision options are refused');
call('model.sample', { name: 'teaser.obj' });
const convex = af.call('surface.get').arrays.triangles.shape[0];
design = call('design.set', { faceSplit: 'triangles' });
check(design.faceSplit === 'triangles' && design.surfaceError === '', 'faces with holes are divided');
check(af.call('surface.get').arrays.triangles.shape[0] !== convex, 'the division of the faces matters');
design = call('design.set', { surface: 'patches', faceSplit: 'convex', subdivisionLevel: 3 });
check(design.surface === 'patches' && design.patchErrors.length === 0, 'back to the patches');
check(af.call('surface.get', { face: 1 }).arrays.domain !== undefined, 'the patches are evaluated again');
call('model.sample', { name: 'cube.obj' });

// Moving a vertex.
const before = af.call('ribbons.get', { face: 1 }).arrays.boundary[0];
call('model.moveVertex', { index: 0, position: [1.2, 1.1, -1.3] });
check(af.call('ribbons.get', { face: 1 }).arrays.boundary[0] !== before, 'moving a vertex changes the ribbons');
check(fails('model.moveVertex', { index: 99, position: [0, 0, 0] }), 'a vertex that does not exist is refused');

// Display.
let display = call('display.set', { ribbons: 'net', chamfers: 'surface', onePatch: true, patch: 3, domain: true });
check(display.ribbons === 'net' && display.onePatch && display.patch === 3, 'display.set');
check(fails('display.set', { cage: 'cubes' }), 'an unknown choice is refused');
check(fails('display.set', { patch: 7 }), 'a patch that does not exist is refused');
call('display.set', { ribbons: 'none', chamfers: 'none', onePatch: false, domain: false });

// Exports.
const stl = call('export', { what: 'stl' });
check(stl.name === 'cube.stl' && stl.text.startsWith('solid model'), 'STL export');
check(call('export', { what: 'obj', face: 1 }).text.startsWith('v '), 'OBJ export of one patch');
check(call('export', { what: 'mgbs', face: 1 }).text.startsWith('1\n4\n3 3 2 0\n'), 'MGBS export');
check(call('export', { what: 'offsets' }).text.includes('\nf '), 'offsets export');
check(fails('export', { what: 'mgbs' }), 'MGBS needs a face');

// A cage the construction fails on is shown with the reason; a file that is
// no cage is refused; a script is put into the editor, not run.
const bytes = (text) => new TextEncoder().encode(text);
af.call('file.load', { name: 'open.obj' }, { data: bytes('v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n') });
design = call('design.get');
check(design.model === 'open.obj' && !design.complete && design.error !== '', 'a failing cage reports its error');
check(fails('surface.get'), 'no surface without a design');
let refused = false;
try { af.call('file.load', { name: 'text.obj' }, { data: bytes('hello') }); } catch (error) { refused = true; }
check(refused && call('design.get').model === 'open.obj', 'a file that is no polyhedron is refused');
af.call('file.load', { name: 'variant.scm' }, { data: bytes('(define (update-model) (error "must not run"))') });
let script = call('script.get');
check(script.text.includes('must not run') && !script.running && !script.shipped, 'a script file goes to the editor');
call('model.sample', { name: 'torus.obj' });
check(call('design.get').complete, 'the script that arrived was not run');
call('script.reset');
script = call('script.get');
check(script.shipped && script.running && call('design.get').complete, 'script.reset');

// The recent files: what was loaded above is listed, and can be opened again.
let recent = call('recent').files;
check(recent.length >= 2 && recent[0].name === 'torus.obj' && recent[0].sample, 'the recent files');
call('recent', { open: recent.findIndex((file) => file.name === 'cube.obj') });
check(call('design.get').model === 'cube.obj', 'a recent file is opened');
check(fails('recent', { open: 99 }), 'a recent file that does not exist is refused');

// R runs the script that is running, never the text waiting in the editor.
af.call('file.load', { name: 'variant.scm' }, { data: bytes('(define (update-model) (error "must not run"))') });
af.call('key', { key: 'R' });
check(call('design.get').complete && !call('script.get').running, 'R does not run a script that only arrived');
call('script.reset');

// Every command describes itself in the layout the clients expect.
const help = call('help');
for (const name of ['design.get', 'design.set', 'display.set', 'model.sample', 'model.get', 'model.moveVertex',
                    'ribbons.get', 'surface.get', 'export', 'script.get', 'script.reset', 'recent'])
  check(typeof help[name] === 'string' && help[name].length > 20, 'help for ' + name);
return 'smoke test passed';
