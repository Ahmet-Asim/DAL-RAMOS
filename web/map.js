/* Shared, side-effect-free chart geometry. Coordinates are chart pixels, not survey data. */
(function (root, factory) {
  const api = factory();
  if (typeof module === "object" && module.exports) module.exports = api;
  else root.DalMap = api;
})(typeof globalThis !== "undefined" ? globalThis : this, function () {
  "use strict";
  const WIDTH = 1404, HEIGHT = 1384;
  const clamp = (value, min, max) => Math.max(min, Math.min(max, value));
  const numeric = value => typeof value === "number" && Number.isFinite(value);
  const validCoordinate = (latitude, longitude) => numeric(latitude) && numeric(longitude) && Math.abs(latitude) <= 90 && Math.abs(longitude) <= 180;

  function legacyMapPoint(latitude, longitude, calibration) {
    if (!calibration || !validCoordinate(latitude, longitude)) return null;
    const dlat = latitude - calibration.reference.latitude;
    const dlon = longitude - calibration.reference.longitude;
    const model = calibration.page_points_model;
    return {
      x: calibration.scale_px_per_pdf_point * (model.x[0] * dlat + model.x[1] * dlon + model.x[2] - calibration.crop_pdf_points[0]),
      y: calibration.scale_px_per_pdf_point * (model.y[0] * dlat + model.y[1] * dlon + model.y[2] - calibration.crop_pdf_points[1])
    };
  }

  function mapPoint(latitude, longitude, registration, calibration) {
    if (!validCoordinate(latitude, longitude)) return null;
    if (!registration) return legacyMapPoint(latitude, longitude, calibration);
    const controls = registration.control_points || [];
    // Preserve the measured chart control pixels exactly, including the nine taxi endpoints.
    for (const p of controls) {
      if (Math.abs(p.latitude - latitude) < 1e-10 && Math.abs(p.longitude - longitude) < 1e-10) return {x: p.x, y: p.y};
    }
    for (const triangle of registration.triangles || []) {
      const [a, b, c] = triangle.map(index => controls[index]);
      if (!a || !b || !c) continue;
      const denominator = (b.longitude - c.longitude) * (a.latitude - c.latitude) + (c.latitude - b.latitude) * (a.longitude - c.longitude);
      if (Math.abs(denominator) < 1e-16) continue;
      const wa = ((b.longitude - c.longitude) * (latitude - c.latitude) + (c.latitude - b.latitude) * (longitude - c.longitude)) / denominator;
      const wb = ((c.longitude - a.longitude) * (latitude - c.latitude) + (a.latitude - c.latitude) * (longitude - c.longitude)) / denominator;
      const wc = 1 - wa - wb;
      if (wa >= -1e-8 && wb >= -1e-8 && wc >= -1e-8) return {x: wa * a.x + wb * b.x + wc * c.x, y: wa * a.y + wb * b.y + wc * c.y};
    }
    if (!registration.affine || !registration.reference) return null;
    const dlat = latitude - registration.reference.latitude;
    const dlon = longitude - registration.reference.longitude;
    const {x, y} = registration.affine;
    return {x: x[0] * dlat + x[1] * dlon + x[2], y: y[0] * dlat + y[1] * dlon + y[2]};
  }

  function standPosition(stand, registration) {
    const p = registration?.stand_positions?.[String(stand.stand_id)];
    return p && numeric(p.x) && numeric(p.y) ? {x: p.x, y: p.y, inset: !!p.inset} : null;
  }

  function inBounds(point, bounds = {x: 0, y: 0, width: WIDTH, height: HEIGHT}, margin = 0) {
    return !!point && numeric(point.x) && numeric(point.y) && point.x >= bounds.x + margin && point.x <= bounds.x + bounds.width - margin && point.y >= bounds.y + margin && point.y <= bounds.y + bounds.height - margin;
  }

  // Rotation for a glyph pointing along chart +x. Heading itself is geographic, clockwise from north.
  function mapHeading(latitude, longitude, heading, registration, calibration) {
    if (!numeric(heading) || !validCoordinate(latitude, longitude)) return null;
    const radians = heading * Math.PI / 180;
    const step = 0.00001;
    const origin = mapPoint(latitude, longitude, registration, calibration);
    const next = mapPoint(latitude + Math.cos(radians) * step, longitude + Math.sin(radians) * step / Math.max(0.01, Math.cos(latitude * Math.PI / 180)), registration, calibration);
    if (!origin || !next || Math.hypot(next.x - origin.x, next.y - origin.y) < 1e-10) return null;
    return Math.atan2(next.y - origin.y, next.x - origin.x) * 180 / Math.PI;
  }

  function cleanPoints(points) {
    const result = [];
    for (const point of points || []) {
      if (!Array.isArray(point) || !numeric(point[0]) || !numeric(point[1])) continue;
      const last = result[result.length - 1];
      if (!last || point[0] !== last[0] || point[1] !== last[1]) result.push([point[0], point[1]]);
    }
    return result;
  }

  function routePixels(route, standId, geometry, direction = "arrival") {
    const unavailable = reason => ({available: false, points: [], reason, source: "ESTIMATED_FROM_AIP_GEOMETRY", validated: false});
    if (!route?.found || !Array.isArray(route.nodes)) return unavailable("No backend route is available.");
    const stand = String(standId);
    const kind = ["49", "50", "51", "52", "53", "54"].includes(stand) ? "A1" : ["55", "56", "57"].includes(stand) ? "B1" : null;
    if (!kind) return unavailable("Geometry unavailable for this stand and backend path.");
    const expected = kind === "A1" ? ["RWY_F", "F_B1", "F_A1", "APRON_A1", "STAND_" + stand] : ["RWY_F", "F_B1", "APRON_B1", "STAND_" + stand];
    if (direction === "departure") expected.reverse();
    if (route.nodes.length !== expected.length || expected.some((node, index) => node !== route.nodes[index])) return unavailable("Geometry unavailable for the selected backend path.");
    const runway = geometry?.[kind]?.runway;
    const branch = geometry?.[kind]?.stands?.[stand];
    if (!runway?.length || !branch?.length) return unavailable("Geometry asset unavailable.");
    // Join the complete paths and only remove identical neighbours. B1's 5 px connector is real in the source asset.
    const points = cleanPoints([...runway, ...branch]);
    if (direction === "departure") points.reverse();
    return {available: true, points, reason: null, source: "ESTIMATED_FROM_AIP_GEOMETRY", validated: false};
  }

  function routeLength(points) {
    return cleanPoints(points).reduce((sum, point, i, all) => i ? sum + Math.hypot(point[0] - all[i - 1][0], point[1] - all[i - 1][1]) : 0, 0);
  }

  function pointOnRoute(points, progress) {
    const path = cleanPoints(points);
    if (!path.length) return null;
    if (path.length === 1) return {x: path[0][0], y: path[0][1], angle: null};
    const target = routeLength(path) * clamp(numeric(progress) ? progress : 0, 0, 1);
    let distance = 0;
    for (let i = 1; i < path.length; i++) {
      const [x1, y1] = path[i - 1], [x2, y2] = path[i];
      const length = Math.hypot(x2 - x1, y2 - y1);
      if (distance + length >= target || i === path.length - 1) {
        const t = clamp((target - distance) / length, 0, 1);
        return {x: x1 + (x2 - x1) * t, y: y1 + (y2 - y1) * t, angle: Math.atan2(y2 - y1, x2 - x1) * 180 / Math.PI};
      }
      distance += length;
    }
    return null;
  }

  function routeArrows(points, spacing = 85) {
    const total = routeLength(points);
    if (!total || !numeric(spacing) || spacing <= 0) return [];
    const arrows = [];
    for (let distance = Math.min(spacing / 2, total / 2); distance < total; distance += spacing) arrows.push(pointOnRoute(points, distance / total));
    return arrows;
  }

  function flightProgress(flight, state, simulationMinutes, arrivalTaxiMinutes = 5, departureTaxiMinutes = 5) {
    if (!numeric(simulationMinutes)) return null;
    const arrival = Number(flight.arrival_min ?? flight.arrival);
    const departure = Number(flight.departure_min ?? flight.departure);
    if (state === "ARRIVING" || state === "TAXIING_TO_STAND") return Number.isFinite(arrival) ? clamp((simulationMinutes - arrival) / arrivalTaxiMinutes, 0, 1) : null;
    if (state === "PARKED" || state === "READY_FOR_DEPARTURE") return 1;
    if (state === "TAXIING_TO_RUNWAY") return Number.isFinite(departure) ? clamp((simulationMinutes - departure) / departureTaxiMinutes, 0, 1) : null;
    return null;
  }

  return {WIDTH, HEIGHT, clamp, validCoordinate, legacyMapPoint, mapPoint, mapHeading, standPosition, inBounds, cleanPoints, routePixels, routeLength, pointOnRoute, routeArrows, flightProgress};
});
