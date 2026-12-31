"use strict";

// Simulation snapshots and live aircraft are intentionally separate data sources.
const M = window.DalMap;
let APP_MODE = new URLSearchParams(window.location.search).get("mode") === "live" ? "live" : "simulation";
let F = [], A = [], E = [], R = [], STANDS = [], S = {};
let CAL = null, REGISTRATION = null, TAXIWAY_GEOMETRY = {};
let selectedFlight = null, selectedStand = null, selectedLive = null, routeDirection = "arrival";
let snapshotFresh = false, snapshotError = "", liveError = "", assetsError = "";
let pollTimer = null, activeRefresh = null, failures = 0, operationBusy = false;
let lastSnapshotAt = null;
let view = {x: 0, y: 0, width: M.WIDTH, height: M.HEIGHT};
window.live = {};
window.liveAircraft = null;
const $ = id => document.getElementById(id);
const escapeHtml = value => String(value ?? "").replace(/[&<>"']/g, character => ({"&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;"}[character]));
const formatNumber = (value, digits = 0) => typeof value === "number" && Number.isFinite(value) ? value.toLocaleString("en-GB", {maximumFractionDigits: digits}) : "—";

function tm(minutes) {
  if (minutes == null || !Number.isFinite(Number(minutes))) return "—";
  const value = Number(minutes);
  const day = Math.floor(value / 1440);
  return String(Math.floor(value / 60) % 24).padStart(2, "0") + ":" + String(value % 60).padStart(2, "0") + (day ? ` +${day}d` : "");
}

async function requestJson(path, options = {}, timeoutMs = 10000) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const response = await fetch(path, {...options, signal: controller.signal, cache: "no-store"});
    const text = await response.text();
    let payload;
    try { payload = JSON.parse(text); }
    catch (_) { throw new Error(`HTTP ${response.status}: invalid JSON from ${path}`); }
    if (!response.ok) {
      const error = new Error(`HTTP ${response.status}: ${payload.error || payload.detail || response.statusText}`);
      error.detail = payload;
      throw error;
    }
    return payload;
  } catch (error) {
    if (error.name === "AbortError") throw new Error(`Request timed out after ${timeoutMs / 1000}s: ${path}`);
    throw error;
  } finally { clearTimeout(timer); }
}

// Static assets are loaded once per page, independent from operational polling.
const assetPromise = Promise.allSettled([
  requestJson("/assets/ltbs_prkg_calibration.json"),
  requestJson("/assets/chart_registration.json"),
  requestJson("/assets/taxiway_geometry.json")
]).then(results => {
  CAL = results[0].status === "fulfilled" ? results[0].value : null;
  REGISTRATION = results[1].status === "fulfilled" ? results[1].value : null;
  TAXIWAY_GEOMETRY = results[2].status === "fulfilled" ? results[2].value : {};
  const errors = results.filter(result => result.status === "rejected").map(result => result.reason.message);
  assetsError = errors.join(" · ");
  renderAll();
});

function assignmentFor(flight) { return A.find(item => item.flight_number === flight); }
function standFor(id) { return STANDS.find(item => String(item.stand_id) === String(id)); }
function stateFor(flight) { return flight.state || (window.live.flights || []).find(item => item.flight === flight.flight_number)?.state || "UNKNOWN"; }
function simulationMinutes() {
  if (Number.isFinite(window.live.simulation_minutes)) return window.live.simulation_minutes;
  const [hours, minutes] = String(window.live.simulation_time || "").split(":").map(Number);
  return Number.isFinite(hours) && Number.isFinite(minutes) ? hours * 60 + minutes : null;
}

function consumeSnapshot(data) {
  if (!data || !Array.isArray(data.flights) || !Array.isArray(data.assignments) || !Array.isArray(data.stands) || !data.status) throw new Error("Invalid operational snapshot: required data is missing.");
  // Assign all fields together only after a complete response passes validation.
  F = data.flights;
  A = data.assignments;
  E = data.events || [];
  R = data.runs || [];
  STANDS = data.stands;
  S = data.status;
  window.live = data.live || {};
  snapshotFresh = true;
  snapshotError = "";
  lastSnapshotAt = new Date();
  if (!F.some(flight => flight.flight_number === selectedFlight)) {
    const first = F.find(flight => ["ARRIVING", "TAXIING_TO_STAND"].includes(stateFor(flight))) || F.find(flight => assignmentFor(flight.flight_number)) || F[0];
    selectedFlight = first?.flight_number || null;
  }
}

function liveUsable() {
  const data = window.liveAircraft;
  return !liveError && !!data && data.available === true && !data.stale && !data.error && ["LIVE", "EMPTY"].includes(data.status);
}

function liveErrorMessage() {
  const error = window.liveAircraft?.error;
  return liveError || (typeof error === "string" ? error : error?.message || "");
}

function liveStatusText() {
  if (liveError) return "LIVE API UNAVAILABLE";
  const data = window.liveAircraft;
  if (!data) return "CONNECTING TO LIVE API";
  if (data.stale) return "STALE LIVE DATA";
  if (data.status === "RATE_LIMITED") return "LIVE RATE LIMITED";
  if (data.status === "UNAVAILABLE" || data.error || !data.available) return data.auth_mode === "configuration_error" ? "LIVE CONFIGURATION ERROR" : "LIVE API UNAVAILABLE";
  if (data.status === "EMPTY") return "NO LIVE AIRCRAFT DETECTED";
  return data.aircraft?.length ? "LIVE DATA" : "NO LIVE AIRCRAFT DETECTED";
}

function liveChartPoint(aircraft) {
  if (aircraft.position_valid === false || !REGISTRATION) return null;
  const point = M.mapPoint(aircraft.latitude, aircraft.longitude, REGISTRATION, CAL);
  return M.inBounds(point, undefined, 12) ? point : null;
}

function utcTime(timestamp) {
  return typeof timestamp === "number" && Number.isFinite(timestamp) ? new Date(timestamp * 1000).toLocaleTimeString("en-GB", {timeZone: "UTC"}) + " UTC" : "Unknown";
}

function contactTime(aircraft) {
  if (typeof aircraft.last_contact !== "number" || !Number.isFinite(aircraft.last_contact)) return "Unknown";
  const age = Math.max(0, Math.floor(Date.now() / 1000 - aircraft.last_contact));
  return `${utcTime(aircraft.last_contact)} · ${age < 3600 ? `${age}s ago` : `${Math.floor(age / 60)}m ago`}`;
}

function renderHealth() {
  const simulation = APP_MODE === "simulation";
  const infeasible = simulation && snapshotFresh && S.latest_run?.feasible === false;
  $("simulationMode").classList.toggle("active", simulation);
  $("liveMode").classList.toggle("active", !simulation);
  $("simulationMode").setAttribute("aria-pressed", String(simulation));
  $("liveMode").setAttribute("aria-pressed", String(!simulation));
  document.querySelectorAll(".simulation-only").forEach(element => { element.hidden = !simulation; });
  document.querySelectorAll(".live-only").forEach(element => { element.hidden = simulation; });
  document.body.dataset.mode = APP_MODE;
  $("liveStatus").textContent = simulation ? snapshotFresh ? infeasible ? "NO FEASIBLE PLAN" : "SIMULATION CONNECTED" : "SIMULATION UNAVAILABLE" : liveStatusText();
  $("liveStatus").classList.toggle("warning", simulation ? !snapshotFresh || infeasible : !!liveError || !!window.liveAircraft?.stale || !!window.liveAircraft?.error);
  $("simulationClock").textContent = simulation && snapshotFresh ? window.live.simulation_time || "—" : "";
  $("runway").textContent = simulation ? snapshotFresh ? `RWY ${window.live.selected_runway || S.latest_run?.runway || "—"}` : "RWY —" : "OPENSKY";
  $("radarRunway").textContent = simulation ? $("runway").textContent : "GEOGRAPHIC POSITIONS";
  const message = simulation ? snapshotError : liveErrorMessage();
  $("connectionMessage").hidden = !(message || assetsError || infeasible);
  $("connectionMessage").textContent = [infeasible && "NO FEASIBLE PLAN · Flights are unassigned. Review stand availability and blocked taxiways; simulation controls remain available for recovery.", message && `${simulation ? "Simulation snapshot" : "Live API"}: ${message}. Retrying automatically.`, assetsError && `Map assets: ${assetsError}`].filter(Boolean).join(" ");
  $("modeExplanation").textContent = simulation
    ? "SIMULATION · Stand state, assignments and routes come from one saved backend snapshot."
    : "LIVE · OpenSky position observations only. Simulation assignments, costs and controls are hidden; stand occupancy is not supplied by this source.";
  $("mapDataNote").textContent = simulation
    ? "Provisional chart geometry · ESTIMATED_FROM_AIP_GEOMETRY · Not validated for navigation. Inset stand positions are shown in their chart panels."
    : "Provisional geographic chart registration · Not validated for navigation. Aircraft outside chart bounds are omitted; inset panels do not show geographic aircraft positions.";
  $("standLegend").hidden = !simulation;
  $("liveLegend").hidden = simulation;
  $("snapshotUpdated").textContent = snapshotFresh && lastSnapshotAt ? `Snapshot ${lastSnapshotAt.toLocaleTimeString("en-GB")}` : "Snapshot unavailable";
  document.querySelectorAll(".operations-panel button, .operations-panel input, .operations-panel select").forEach(element => { element.disabled = !simulation || !snapshotFresh || operationBusy; });
}

function metricData() {
  $("flightCount").textContent = snapshotFresh ? S.flights ?? F.length : "—";
  $("assignmentCount").textContent = snapshotFresh ? S.assignments ?? A.length : "—";
  $("eventCount").textContent = snapshotFresh ? S.events ?? E.length : "—";
  $("totalCost").textContent = snapshotFresh && S.latest_run?.feasible !== false ? formatNumber(S.latest_run?.total_cost, 2) : "—";
  $("runId").textContent = snapshotFresh && S.latest_run ? `#${S.latest_run.id}` : "—";
}

function selectedRoute() {
  const assignment = assignmentFor(selectedFlight);
  const route = assignment?.[routeDirection + "_route"];
  return {assignment, route, geometry: M.routePixels(route, assignment?.stand_id, TAXIWAY_GEOMETRY, routeDirection)};
}

function renderMap() {
  if (!$("mapOverlay")) return;
  const simulation = APP_MODE === "simulation";
  const fragments = [];
  if (simulation && snapshotFresh) {
    const {geometry} = selectedRoute();
    if (geometry.available) {
      const points = geometry.points.map(point => point.join(",")).join(" ");
      fragments.push(`<polyline points="${points}" class="flight-route-halo"/><polyline points="${points}" class="flight-route ${routeDirection}" data-direction="${routeDirection}"/>`);
      for (const arrow of M.routeArrows(geometry.points)) fragments.push(`<path d="M-9,-6 L1,0 L-9,6" class="route-arrow ${routeDirection}" transform="translate(${arrow.x} ${arrow.y}) rotate(${arrow.angle})"/>`);
    }
  }
  for (const stand of STANDS) {
    const position = M.standPosition(stand, REGISTRATION);
    if (!M.inBounds(position)) continue;
    const id = String(stand.stand_id);
    const state = simulation && snapshotFresh ? stand.status : "UNKNOWN";
    const active = selectedStand === id || (simulation && snapshotFresh && String(assignmentFor(selectedFlight)?.stand_id) === id);
    const assigned = simulation && snapshotFresh ? (stand.assigned_flights || []).join(", ") : "";
    fragments.push(`<g class="stand-marker${active ? " selected" : ""}" data-stand="${escapeHtml(id)}" tabindex="0" role="button" aria-label="Stand ${escapeHtml(id)}, ${escapeHtml(state)}${assigned ? ", " + escapeHtml(assigned) : ""}" transform="translate(${position.x} ${position.y})"><title>Stand ${escapeHtml(id)} · ${escapeHtml(state)}${assigned ? " · " + escapeHtml(assigned) : ""}${position.inset ? " · chart inset" : ""}</title><circle r="${active ? 11 : 7}" class="airport-marker ${escapeHtml(String(state).toLowerCase())}"/><text x="10" y="5" class="marker-text">${escapeHtml(id)}</text></g>`);
  }
  if (simulation && snapshotFresh) {
    for (const flight of F) {
      const state = stateFor(flight);
      const progress = M.flightProgress(flight, state, simulationMinutes());
      if (progress == null) continue;
      const assignment = assignmentFor(flight.flight_number);
      if (!assignment) continue;
      const direction = state === "TAXIING_TO_RUNWAY" ? "departure" : "arrival";
      const geometry = M.routePixels(assignment[direction + "_route"], assignment.stand_id, TAXIWAY_GEOMETRY, direction);
      let position;
      if (["PARKED", "READY_FOR_DEPARTURE"].includes(state)) position = M.standPosition(standFor(assignment.stand_id) || {}, REGISTRATION);
      else position = geometry.available ? M.pointOnRoute(geometry.points, progress) : null;
      if (!M.inBounds(position)) continue;
      const selected = flight.flight_number === selectedFlight;
      const icon = position.angle == null ? '<circle r="6" class="aircraft-dot"/>' : `<path d="M12,0 L-8,-7 L-3,0 L-8,7 Z" class="aircraft-dot" transform="rotate(${position.angle})"/>`;
      fragments.push(`<g class="simulation-aircraft${selected ? " selected" : ""}" data-flight="${escapeHtml(flight.flight_number)}" transform="translate(${position.x} ${position.y})"><title>${escapeHtml(flight.flight_number)} · ${escapeHtml(state)}</title>${icon}<text x="13" y="-11" class="aircraft-label">${escapeHtml(flight.flight_number)}</text></g>`);
    }
  } else if (!simulation) {
    const data = window.liveAircraft;
    if (liveUsable()) {
      for (const aircraft of data.aircraft || []) {
        const position = liveChartPoint(aircraft);
        if (!position) continue;
        const angle = M.mapHeading(aircraft.latitude, aircraft.longitude, aircraft.heading, REGISTRATION, CAL);
        const id = aircraft.icao24;
        const icon = angle == null ? '<circle r="8" class="live-aircraft-icon"/>' : `<path d="M13,0 L-9,-8 L-4,0 L-9,8 Z" class="live-aircraft-icon" transform="rotate(${angle})"/>`;
        // Only the glyph rotates: the callsign stays horizontal and readable.
        fragments.push(`<g class="live-aircraft${selectedLive === id ? " selected" : ""}" data-live="${escapeHtml(id)}" transform="translate(${position.x} ${position.y})"><title>${escapeHtml(aircraft.callsign || id)} · ${angle == null ? "true track unavailable" : `${aircraft.heading}° true track`}</title>${icon}<text x="14" y="-10" class="live-aircraft-label">${escapeHtml(aircraft.callsign || id)}</text></g>`);
      }
    }
  }
  $("mapOverlay").innerHTML = fragments.join("");
  $("mapOverlay").classList.toggle("stale", simulation && !snapshotFresh);
  renderRouteSummary();
}

function renderRouteSummary() {
  $("routeControls").hidden = APP_MODE !== "simulation";
  $("arrivalRoute").classList.toggle("active", routeDirection === "arrival");
  $("departureRoute").classList.toggle("active", routeDirection === "departure");
  $("arrivalRoute").setAttribute("aria-pressed", String(routeDirection === "arrival"));
  $("departureRoute").setAttribute("aria-pressed", String(routeDirection === "departure"));
  if (APP_MODE !== "simulation") {
    $("routeSummary").textContent = "Live observations do not provide taxi routes or stand assignments.";
    return;
  }
  if (!snapshotFresh) { $("routeSummary").textContent = "Route hidden while the simulation snapshot is unavailable."; return; }
  const {assignment, route, geometry} = selectedRoute();
  if (!assignment) { $("routeSummary").textContent = "Select an assigned flight to view its backend route."; return; }
  $("routeSummary").innerHTML = `<strong>${escapeHtml(selectedFlight)} · Stand ${escapeHtml(assignment.stand_id)} · ${routeDirection === "arrival" ? "Arrival → stand" : "Departure → runway"}</strong><span>${geometry.available ? "Provisional geometry · directional arrows follow the selected path." : escapeHtml(geometry.reason)}</span><code>${escapeHtml(route?.nodes?.join(" → ") || "No backend path")}</code>`;
}

function setRouteDirection(direction) {
  if (!["arrival", "departure"].includes(direction)) return;
  routeDirection = direction;
  renderMap();
  renderDetail();
}

function detail(index) { if (F[index]) selectFlight(F[index].flight_number); }
function selectFlight(id) {
  selectedFlight = id;
  selectedStand = null;
  board();
  renderDetail();
  renderMap();
  renderStands();
}

function detailBox(label, value) {
  return `<div class="detail-box"><span class="detail-label">${escapeHtml(label)}</span><span class="detail-value">${escapeHtml(value ?? "—")}</span></div>`;
}

function renderDetail() {
  if (APP_MODE === "live") { renderLiveDetail(); return; }
  const flight = snapshotFresh ? F.find(item => item.flight_number === selectedFlight) : null;
  $("detailHint").textContent = flight?.flight_number || "Select a flight";
  $("flightDetail").classList.toggle("empty", !flight);
  if (!flight) { $("flightDetail").textContent = snapshotFresh ? "Select a flight from the board." : "Current flight detail unavailable. Reconnecting to the backend."; return; }
  const assignment = assignmentFor(flight.flight_number);
  const route = assignment?.[routeDirection + "_route"];
  $("flightDetail").innerHTML = `<div class="detail">${[
    ["Flight / airline", `${flight.flight_number} · ${flight.airline || "—"}`],
    ["Aircraft", flight.aircraft_type],
    ["Backend state", stateFor(flight)],
    ["Stand", assignment?.stand_id],
    ["Arrival / departure", `${tm(flight.arrival_min)} / ${tm(flight.departure_min)}`],
    ["Applied delay", `${flight.delay_minutes || 0} min`],
    ["Operational cost (units)", formatNumber(assignment?.cost, 2)],
    ["Estimated round trip", assignment?.estimated_round_trip_m == null ? "Unavailable" : `${formatNumber(assignment.estimated_round_trip_m, 1)} m`],
    ["Selected leg / cost", `${routeDirection} / ${formatNumber(route?.operational_cost, 2)} units`],
    ["Estimated leg distance", route?.estimated_physical_distance_m == null ? "Unavailable" : `${formatNumber(route.estimated_physical_distance_m, 1)} m`]
  ].map(item => detailBox(...item)).join("")}</div><div class="route-evidence"><span class="badge provisional">PROVISIONAL · GEOMETRY NOT VALIDATED</span><p><strong>Route status:</strong> ${escapeHtml(assignment?.route_status || "UNASSIGNED")}</p><p><strong>Geometry source:</strong> ${escapeHtml(assignment?.geometry_source || route?.geometry_source || "Unavailable")}</p><p><strong>Evidence:</strong> ${escapeHtml((route?.evidence_sources || assignment?.evidence_sources || []).join(" · ") || "No evidence supplied")}</p></div>`;
}

function board() {
  if (APP_MODE === "live") { liveBoard(); return; }
  $("flightHead").innerHTML = "<tr><th>Flight</th><th>Arrival</th><th>Departure</th><th>Stand</th><th>Backend state</th><th>Route</th></tr>";
  $("boardStatus").textContent = snapshotFresh ? S.latest_run?.feasible === false ? "NO FEASIBLE PLAN · UNASSIGNED" : "SIMULATION SNAPSHOT" : "SNAPSHOT UNAVAILABLE";
  if (!snapshotFresh || !F.length) {
    $("flightRows").innerHTML = `<tr><td colspan="6" class="empty">${snapshotFresh ? "No scheduled simulation flights." : "Backend unavailable. Retrying automatically."}</td></tr>`;
    return;
  }
  $("flightRows").innerHTML = F.map(flight => {
    const assignment = assignmentFor(flight.flight_number);
    return `<tr class="${selectedFlight === flight.flight_number ? "selected-row" : ""}" data-flight="${escapeHtml(flight.flight_number)}" tabindex="0" aria-selected="${selectedFlight === flight.flight_number}"><td><strong>${escapeHtml(flight.flight_number)}</strong><small>${escapeHtml(flight.airline)}</small></td><td>${tm(flight.arrival_min)}</td><td>${tm(flight.departure_min)}</td><td>${escapeHtml(assignment?.stand_id || "—")}</td><td><span class="state-text">${escapeHtml(stateFor(flight))}</span></td><td><span class="badge provisional">${escapeHtml(assignment?.route_status || "UNASSIGNED")}</span></td></tr>`;
  }).join("");
}

function renderStands() {
  const simulation = APP_MODE === "simulation";
  const search = $("standSearch").value.trim().toLowerCase();
  const status = $("standFilter").value;
  const visible = STANDS.filter(stand => {
    const text = [stand.stand_id, stand.apron_id, ...(simulation && snapshotFresh ? stand.assigned_flights || [] : [])].join(" ").toLowerCase();
    return text.includes(search) && (!status || stand.status === status);
  });
  $("standCount").textContent = `${visible.length} / ${STANDS.length} PARKING POSITIONS`;
  $("standFilter").disabled = !simulation || !snapshotFresh;
  $("standStateNote").textContent = simulation ? snapshotFresh ? "Status and assigned flights are read from the complete backend stand inventory." : "Stand states unavailable; chart positions remain visible." : "Chart inventory only. Live stand occupancy and assignments are unavailable from OpenSky.";
  $("standRows").innerHTML = visible.length ? visible.map(stand => {
    const id = String(stand.stand_id);
    const current = simulation && snapshotFresh;
    const position = M.standPosition(stand, REGISTRATION);
    const state = current ? stand.status : "UNKNOWN";
    return `<tr data-stand="${escapeHtml(id)}" class="${selectedStand === id ? "selected-row" : ""}" tabindex="0"><td><strong>${escapeHtml(id)}</strong>${position?.inset ? '<small>Chart inset</small>' : ""}</td><td><span class="stand-state ${escapeHtml(String(state).toLowerCase())}">${escapeHtml(state)}</span></td><td>${escapeHtml(current ? (stand.assigned_flights || []).join(", ") || "—" : "—")}</td><td>${escapeHtml(current ? (stand.occupied_by || []).join(", ") || "—" : "—")}</td><td>${escapeHtml(stand.apron_id)}</td><td>${stand.routable ? "Graph connected" : "No graph route"}</td></tr>`;
  }).join("") : '<tr><td colspan="6" class="empty">No matching parking positions.</td></tr>';
  renderStandDetail();
}

function selectStand(id) {
  selectedStand = String(id);
  $("standInput").value = id;
  renderMap();
  renderStands();
}

function renderStandDetail() {
  const stand = standFor(selectedStand);
  if (!stand) { $("standDetail").innerHTML = "Select a map marker or inventory row to inspect a parking position."; return; }
  const current = APP_MODE === "simulation" && snapshotFresh;
  const position = M.standPosition(stand, REGISTRATION);
  $("standDetail").innerHTML = `<strong>Stand ${escapeHtml(stand.stand_id)} · ${escapeHtml(current ? stand.status : "OCCUPANCY UNKNOWN")}</strong><span>${escapeHtml(stand.apron_id)} · ${escapeHtml((stand.allowed_aircraft_types || []).join?.(", ") || stand.allowed_aircraft_types || "—")}</span><span>Coordinates: ${formatNumber(stand.latitude, 6)}, ${formatNumber(stand.longitude, 6)}${position?.inset ? " · displayed in chart inset" : ""}</span><span>Assigned: ${escapeHtml(current ? (stand.assigned_flights || []).join(", ") || "None" : "Unavailable in live mode")} · Occupied by: ${escapeHtml(current ? (stand.occupied_by || []).join(", ") || "None" : "Unknown")}</span><span>Source: ${escapeHtml(stand.source || "Backend stand inventory")} · ${stand.routable ? "Taxi graph connected" : "No taxi graph connection supplied"}</span>`;
}

function events() {
  $("events").innerHTML = !snapshotFresh ? '<p class="empty">Current events unavailable.</p>' : E.length ? E.map(event => `<div class="event"><strong>${escapeHtml(event.event_type)}</strong><div>${escapeHtml(event.description)}</div><small>${escapeHtml(event.created_at)}</small></div>`).join("") : '<p class="empty">No operational events yet.</p>';
}

function runs() {
  $("runRows").innerHTML = snapshotFresh && R.length ? R.map(run => `<tr><td>#${escapeHtml(run.id)}</td><td>RWY ${escapeHtml(run.runway)}</td><td>${run.feasible === false ? "NO FEASIBLE PLAN" : formatNumber(run.total_cost, 2)}</td><td>${escapeHtml(run.created_at)}</td></tr>`).join("") : '<tr><td colspan="4" class="empty">No current optimization history.</td></tr>';
}

function renderOperationFlights() {
  const select = $("operationFlight");
  const current = select.value;
  const values = F.map(flight => flight.flight_number);
  if (Array.from(select.options, option => option.value).join("|") !== values.join("|")) select.innerHTML = values.map(value => `<option value="${escapeHtml(value)}">${escapeHtml(value)}</option>`).join("");
  if (values.includes(current)) select.value = current;
}

function liveBoard() {
  $("flightHead").innerHTML = "<tr><th>Callsign</th><th>Altitude</th><th>Speed</th><th>ICAO24</th><th>Status</th><th>Track / heading</th><th>Last contact</th></tr>";
  $("boardStatus").textContent = liveStatusText();
  const data = window.liveAircraft;
  const aircraft = liveUsable() ? data.aircraft || [] : [];
  if (!aircraft.length) {
    const message = liveErrorMessage() ? `${liveStatusText()} — ${liveErrorMessage()}` : data?.stale ? "STALE LIVE DATA — markers hidden until a fresh response arrives." : data?.status === "EMPTY" ? "NO LIVE AIRCRAFT DETECTED — API connected; no observations in the requested area." : data ? liveStatusText() : "Connecting to the OpenSky API…";
    $("flightRows").innerHTML = `<tr><td colspan="7" class="empty">${escapeHtml(message)}</td></tr>`;
  } else {
    $("flightRows").innerHTML = aircraft.map(item => {
      const altitude = item.altitude ?? item.baro_altitude ?? item.geo_altitude;
      const positionNote = liveChartPoint(item) ? "On chart" : item.position_valid === false || !M.validCoordinate(item.latitude, item.longitude) ? "Position unavailable" : "Outside chart";
      return `<tr data-live="${escapeHtml(item.icao24)}" class="${selectedLive === item.icao24 ? "selected-row" : ""}" tabindex="0"><td><strong>${escapeHtml(item.callsign || item.icao24)}</strong><small>${positionNote}</small></td><td>${altitude == null ? "—" : formatNumber(altitude * 3.28084) + " ft"}</td><td>${item.velocity == null ? "—" : formatNumber(item.velocity * 1.94384) + " kt"}</td><td>${escapeHtml(item.icao24)}</td><td>${item.on_ground === true ? "GROUND" : item.on_ground === false ? "AIRBORNE" : "UNKNOWN"}</td><td>${item.heading == null ? "—" : formatNumber(item.heading) + "° true"}</td><td>${utcTime(item.last_contact)}</td></tr>`;
    }).join("");
  }
  renderLiveMetrics();
}

function renderLiveMetrics() {
  const data = window.liveAircraft;
  const usable = liveUsable();
  const aircraft = usable ? data.aircraft : [];
  const mapped = aircraft.filter(item => liveChartPoint(item)).length;
  $("liveAircraftCount").textContent = usable ? aircraft.length : "—";
  $("liveMappedCount").textContent = usable ? mapped : "—";
  $("liveApiState").textContent = liveStatusText();
  $("liveSource").textContent = data?.source || "OPENSKY";
  $("liveUpdated").textContent = data?.timestamp == null ? "—" : utcTime(data.timestamp);
  const backoff = Number(data?.retry_after_seconds) > 0 ? ` · API retry window ${Math.ceil(data.retry_after_seconds)}s` : "";
  $("liveMetadata").textContent = data ? `Source: ${data.source || "OPENSKY"} · ${data.auth_mode || "unknown"} · ${data.stale ? "STALE" : data.available ? "available" : "unavailable"} · Last successful observation: ${utcTime(data.last_success_at)} · ${Number(data.dropped_states) || 0} rejected records${backoff}. State vectors do not provide airline schedules, delays or stand occupancy.` : "Waiting for the first live API response.";
  $("liveMapStatus").hidden = APP_MODE !== "live";
  $("liveMapStatus").textContent = !usable ? "Live map unavailable until a fresh API response arrives." : aircraft.length === 0 ? "NO LIVE AIRCRAFT DETECTED · API connected." : mapped === 0 ? `${aircraft.length} area observation${aircraft.length === 1 ? "" : "s"}; none can be plotted on this chart. See the table for positions outside the chart or missing coordinates.` : `${mapped} on chart / ${aircraft.length} area observation${aircraft.length === 1 ? "" : "s"}. Remaining observations stay in the table.`;
}

function liveDetail(index) {
  const aircraft = window.liveAircraft?.aircraft?.[index];
  if (aircraft) selectLiveAircraft(aircraft.icao24);
}

function selectLiveAircraft(id) { selectedLive = id; liveBoard(); renderLiveDetail(); renderMap(); }
function renderLiveDetail() {
  const aircraft = liveUsable() ? window.liveAircraft.aircraft.find(item => item.icao24 === selectedLive) : null;
  $("detailHint").textContent = aircraft?.callsign || aircraft?.icao24 || "Live aircraft";
  $("flightDetail").classList.toggle("empty", !aircraft);
  if (!aircraft) { $("flightDetail").textContent = "Select a live observation to inspect its source fields. Simulation flights are excluded from this view."; return; }
  const point = liveChartPoint(aircraft);
  const altitude = aircraft.altitude ?? aircraft.baro_altitude ?? aircraft.geo_altitude;
  $("flightDetail").innerHTML = `<div class="detail">${[
    ["Callsign / ICAO24", `${aircraft.callsign || "—"} / ${aircraft.icao24}`],
    ["Origin country", aircraft.origin_country],
    ["Altitude", altitude == null ? "Unknown" : `${formatNumber(altitude * 3.28084)} ft`],
    ["Ground speed", aircraft.velocity == null ? "Unknown" : `${formatNumber(aircraft.velocity * 1.94384)} kt`],
    ["Track / heading (true track)", aircraft.heading == null ? "Unknown — neutral marker" : `${formatNumber(aircraft.heading)}° true`],
    ["Surface state", aircraft.on_ground === true ? "GROUND" : aircraft.on_ground === false ? "AIRBORNE" : "UNKNOWN"],
    ["Latitude / longitude", `${formatNumber(aircraft.latitude, 6)} / ${formatNumber(aircraft.longitude, 6)}`],
    ["Chart marker", point ? "Inside chart bounds" : "Outside chart or invalid position"],
    ["Last contact", contactTime(aircraft)],
    ["Position timestamp", utcTime(aircraft.time_position)]
  ].map(item => detailBox(...item)).join("")}</div><p class="route-evidence">OpenSky observation. No stand assignment, taxi route, schedule or delay is inferred.</p>`;
}

function renderAll() {
  renderHealth(); metricData(); board(); renderDetail(); renderMap(); renderStands();
  if (APP_MODE === "simulation") { events(); runs(); renderOperationFlights(); }
}

function setMode(mode) {
  if (!["simulation", "live"].includes(mode)) return;
  APP_MODE = mode;
  failures = 0;
  $("standFilter").value = "";
  const url = new URL(window.location.href);
  if (mode === "live") url.searchParams.set("mode", "live"); else url.searchParams.delete("mode");
  window.history.replaceState(null, "", url);
  clearTimeout(pollTimer);
  renderAll();
  if (activeRefresh) activeRefresh.finally(() => { clearTimeout(pollTimer); pollTimer = setTimeout(refresh, 0); });
  else refresh();
}

async function refresh() {
  if (activeRefresh || operationBusy) return activeRefresh;
  clearTimeout(pollTimer);
  const mode = APP_MODE;
  activeRefresh = (async () => {
    try {
      if (mode === "simulation") consumeSnapshot(await requestJson("/api/snapshot"));
      else {
        if (!STANDS.length) {
          try { consumeSnapshot(await requestJson("/api/snapshot")); }
          catch (_) { /* An unavailable simulation snapshot must not suppress the separate live source. */ }
        }
        const data = await requestJson("/api/live-aircraft", {}, 16000);
        if (!data || !Array.isArray(data.aircraft) || typeof data.available !== "boolean" || !["LIVE", "EMPTY", "UNAVAILABLE", "RATE_LIMITED"].includes(data.status)) throw new Error("Invalid live aircraft response.");
        window.liveAircraft = data;
        liveError = "";
        if (!data.aircraft.some(item => item.icao24 === selectedLive)) selectedLive = data.aircraft[0]?.icao24 || null;
      }
      if (mode === "live" && (window.liveAircraft?.available === false || window.liveAircraft?.stale)) failures++;
      else failures = 0;
    } catch (error) {
      failures++;
      if (mode === "simulation") { snapshotFresh = false; snapshotError = error.message; }
      else { liveError = error.message; window.liveAircraft = null; }
    } finally {
      activeRefresh = null;
      renderAll();
      const data = APP_MODE === "live" ? window.liveAircraft : null;
      const base = APP_MODE === "simulation" ? 2000 : Math.max(1000, Number(data?.poll_seconds || 30) * 1000);
      const retry = Math.max(0, Number(data?.retry_after_seconds) || 0) * 1000;
      const backoff = Math.min(120000, base * Math.pow(2, Math.min(failures, 4)));
      // Server rate-limit / polling windows are minimum waits; never retry earlier.
      const delay = mode !== APP_MODE ? 0 : Math.max(base, retry, backoff);
      if (!operationBusy) pollTimer = setTimeout(refresh, delay);
    }
  })();
  return activeRefresh;
}

async function postOperation(path, payload) {
  if (APP_MODE !== "simulation" || !snapshotFresh || operationBusy) return;
  operationBusy = true;
  clearTimeout(pollTimer);
  $("operationMessage").textContent = "Executing operation…";
  $("operationMessage").className = "operation-message";
  renderHealth();
  if (activeRefresh) await activeRefresh;
  try {
    const result = await requestJson(path, {method: "POST", headers: {"Content-Type": "application/json"}, body: JSON.stringify(payload)}, 20000);
    if (result.ok === false) { const error = new Error(result.error || "Operation failed"); error.detail = result; throw error; }
    $("operationMessage").textContent = JSON.stringify(result, null, 2);
    $("operationMessage").classList.add("success");
    $("operationResult").open = true;
  } catch (error) {
    $("operationMessage").textContent = error.detail ? JSON.stringify(error.detail, null, 2) : error.message;
    $("operationMessage").classList.add("error");
    $("operationResult").open = true;
  } finally {
    operationBusy = false;
    await refresh();
  }
}

function inputError(message) { $("operationMessage").textContent = message; $("operationMessage").className = "operation-message error"; $("operationResult").open = true; }
function resetDemo() { return postOperation("/api/operations/reset", {}); }
function closeStand() { const stand = $("standInput").value.trim(); return stand ? postOperation("/api/operations/close-stand", {stand}) : inputError("Enter a stand identifier."); }
function openStand() { const stand = $("standInput").value.trim(); return stand ? postOperation("/api/operations/open-stand", {stand}) : inputError("Enter a stand identifier."); }
function delayFlight() {
  const flight = $("operationFlight").value, minutes = Number($("delayMinutes").value);
  return flight && Number.isInteger(minutes) && minutes > 0 ? postOperation("/api/operations/delay-flight", {flight, minutes}) : inputError("Choose a flight and a positive whole number of minutes.");
}
function setTaxiway(blocked) {
  const from = $("taxiFrom").value.trim(), to = $("taxiTo").value.trim();
  return from && to ? postOperation(blocked ? "/api/operations/block-taxiway" : "/api/operations/unblock-taxiway", {from, to}) : inputError("Enter both taxiway nodes.");
}
function advanceSimulation() { const minutes = Number($("advanceMinutes").value); return Number.isInteger(minutes) && minutes > 0 ? postOperation("/api/operations/advance", {minutes}) : inputError("Enter a positive whole number of minutes."); }

function applyView() { $("mapSvg").setAttribute("viewBox", `${view.x} ${view.y} ${view.width} ${view.height}`); $("mapZoom").textContent = `${Math.round(M.WIDTH / view.width * 100)}%`; }
function fitMap() { view = {x: 0, y: 0, width: M.WIDTH, height: M.HEIGHT}; applyView(); }
function zoomMap(factor) {
  const newWidth = M.clamp(view.width / factor, M.WIDTH / 5, M.WIDTH);
  const ratio = M.HEIGHT / M.WIDTH;
  const stand = standFor(selectedStand || assignmentFor(selectedFlight)?.stand_id);
  const selected = stand ? M.standPosition(stand, REGISTRATION) : null;
  const center = selected && M.inBounds(selected, view) ? selected : {x: view.x + view.width / 2, y: view.y + view.height / 2};
  view = {width: newWidth, height: newWidth * ratio, x: M.clamp(center.x - newWidth / 2, 0, M.WIDTH - newWidth), y: M.clamp(center.y - newWidth * ratio / 2, 0, M.HEIGHT - newWidth * ratio)};
  applyView();
}
async function fullscreenMap() {
  try { if (document.fullscreenElement) await document.exitFullscreen(); else await $("radarPanel").requestFullscreen(); }
  catch (_) { $("radarPanel").classList.toggle("expanded-map"); }
}
function compactMap() { $("radarPanel").classList.toggle("compact-map"); }

function onSelect(event) {
  if (event.type === "keydown" && !["Enter", " "].includes(event.key)) return;
  const element = event.target.closest("[data-flight], [data-stand], [data-live]");
  if (!element) return;
  if (event.type === "keydown") event.preventDefault();
  if (element.dataset.flight && APP_MODE === "simulation") selectFlight(element.dataset.flight);
  else if (element.dataset.stand) selectStand(element.dataset.stand);
  else if (element.dataset.live && APP_MODE === "live") selectLiveAircraft(element.dataset.live);
}
document.addEventListener("click", onSelect);
document.addEventListener("keydown", onSelect);
$("standSearch").addEventListener("input", renderStands);
$("standFilter").addEventListener("change", renderStands);
let drag = null;
$("mapSvg").addEventListener("pointerdown", event => {
  if (event.target.closest("[data-stand], [data-flight], [data-live]") || view.width >= M.WIDTH) return;
  drag = {clientX: event.clientX, clientY: event.clientY, x: view.x, y: view.y};
  $("mapSvg").setPointerCapture(event.pointerId);
});
$("mapSvg").addEventListener("pointermove", event => {
  if (!drag) return;
  const rect = $("mapSvg").getBoundingClientRect();
  const scale = Math.min(rect.width / view.width, rect.height / view.height);
  view.x = M.clamp(drag.x - (event.clientX - drag.clientX) / scale, 0, M.WIDTH - view.width);
  view.y = M.clamp(drag.y - (event.clientY - drag.clientY) / scale, 0, M.HEIGHT - view.height);
  applyView();
});
$("mapSvg").addEventListener("pointerup", () => { drag = null; });
$("mapSvg").addEventListener("pointercancel", () => { drag = null; });
renderAll();
refresh();
