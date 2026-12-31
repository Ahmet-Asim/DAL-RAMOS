/* Run with: node --test tests/map_tests.js (Node.js standard library only). */
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const M = require('../web/map.js');
const calibration = require('../web/assets/ltbs_prkg_calibration.json');
const registration = require('../web/assets/chart_registration.json');
const geometry = require('../web/assets/taxiway_geometry.json');
const close = (actual, expected, epsilon = 1e-8) => assert.ok(Math.abs(actual - expected) < epsilon, `${actual} differs from ${expected}`);
const routeFor = id => ({found: true, nodes: Number(id) < 55 ? ['RWY_F', 'F_B1', 'F_A1', 'APRON_A1', 'STAND_' + id] : ['RWY_F', 'F_B1', 'APRON_B1', 'STAND_' + id]});

test('all nine known routes match their exact backend node paths and source endpoints', () => {
  for (let id = 49; id <= 57; id++) {
    const route = routeFor(id);
    const pixels = M.routePixels(route, id, geometry);
    assert.equal(pixels.available, true);
    assert.deepEqual(pixels.points[0], [930, 155]);
    assert.deepEqual(pixels.points.at(-1), geometry[id < 55 ? 'A1' : 'B1'].stands[id].at(-1));
    assert.equal(pixels.validated, false);
    assert.equal(pixels.source, 'ESTIMATED_FROM_AIP_GEOMETRY');
    assert.deepEqual(route, routeFor(id), 'helper must not mutate a backend path');
  }
});

test('departure follows the exact reversed backend nodes and reverses all geometry', () => {
  for (let id = 49; id <= 57; id++) {
    const arrival = M.routePixels(routeFor(id), id, geometry);
    const departure = M.routePixels({found: true, nodes: routeFor(id).nodes.reverse()}, id, geometry, 'departure');
    assert.equal(departure.available, true);
    assert.deepEqual(departure.points, arrival.points.slice().reverse());
    close(M.routeLength(departure.points), M.routeLength(arrival.points));
    const a = M.pointOnRoute(arrival.points, 0.271);
    const d = M.pointOnRoute(departure.points, 1 - 0.271);
    close(a.x, d.x); close(a.y, d.y);
    close(Math.cos((a.angle - d.angle) * Math.PI / 180), -1);
  }
});

test('B1 keeps the 735,410 to 740,410 connector in both directions', () => {
  const arrival = M.routePixels(routeFor(55), 55, geometry).points;
  const index = arrival.findIndex(point => point[0] === 735 && point[1] === 410);
  assert.deepEqual(arrival[index + 1], [740, 410]);
  const departure = M.routePixels({found: true, nodes: routeFor(55).nodes.reverse()}, 55, geometry, 'departure').points;
  const reverseIndex = departure.findIndex(point => point[0] === 740 && point[1] === 410);
  assert.deepEqual(departure[reverseIndex + 1], [735, 410]);
});

test('unknown runway, detour, stand mismatch and missing graph route never draw substitute lines', () => {
  const cases = [
    [{found: true, nodes: ['RWY_A', 'F_B1', 'APRON_B1', 'STAND_55']}, 55],
    [{found: true, nodes: ['RWY_F', 'F_B1', 'F_A1', 'APRON_A1', 'APRON_B1', 'STAND_55']}, 55],
    [routeFor(55), 56],
    [routeFor(55), 1],
    [{found: false, nodes: routeFor(55).nodes}, 55],
    [null, 55]
  ];
  for (const [route, stand] of cases) {
    const result = M.routePixels(route, stand, geometry);
    assert.equal(result.available, false);
    assert.deepEqual(result.points, []);
    assert.ok(result.reason);
  }
  assert.equal(M.routePixels(routeFor(55), 55, geometry, 'departure').available, false);
});

test('interpolation uses path distance and arrows follow each local segment angle', () => {
  const points = [[0, 0], [100, 0], [100, 100]];
  assert.deepEqual(M.pointOnRoute(points, 0.25), {x: 50, y: 0, angle: 0});
  assert.deepEqual(M.pointOnRoute(points, 0.75), {x: 100, y: 50, angle: 90});
  const arrows = M.routeArrows(points, 100);
  assert.deepEqual(arrows, [{x: 50, y: 0, angle: 0}, {x: 100, y: 50, angle: 90}]);
  const reverse = M.routeArrows(points.slice().reverse(), 100);
  assert.equal(reverse[0].angle, -90);
  assert.equal(reverse[1].angle, 180);
});

test('zero-length, invalid and out-of-range interpolation inputs are handled without NaN', () => {
  assert.equal(M.pointOnRoute([], 0.5), null);
  assert.deepEqual(M.pointOnRoute([[1, 2], [1, 2]], 0.5), {x: 1, y: 2, angle: null});
  assert.deepEqual(M.routeArrows([[1, 2], [1, 2]]), []);
  assert.deepEqual(M.pointOnRoute([[0, 0], [0, 0], [10, 0]], -20), {x: 0, y: 0, angle: 0});
  assert.deepEqual(M.pointOnRoute([[0, 0], [10, 0]], 20), {x: 10, y: 0, angle: 0});
  assert.deepEqual(M.cleanPoints([[0, 0], [NaN, 4], [1, Infinity], null, [10, 2]]), [[0, 0], [10, 2]]);
  assert.deepEqual(M.routeArrows([[0, 0], [10, 0]], 0), []);
});

test('simulation movement respects backend states and starts outbound taxi at departure', () => {
  const flight = {arrival_min: 600, departure_min: 650};
  assert.equal(M.flightProgress(flight, 'SCHEDULED', 599), null);
  assert.equal(M.flightProgress(flight, 'ARRIVING', 600), 0);
  close(M.flightProgress(flight, 'TAXIING_TO_STAND', 602), 0.4);
  assert.equal(M.flightProgress(flight, 'PARKED', 610), 1);
  assert.equal(M.flightProgress(flight, 'READY_FOR_DEPARTURE', 649), 1);
  assert.equal(M.flightProgress(flight, 'TAXIING_TO_RUNWAY', 650), 0);
  close(M.flightProgress(flight, 'TAXIING_TO_RUNWAY', 652), 0.4);
  assert.equal(M.flightProgress(flight, 'DEPARTED', 655), null);
  assert.equal(M.flightProgress(flight, 'TAXIING_TO_RUNWAY', null), null);
});

test('original calibration preserves nine supplied endpoints within 0.000615 chart pixels', () => {
  let maxError = 0;
  for (let id = 49; id <= 57; id++) {
    const control = registration.control_points.find(point => point.id === String(id));
    const point = M.legacyMapPoint(control.latitude, control.longitude, calibration);
    const target = geometry[id < 55 ? 'A1' : 'B1'].stands[id].at(-1);
    maxError = Math.max(maxError, Math.hypot(point.x - target[0], point.y - target[1]));
  }
  assert.ok(maxError < 0.000615, `Legacy calibration max endpoint error: ${maxError}`);
});

test('supplemental registration preserves every control point and nine taxi endpoints exactly', () => {
  for (const control of registration.control_points) assert.deepEqual(M.mapPoint(control.latitude, control.longitude, registration, calibration), {x: control.x, y: control.y});
  for (let id = 49; id <= 57; id++) {
    const control = registration.control_points.find(point => point.id === String(id));
    const point = M.mapPoint(control.latitude, control.longitude, registration, calibration);
    const target = geometry[id < 55 ? 'A1' : 'B1'].stands[id].at(-1);
    assert.deepEqual([point.x, point.y], target);
  }
});

test('piecewise projection interpolates each triangle centroid; outside uses the supplied affine', () => {
  for (const triangle of registration.triangles) {
    const points = triangle.map(index => registration.control_points[index]);
    const mean = key => points.reduce((sum, point) => sum + point[key], 0) / 3;
    const result = M.mapPoint(mean('latitude'), mean('longitude'), registration, calibration);
    close(result.x, mean('x'), 1e-6); close(result.y, mean('y'), 1e-6);
  }
  const latitude = 36.60, longitude = 28.6;
  const point = M.mapPoint(latitude, longitude, registration, calibration);
  const {x, y} = registration.affine;
  const lat = latitude - registration.reference.latitude, lon = longitude - registration.reference.longitude;
  close(point.x, x[0] * lat + x[1] * lon + x[2]);
  close(point.y, y[0] * lat + y[1] * lon + y[2]);
});

test('all and only 86 repository stands have finite in-bounds chart display positions', () => {
  const rows = fs.readFileSync(path.join(__dirname, '../data/airport/stands.csv'), 'utf8').trim().split(/\r?\n/).slice(1);
  const ids = rows.map(row => row.split(',')[0]);
  assert.equal(ids.length, 86);
  assert.deepEqual(Object.keys(registration.stand_positions).sort(), ids.slice().sort());
  for (const id of ids) {
    const point = M.standPosition({stand_id: id}, registration);
    assert.ok(M.inBounds(point), `Stand ${id} must be inside the chart`);
    const supplied = registration.stand_positions[id];
    assert.deepEqual(point, {x: supplied.x, y: supplied.y, inset: !!supplied.inset});
  }
  assert.equal(M.standPosition({stand_id: 'FAKE'}, registration), null);
});

test('chart clipping excludes off-chart and invalid positions and allows an explicit glyph margin', () => {
  assert.equal(M.inBounds({x: 0, y: 0}), true);
  assert.equal(M.inBounds({x: M.WIDTH, y: M.HEIGHT}), true);
  assert.equal(M.inBounds({x: -1, y: 1}), false);
  assert.equal(M.inBounds({x: M.WIDTH + 1, y: 1}), false);
  assert.equal(M.inBounds({x: 1, y: M.HEIGHT + 1}), false);
  assert.equal(M.inBounds({x: 1, y: 1}, undefined, 12), false);
  assert.equal(M.inBounds({x: 12, y: 12}, undefined, 12), true);
  assert.equal(M.inBounds({x: NaN, y: 1}), false);
  assert.equal(M.inBounds(null), false);
  assert.equal(M.mapPoint(null, 28.79, registration, calibration), null);
  assert.equal(M.mapPoint(95, 28.79, registration, calibration), null);
  assert.equal(M.mapPoint(36.7, NaN, registration, calibration), null);
});

test('geographic headings are transformed through the chart and null stays directionless', () => {
  const rotated = {reference: {latitude: 36, longitude: 28}, control_points: [], triangles: [], affine: {x: [100000, 0, 0], y: [0, -100000, 0]}};
  close(M.mapHeading(36, 28, 0, rotated), 0);
  close(M.mapHeading(36, 28, 90, rotated), -90);
  close(Math.abs(M.mapHeading(36, 28, 180, rotated)), 180);
  assert.equal(M.mapHeading(36, 28, null, rotated), null);
  assert.equal(M.mapHeading(null, 28, 45, rotated), null);
  const control = registration.control_points[0];
  const heading = M.mapHeading(control.latitude, control.longitude, 0, registration, calibration);
  assert.ok(Number.isFinite(heading));
  assert.notEqual(heading, 0, 'North must not be assumed to point right on the rotated source chart');
});
