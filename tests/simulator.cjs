const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const html = fs.readFileSync(__dirname + '/../docs/index.html', 'utf8');
const code = html.split('<script>').pop().split('</script>')[0];
const saved = new Map();
let time = 100000;
const noop = () => {};
const canvas = new Proxy({}, { get: () => noop });
function element() {
  return {
    classList: { add: noop, remove: noop, toggle: noop },
    insertAdjacentHTML: noop, setAttribute: noop, removeAttribute: noop, getContext: () => canvas,
    offsetWidth: 1080, offsetHeight: 720, setPointerCapture: noop
  };
}
function launch() {
  const elements = new Map();
  function lookup(id) {
    if (!elements.has(id)) elements.set(id, {...element(), children: Array.from({length:5}, element)});
    return elements.get(id);
  }
  const context = vm.createContext({
    innerWidth: 1080, document: { getElementById: lookup, querySelector: lookup, addEventListener: noop },
    Date: {now: () => time}, ResizeObserver: class { observe() {} },
    Image: class { naturalWidth = 80 }, setInterval: noop, setTimeout: () => 1, clearTimeout: noop,
    localStorage: {getItem: key => saved.get(key), setItem: (key,value) => saved.set(key,value)}
  });
  vm.runInContext(code,context);
  return expression => vm.runInContext(expression,context);
}
let run = launch();
run('go(3); primary(); task(); task()');
time += 8000;
run('update(); update()');
assert.equal(run('count'),1);
assert.equal(run('timer'),'running');
run('primary()');
time += 50000;
run('update()');
assert.equal(run('timer'),'paused');
run('primary()');
time += 22000;
run('update()');
assert.equal(run('timer'),'break');
assert.equal(run('earned'),0);
time += 10000;
run('update(); sideKey.onclick({}); sideKey.onclick({}); primary()');
assert.equal(run('mode'),1);
time += 1500000;
run('update(); update()');
assert.equal(run('earned'),10);
run = launch();
assert.equal(run('sessions'),1);
assert.equal(run('count'),1);
assert.equal(run('earned'),10);
run('go(2); key.onpointerdown({})');
time += 801;
run('key.onclick({detail:1})');
assert.equal(run('effect'),1);
run('go(4); pick(4)');
assert.equal(run('actualLevel()'),0);
console.log('Simulator checks passed');
