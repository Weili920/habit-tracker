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
test('the color names match the colors', () => {
  for (const lang of Object.keys(WORDS)) assert.equal(WORDS[lang].colors.length, get('COLORS').length, lang);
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
test('a new habit\'s color', () => {
  assert.equal(nextColor([]), 0);
  assert.equal(nextColor([0, 1]), 2);
  assert.equal(nextColor([1, 0, 0]), 2);
  assert.equal(nextColor([0, 1, 2, 3, 4, 5]), 0);
  assert.equal(nextColor([0, 1, 2, 3, 4, 5, 0]), 1);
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
