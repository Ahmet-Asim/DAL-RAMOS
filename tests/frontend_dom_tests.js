/*
 * Browser-independent DOM-output checks. This does not claim browser rendering coverage.
 * Simulation input is produced by the real C++/Python backend in an isolated temporary DB.
 * OpenSky examples below are LOCAL UNIT FIXTURES ONLY; the production UI has no mock mode.
 * Run after building: node --test tests/frontend_dom_tests.js
 */
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const {spawnSync} = require('node:child_process');
const root = path.resolve(__dirname, '..');
const source = fs.readFileSync(path.join(root, 'web/app.js'), 'utf8');
const html = fs.readFileSync(path.join(root, 'web/index.html'), 'utf8');
const registration = require('../web/assets/chart_registration.json');
const M = require('../web/map.js');

function actualSnapshot() {
  if (process.env.DAL_FRONTEND_SNAPSHOT) return JSON.parse(fs.readFileSync(process.env.DAL_FRONTEND_SNAPSHOT, 'utf8'));
  const code = `import sys,tempfile,json\nfrom pathlib import Path\nsys.path.insert(0,str(Path(sys.argv[1])/'web'))\nfrom server import Application\nwith tempfile.TemporaryDirectory() as temp:\n app=Application(database=Path(temp)/'frontend_test.db')\n app.initialize()\n print(json.dumps(app.snapshot()))\n`;
  const result = spawnSync(process.env.PYTHON || (process.platform === 'win32' ? 'python' : 'python3'), ['-c', code, root], {cwd: root, encoding: 'utf8'});
  assert.equal(result.status, 0, `Generate actual frontend snapshot (build the C++ backend first): ${result.stderr}`);
  return JSON.parse(result.stdout);
}
const snapshot = actualSnapshot();

class Element {
  constructor(id, tag, attrs = {}) {
    this.id = id; this.tag = tag; this.attrs = attrs; this._html = ''; this._text = '';
    this.value = attrs.value || ''; this.disabled = false; this.hidden = 'hidden' in attrs;
    this.dataset = {}; this.options = []; this.classes = new Set((attrs.class || '').split(/\s+/));
    this.classList = {
      toggle: (name, force) => { const present = force ?? !this.classes.has(name); if (present) this.classes.add(name); else this.classes.delete(name); return present; },
      add: name => this.classes.add(name), remove: name => this.classes.delete(name), contains: name => this.classes.has(name)
    };
  }
  set textContent(value) { this._text = String(value); this._html = String(value); }
  get textContent() { return this._text; }
  set innerHTML(value) {
    this._html = String(value); this._text = String(value);
    if (this.tag === 'select') this.options = [...this._html.matchAll(/<option value="([^"]*)"/g)].map(match => ({value: match[1]}));
  }
  get innerHTML() { return this._html; }
  set className(value) { this.classes = new Set(value.split(/\s+/)); }
  get className() { return [...this.classes].join(' '); }
  setAttribute(name, value) { this.attrs[name] = String(value); }
  addEventListener() {}
  getBoundingClientRect() { return {width: 700, height: 700}; }
}

async function dashboard() {
  const elements = [], nodes = {}, timers = new Map();
  let timerId = 0, response = null, rejectSnapshot = false, pendingRequest = null;
  const operationsStart = html.indexOf('operations-panel');
  const operationsEnd = html.indexOf('</article>', operationsStart);
  for (const match of html.matchAll(/<([a-z][a-z0-9]*)\b([^>]*)>/gi)) {
    const attrs = {};
    for (const attr of match[2].matchAll(/([\w-]+)(?:="([^"]*)")?/g)) attrs[attr[1]] = attr[2] || '';
    const element = new Element(attrs.id, match[1], attrs);
    element.operationControl = match.index > operationsStart && match.index < operationsEnd && ['input', 'select', 'button'].includes(match[1]);
    elements.push(element);
    if (attrs.id) nodes[attrs.id] = element;
  }
  const document = {
    getElementById: id => { assert.ok(nodes[id], `Missing HTML element #${id}`); return nodes[id]; },
    querySelectorAll: selector => selector.startsWith('.operations-panel ') ? elements.filter(element => element.operationControl) : elements.filter(element => element.classes.has(selector.slice(1))),
    addEventListener() {}, body: new Element('body', 'body')
  };
  const window = {document, DalMap: M, location: {search: '', href: 'http://localhost:8080/'}, history: {replaceState() {}}};
  const fetch = async url => {
    if (url === '/api/snapshot') {
      if (pendingRequest) await pendingRequest;
      if (rejectSnapshot) throw new Error('Unit-test backend outage');
    }
    const data = url === '/api/snapshot' ? snapshot : url.startsWith('/assets/') ? JSON.parse(fs.readFileSync(path.join(root, 'web', url), 'utf8')) : response;
    return {ok: true, status: 200, text: async () => JSON.stringify(data)};
  };
  const ctx = vm.createContext({window, document, console, URL, URLSearchParams, AbortController, fetch, Date,
    setTimeout: (callback, milliseconds) => { timers.set(++timerId, {callback, milliseconds}); return timerId; }, clearTimeout: id => timers.delete(id)});
  vm.runInContext(source, ctx);
  await vm.runInContext('Promise.all([assetPromise, activeRefresh])', ctx);
  return {nodes, elements, timers, ctx, run: code => vm.runInContext(code, ctx),
    live: payload => { response = payload; }, outage: value => { rejectSnapshot = value; }, pending: value => { pendingRequest = value; }};
}

function liveFixture(overrides = {}) {
  return {source: 'OPENSKY', mode: 'live', timestamp: 1700000000, aircraft: [], available: true, stale: false, status: 'EMPTY', auth_mode: 'anonymous', error: null, retry_after_seconds: 0, poll_seconds: 30, last_success_at: 1700000000, fetched_at: 1700000000, dropped_states: 0, ...overrides};
}
function observation(overrides = {}) {
  const point = registration.control_points[0];
  return {source: 'OPENSKY', icao24: 'abc123', callsign: 'UNIT_FIXTURE', origin_country: 'Fixture', latitude: point.latitude, longitude: point.longitude, altitude: 1000, baro_altitude: 1000, velocity: 100, heading: 90, on_ground: false, status: 'AIRBORNE', last_contact: 1700000000, time_position: 1700000000, position_valid: true, ...overrides};
}

test('actual snapshot shows all 86 stand markers, selected routes and backend route evidence', async () => {
  const app = await dashboard();
  assert.equal((app.nodes.mapOverlay.innerHTML.match(/class="stand-marker/g) || []).length, 86);
  assert.match(app.nodes.mapOverlay.innerHTML, /class="flight-route arrival"/);
  assert.match(app.nodes.routeSummary.innerHTML, /RWY_F/);
  assert.match(app.nodes.flightDetail.innerHTML, /Operational cost \(units\)/);
  assert.match(app.nodes.flightDetail.innerHTML, /Estimated round trip/);
  assert.match(app.nodes.flightDetail.innerHTML, /ESTIMATED_FROM_AIP_GEOMETRY/);
  app.run("setRouteDirection('departure')");
  assert.match(app.nodes.mapOverlay.innerHTML, /class="flight-route departure"/);
  assert.match(app.nodes.routeSummary.innerHTML, /Departure → runway/);
  assert.equal(app.nodes.departureRoute.attrs['aria-pressed'], 'true');
});

test('stand statuses and selection come from the snapshot, independent of event rows', async () => {
  const app = await dashboard();
  app.run("E=[]; STANDS=STANDS.map(s=>s.stand_id==='55'?{...s,status:'CLOSED',closed:true,assigned_flights:[],occupied_by:[]}:s); renderStands(); renderMap(); selectStand('55')");
  assert.match(app.nodes.standDetail.innerHTML, /Stand 55 · CLOSED/);
  assert.equal(app.nodes.standInput.value, '55');
  assert.match(app.nodes.mapOverlay.innerHTML, /airport-marker closed/);
});

test('outage clears operational aircraft, routes, detail and metrics then recovers', async () => {
  const app = await dashboard();
  app.outage(true);
  await app.run('refresh()');
  assert.match(app.nodes.flightRows.innerHTML, /Backend unavailable/);
  assert.doesNotMatch(app.nodes.mapOverlay.innerHTML, /class="flight-route /);
  assert.doesNotMatch(app.nodes.mapOverlay.innerHTML, /class="simulation-aircraft/);
  assert.equal(app.nodes.totalCost.textContent, '—');
  assert.ok(app.elements.filter(element => element.operationControl).every(element => element.disabled));
  app.outage(false);
  await app.run('refresh()');
  assert.match(app.nodes.mapOverlay.innerHTML, /class="flight-route arrival"/);
  assert.notEqual(app.nodes.totalCost.textContent, '—');
});

test('LIVE healthy empty shows no observations and hides simulation controls and metrics', async () => {
  const app = await dashboard();
  app.live(liveFixture());
  await app.run("APP_MODE='live'; refresh()");
  assert.match(app.nodes.flightRows.innerHTML, /NO LIVE AIRCRAFT DETECTED — API connected/);
  assert.equal(app.nodes.liveAircraftCount.textContent, '0');
  assert.equal(app.nodes.liveMappedCount.textContent, '0');
  assert.ok(app.elements.filter(element => element.classes.has('simulation-only')).every(element => element.hidden));
  assert.ok(app.elements.filter(element => element.operationControl).every(element => element.disabled));
  assert.doesNotMatch(app.nodes.flightDetail.innerHTML, /Operational cost/);
  assert.doesNotMatch(app.nodes.mapOverlay.innerHTML, /class="simulation-aircraft/);
  assert.doesNotMatch(app.nodes.mapOverlay.innerHTML, /airport-marker assigned/);
});

test('LIVE keeps missing and off-chart coordinates in table, clips markers and does not invent null headings', async () => {
  const app = await dashboard();
  app.live(liveFixture({status: 'LIVE', aircraft: [observation(), observation({icao24: 'abc124', callsign: 'MISSING_POSITION', latitude: null, longitude: null, position_valid: false, on_ground: null}), observation({icao24: 'abc125', callsign: 'OUTSIDE_CHART', latitude: 0, longitude: 0}), observation({icao24: 'abc126', callsign: 'NULL_TRACK', heading: null})]}));
  await app.run("APP_MODE='live'; refresh()");
  assert.equal(app.nodes.liveAircraftCount.textContent, '4');
  assert.equal(app.nodes.liveMappedCount.textContent, '2');
  assert.equal((app.nodes.mapOverlay.innerHTML.match(/class="live-aircraft(?: selected)?"/g) || []).length, 2);
  assert.match(app.nodes.flightRows.innerHTML, /MISSING_POSITION/);
  assert.match(app.nodes.flightRows.innerHTML, /OUTSIDE_CHART/);
  assert.match(app.nodes.flightRows.innerHTML, /UNKNOWN/);
  assert.match(app.nodes.mapOverlay.innerHTML, /<circle r="8" class="live-aircraft-icon"/);
  assert.match(app.nodes.flightRows.innerHTML, /90° true/);
  app.run("selectLiveAircraft('abc124')");
  assert.match(app.nodes.flightDetail.innerHTML, /Last contact/);
  assert.match(app.nodes.flightDetail.innerHTML, /UNKNOWN/);
  app.run("selectLiveAircraft('abc126')");
  assert.match(app.nodes.flightDetail.innerHTML, /Unknown — neutral marker/);
  assert.match(app.nodes.flightDetail.innerHTML, /Track \/ heading \(true track\)/);
});

test('LIVE distinguishes rate-limit, configuration failure and stale responses; honors retry windows', async () => {
  const app = await dashboard();
  app.live(liveFixture({status: 'RATE_LIMITED', available: false, error: {code: 'RATE_LIMITED', message: 'Unit fixture quota reached', http_status: 429}, retry_after_seconds: 90}));
  await app.run("APP_MODE='live'; refresh()");
  assert.match(app.nodes.liveStatus.textContent, /RATE LIMITED/);
  assert.match(app.nodes.connectionMessage.textContent, /Unit fixture quota reached/);
  assert.doesNotMatch(app.nodes.connectionMessage.textContent, /\[object Object\]/);
  assert.ok([...app.timers.values()].some(timer => timer.milliseconds >= 90000));
  app.live(liveFixture({status: 'UNAVAILABLE', available: false, auth_mode: 'configuration_error', error: {code: 'CONFIGURATION_ERROR', message: 'Both credentials are required'}}));
  await app.run('refresh()');
  assert.match(app.nodes.liveStatus.textContent, /CONFIGURATION ERROR/);
  app.live(liveFixture({status: 'LIVE', stale: true, aircraft: [observation()]}));
  await app.run('refresh()');
  assert.match(app.nodes.liveStatus.textContent, /STALE/);
  assert.doesNotMatch(app.nodes.mapOverlay.innerHTML, /class="live-aircraft/);
  assert.equal(app.nodes.liveAircraftCount.textContent, '—');
});

test('concurrent refresh requests reuse one pending fetch; polling is scheduled after completion', async () => {
  const app = await dashboard();
  let release;
  app.pending(new Promise(resolve => { release = resolve; }));
  const first = app.run('refresh()');
  const internal = app.run('activeRefresh');
  const second = app.run('refresh()');
  assert.equal(app.run('activeRefresh'), internal);
  release();
  await Promise.all([first, second]);
  assert.equal(app.run('activeRefresh'), null);
  assert.ok([...app.timers.values()].some(timer => timer.milliseconds === 2000));
});


test('infeasible optimization has no valid cost and clearly exposes unassigned recovery state', async () => {
  const app = await dashboard();
  app.run("S={...S,assignments:0,latest_run:{...S.latest_run,feasible:false,total_cost:0}}; A=[]; renderAll()");
  assert.equal(app.nodes.totalCost.textContent, '—');
  assert.equal(app.nodes.assignmentCount.textContent, '0');
  assert.match(app.nodes.liveStatus.textContent, /NO FEASIBLE PLAN/);
  assert.match(app.nodes.boardStatus.textContent, /NO FEASIBLE PLAN · UNASSIGNED/);
  assert.match(app.nodes.connectionMessage.textContent, /simulation controls remain available for recovery/);
  assert.match(app.nodes.flightRows.innerHTML, /UNASSIGNED/);
  assert.doesNotMatch(app.nodes.mapOverlay.innerHTML, /class="flight-route /);
  assert.ok(app.elements.filter(element => element.operationControl).every(element => !element.disabled));
});
