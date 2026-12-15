// Checks the pure functions of src/ui.html: the code between its "core" and "page" marker lines.
// Run: node tests/core.test.js
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const assert = require('assert/strict');

const html = fs.readFileSync(path.join(__dirname, '..', 'src', 'ui.html'), 'utf8');
const from = html.indexOf('// ---------- core (pure: no DOM) ----------');
const to = html.indexOf('// ---------- page ----------');
assert.ok(from > 0 && to > from, 'marker lines not found in src/ui.html');
const ctx = vm.createContext({});
vm.runInContext(html.slice(from, to), ctx);
const get = name => vm.runInContext(name, ctx);
// Arrays made in the context aren't this realm's: compare plain copies.
const plain = v => JSON.parse(JSON.stringify(v));
const same = (actual, expected, msg) => assert.deepEqual(plain(actual), expected, msg);

let failed = 0, passed = 0;
function test(name, fn) {
  try {
    fn();
    passed++;
  } catch (e) {
    failed++;
    console.log(`FAIL ${name}\n  ${e.message.split('\n').join('\n  ')}`);
  }
}

// The words: English unless a test says otherwise (inLang puts it back).
const WORDS = get('WORDS'), LANGS = get('LANGS'), setLanguage = get('setLanguage'), tr = get('tr');
function inLang(lang, fn) {
  setLanguage(lang);
  try { fn(); } finally { setLanguage('en'); }
}
test('every language has the words English has, of the same kind', () => {
  const shape = v => typeof v === 'object' ? Object.fromEntries(Object.entries(v).map(([k, x]) => [k, shape(x)])) : typeof v;
  for (const lang of Object.keys(WORDS)) same(shape(WORDS[lang]), shape(WORDS.en), lang);
  same(Object.keys(LANGS), Object.keys(WORDS));
});
test('an unknown language is English', () => {
  inLang('fr', () => assert.equal(tr('appName'), 'Habit Tracker'));
  inLang('constructor', () => assert.equal(tr('appName'), 'Habit Tracker'));
});
test('words with numbers in them', () => {
  assert.equal(tr('summary', 1, 3), '1 of 3 done today');
  assert.equal(tr('summary', 3, 3), 'All 3 done today');
  assert.equal(tr('summary', 1, 1), 'Done today');
  assert.equal(tr('streak', 0), 'No streak yet');
  assert.equal(tr('streak', 12), '12-day streak');
  assert.equal(tr('best', 1), 'Longest: 1 day');
  assert.equal(tr('total', 2), '2 days in all');
  assert.equal(tr('deleteText', 0), 'This can’t be undone.');
  assert.equal(tr('deleteText', 1), 'Its 1 day of check-ins go with it. This can’t be undone.');
  inLang('zh-TW', () => {
    assert.equal(tr('summary', 2, 3), '今天完成 2/3');
    assert.equal(tr('summary', 3, 3), '今天全部完成');
    assert.equal(tr('streak', 5), '連續 5 天');
    assert.equal(tr('deleteTitle', '跑步'), '刪除「跑步」？');
  });
});
test('the color names match the palette', () => {
  for (const lang of Object.keys(WORDS)) assert.equal(WORDS[lang].colors.length, get('PALETTE').length, lang);
});
test('every word the markup names is there', () => {
  const keys = [...html.matchAll(/data-(?:t|ph|title)="(\w+)"/g)].map(m => m[1]);
  assert.ok(keys.length > 40);
  for (const k of keys) assert.ok(Object.hasOwn(WORDS.en, k), k);
});

const dayOf = get('dayOf'), isoOf = get('isoOf'), ymdOf = get('ymdOf'), weekdayOf = get('weekdayOf');
const longDate = get('longDate'), cellDate = get('cellDate');
test('days are core.h\'s day numbers', () => {
  assert.equal(dayOf('1970-01-01'), 0);
  assert.equal(dayOf('2000-01-01'), 10957);
  assert.equal(dayOf('2026-12-15') - dayOf('2026-01-01'), 348);
  assert.ok(Number.isNaN(dayOf('2026-1-1')));
  for (let d = -800; d < 30000; d += 13) assert.equal(dayOf(isoOf(d)), d);
  same(ymdOf(dayOf('2024-02-29')), { y: 2024, m: 2, d: 29 });
});
test('weekdays', () => {
  assert.equal(weekdayOf(0), 4);  // Thursday
  assert.equal(weekdayOf(-1), 3);
  assert.equal(weekdayOf(dayOf('2026-12-15')), 2);  // Tuesday
  assert.equal(weekdayOf(dayOf('2026-12-13')), 0);  // Sunday
});
test('dates in words', () => {
  const d = dayOf('2026-12-15');
  assert.equal(longDate(d), 'Tuesday, December 15');
  assert.equal(cellDate(d), 'Tue, Dec 15, 2026');
  inLang('zh-TW', () => {
    assert.equal(longDate(d), '12月15日 星期二');
    assert.equal(cellDate(d), '2026年12月15日（二）');
  });
});

const heatFrame = get('heatFrame'), weeksFor = get('weeksFor');
test('the heatmap frame ends with the week of today and starts on a Sunday', () => {
  const today = dayOf('2026-12-15');
  for (const weeks of [8, 20, 53]) {
    const f = heatFrame(today, weeks);
    assert.equal(weekdayOf(f.start), 0, `${weeks}`);
    assert.equal(Math.floor((today - f.start) / 7), weeks - 1, `${weeks}`);
  }
  const sat = dayOf('2026-12-19');
  assert.equal(heatFrame(sat, 1).start, dayOf('2026-12-13'));
  const sun = dayOf('2026-12-20');
  assert.equal(heatFrame(sun, 1).start, sun);
});
test('weeks can start on Monday', () => {
  const today = dayOf('2026-12-15');  // a Tuesday
  for (const weeks of [8, 53]) {
    const f = heatFrame(today, weeks, 1);
    assert.equal(weekdayOf(f.start), 1, `${weeks}`);
    assert.equal(Math.floor((today - f.start) / 7), weeks - 1, `${weeks}`);
  }
  assert.equal(heatFrame(today, 1, 1).start, dayOf('2026-12-14'));
  assert.equal(heatFrame(dayOf('2026-12-20'), 1, 1).start, dayOf('2026-12-14'));  // a Sunday ends the week
  assert.equal(heatFrame(dayOf('2026-12-21'), 1, 1).start, dayOf('2026-12-21'));
});
test('month names go where the top day\'s month changes', () => {
  const f = heatFrame(dayOf('2026-12-15'), 53);
  // From Sunday 2025-12-14: Dec at col 0, Jan at col 3 (2026-01-04), 3 columns away: both stay.
  assert.equal(isoOf(f.start), '2025-12-14');
  same(f.months.slice(0, 4), [{ col: 0, month: 12 }, { col: 3, month: 1 }, { col: 7, month: 2 }, { col: 11, month: 3 }]);
  same(f.months.at(-1), { col: 51, month: 12 });
  assert.equal(f.months.length, 13);
  // From Sunday 2025-12-28: Jan at col 1, too close, so the first column has no name.
  same(heatFrame(dayOf('2026-12-29'), 53).months[0], { col: 1, month: 1 });
  same(heatFrame(dayOf('2026-10-15'), 10).months.slice(0, 2), [{ col: 0, month: 8 }, { col: 4, month: 9 }]);
});
test('weeks that fit', () => {
  assert.equal(weeksFor(739), 53);  // 53 * 14 - 3
  assert.equal(weeksFor(738), 52);
  assert.equal(weeksFor(5000), 53);
  assert.equal(weeksFor(10), 8);
  assert.equal(weeksFor(100, 9, 2), 9);  // (100 + 2) / 11
});

const LOOK = get('LOOK'), PRESETS = get('PRESETS'), lookOf = get('lookOf'), presetOf = get('presetOf');
const isDefaultLook = get('isDefaultLook'), lookMessage = get('lookMessage'), themeOf = get('themeOf');
const metrics = get('metrics'), heatWeeks = get('heatWeeks');
test('look options are words core.h keeps', () => {
  for (const [k, values] of Object.entries(LOOK)) {
    assert.match(k, /^[A-Za-z0-9]{1,16}$/);
    for (const v of values) assert.match(v, /^[A-Za-z0-9]{1,16}$/, k);
    assert.equal(new Set(values).size, values.length, k);
  }
  for (const [p, set] of Object.entries(PRESETS)) {
    for (const [k, v] of Object.entries(set)) assert.ok(LOOK[k].includes(v), `${p}.${k}`);
  }
});
test('the panel\'s controls are the look options', () => {
  for (const m of html.matchAll(/<div class="seg" data-look="(\w+)">([\s\S]*?)<\/div>/g)) {
    const values = [...m[2].matchAll(/data-v="(\w+)"/g)].map(v => v[1]);
    same([...values].sort(), [...LOOK[m[1]]].sort(), m[1]);
  }
  for (const m of html.matchAll(/type="checkbox" data-look="(\w+)"/g)) same(LOOK[m[1]], ['1', '0'], m[1]);
  same([...html.matchAll(/data-preset="(\w+)"/g)].map(m => m[1]), Object.keys(PRESETS));
});
test('missing or unknown options are the defaults', () => {
  const d = lookOf({});
  same(lookOf(undefined), plain(d));
  assert.equal(d.history, 'year');
  assert.equal(d.theme, 'dark');
  assert.equal(d.range, '53');
  assert.ok(isDefaultLook(d));
  const l = lookOf({ history: 'none', range: '13', theme: 'purple', cellSize: 'constructor', extra: '1' });
  assert.equal(l.history, 'none');
  assert.equal(l.range, '13');
  assert.equal(l.theme, 'dark');
  assert.equal(l.cellSize, 'm');
  assert.equal(l.extra, undefined);
  assert.ok(!isDefaultLook(l));
});
test('presets', () => {
  assert.equal(presetOf(lookOf({})), 'full');
  for (const p of Object.keys(PRESETS)) assert.equal(presetOf(lookOf(PRESETS[p])), p);
  assert.equal(presetOf(lookOf({ ...PRESETS.compact, theme: 'light', range: '5' })), 'compact');  // style isn't part of it
  assert.equal(presetOf(lookOf({ ...PRESETS.compact, best: '1' })), '');
});
test('look messages and the theme', () => {
  assert.equal(lookMessage({ history: 'none', overview: '0' }), 'look:history=none,overview=0');
  assert.equal(themeOf(lookOf({ theme: 'light' }), 'dark'), 'light');
  assert.equal(themeOf(lookOf({ theme: 'dark' }), 'light'), 'dark');
  assert.equal(themeOf(lookOf({ theme: 'auto' }), 'light'), 'light');
  assert.equal(themeOf(lookOf({ theme: 'auto' }), undefined), 'dark');
});
test('sizes and the heatmap\'s weeks', () => {
  same(metrics(lookOf({})), { cell: 11, gap: 3, day7: 18, padX: 16, names: 34 });
  same(metrics(lookOf({ cellSize: 'l', density: 'tight', labels: '0' })), { cell: 14, gap: 3, day7: 22, padX: 12, names: 0 });
  // 48 of the list's padding, 34 of a card's, 34 of weekday names: 739 left is 53 weeks.
  assert.equal(heatWeeks(lookOf({}), 116 + 739), 53);
  assert.equal(heatWeeks(lookOf({}), 116 + 738), 52);
  assert.equal(heatWeeks(lookOf({ range: '13' }), 880), 13);
  assert.equal(heatWeeks(lookOf({ range: '5' }), 200), 5);  // less than MIN_WEEKS
  assert.equal(heatWeeks(lookOf({ labels: '0', density: 'tight' }), 74 + 739), 53);
  assert.equal(heatWeeks(lookOf({ cellSize: 'l' }), 116 + 17 * 26 - 3), 26);
});

const level = get('level'), cleanName = get('cleanName'), nextColor = get('nextColor');
test('overview shades', () => {
  assert.equal(level(0, 3), 0);
  assert.equal(level(1, 3), 2);
  assert.equal(level(3, 3), 4);
  assert.equal(level(1, 4), 1);
  assert.equal(level(1, 20), 1);
  assert.equal(level(2, 0), 0);
});
test('names are cleaned as core.h does', () => {
  assert.equal(cleanName('  Read   20\tpages \n'), 'Read 20 pages');
  assert.equal(cleanName(' \t '), '');
  assert.equal(cleanName('字'.repeat(70)), '字'.repeat(60));
  assert.equal(cleanName('😀'.repeat(70)).length, 120);  // 60 characters, 2 UTF-16 units each
  assert.equal(cleanName('a'.repeat(60) + ' b'), 'a'.repeat(60));
  assert.equal(cleanName('a'.repeat(59) + ' b'), 'a'.repeat(59));
});
const PALETTE = plain(get('PALETTE')), NEW_COLORS = plain(get('NEW_COLORS')), allColors = PALETTE.flat();
const parseHex = get('parseHex'), hsvOf = get('hsvOf'), hexOf = get('hexOf'), paleColor = get('paleColor');
test('the palette', () => {
  assert.equal(PALETTE.length, 10);
  for (const shades of PALETTE) assert.equal(shades.length, 5);
  for (const c of allColors) assert.equal(parseHex(c), c, c);  // "#rrggbb", lowercase
  assert.equal(new Set(allColors).size, allColors.length);
  same([...NEW_COLORS].sort(), PALETTE.map(shades => shades[2]).sort());  // each middle shade once
  // core.h's kOldColors: in the palette, and first among new habits' colors, in their order.
  const coreH = fs.readFileSync(path.join(__dirname, '..', 'src', 'core.h'), 'utf8');
  const old = [.../kOldColors\[\] = \{([^}]*)\}/.exec(coreH)[1].matchAll(/"([^"]*)"/g)].map(m => m[1]);
  assert.equal(old.length, 6);
  same(NEW_COLORS.slice(0, old.length), old);
});
test('a new habit\'s color', () => {
  const [green, blue, purple] = NEW_COLORS;
  assert.equal(nextColor([]), green);
  assert.equal(nextColor([green, blue]), purple);
  assert.equal(nextColor([blue, green, green]), purple);
  assert.equal(nextColor(['#123456', green]), blue);  // a color of its own takes nothing
  assert.equal(nextColor(NEW_COLORS), green);
  assert.equal(nextColor([...NEW_COLORS, green]), blue);
});
test('color codes typed in', () => {
  assert.equal(parseHex('#3FB950'), '#3fb950');
  assert.equal(parseHex('  3fb950 '), '#3fb950');
  assert.equal(parseHex('#abc'), '#aabbcc');
  assert.equal(parseHex('000'), '#000000');
  for (const bad of ['', '#', '#12', '#1234', '#12345', '#1234567', '#12345g', '##123456', 'red', '# 123456'])
    assert.equal(parseHex(bad), '', bad);
});
test('the picker\'s hue, saturation and value', () => {
  for (const c of [...allColors, '#000000', '#ffffff', '#123456', '#ff00ff']) {
    const { h, s, v } = hsvOf(c);
    assert.equal(hexOf(h, s, v), c, c);
    assert.ok(h >= 0 && h < 360 && s >= 0 && s <= 1 && v >= 0 && v <= 1, c);
  }
  assert.equal(hexOf(0, 1, 1), '#ff0000');
  assert.equal(hexOf(120, 1, 1), '#00ff00');
  assert.equal(hexOf(240, 1, 0.5), '#000080');
  assert.equal(hexOf(360, 1, 1), '#ff0000');  // the hue bar's right end
  assert.equal(hexOf(200, 0, 1), '#ffffff');
  assert.equal(hexOf(200, 1, 0), '#000000');
  same(hsvOf('#808080'), { h: 0, s: 0, v: 128 / 255 });
});
test('the tick on a habit\'s color', () => {
  for (const c of ['#3fb950', '#58a6ff', '#a371f7', '#e3b341', '#ffffff', '#c9d1d9']) assert.ok(paleColor(c), c);
  for (const c of ['#1a7f37', '#0969da', '#8250df', '#000000', '#57606a']) assert.ok(!paleColor(c), c);
});

const dropIndex = get('dropIndex'), slideOf = get('slideOf'), moved = get('moved');
test('where a dragged card lands', () => {
  const mids = [50, 150, 250, 350];  // cards 100 px apart
  assert.equal(dropIndex(mids, 1, 150), 1);  // not moved
  assert.equal(dropIndex(mids, 1, 249), 1);
  assert.equal(dropIndex(mids, 1, 251), 2);  // past the next one's middle
  assert.equal(dropIndex(mids, 1, 999), 3);
  assert.equal(dropIndex(mids, 1, 51), 1);
  assert.equal(dropIndex(mids, 1, 49), 0);
  assert.equal(dropIndex(mids, 3, -50), 0);
  assert.equal(dropIndex(mids, 0, 251), 2);
});
test('the other cards make room', () => {
  // Card 1 dragged down to 3: cards 2 and 3 go up, 0 stays.
  same([0, 2, 3].map(i => slideOf(i, 1, 3)), [0, -1, -1]);
  // Card 3 dragged up to 1: cards 1 and 2 go down, 0 stays.
  same([0, 1, 2].map(i => slideOf(i, 3, 1)), [0, 1, 1]);
  same([0, 2, 3].map(i => slideOf(i, 1, 1)), [0, 0, 0]);
});
test('moving an item as core.h does', () => {
  const list = ['a', 'b', 'c', 'd'];
  same(moved(list, 1, 3), ['a', 'c', 'd', 'b']);
  same(moved(list, 3, 0), ['d', 'a', 'b', 'c']);
  same(moved(list, 2, 2), list);
  same(list, ['a', 'b', 'c', 'd']);  // a copy
});

console.log(`${passed} passed, ${failed} failed`);
process.exit(failed ? 1 : 0);
