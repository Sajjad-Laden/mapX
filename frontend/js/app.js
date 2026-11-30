// MapX frontend: Leaflet map + REST client for the C++ routing backend.
(function () {
  'use strict';
  const CFG = window.MAPX_CONFIG;
  const $ = (id) => document.getElementById(id);
  const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const fmtDist = (m) => (m >= 1000 ? (m / 1000).toFixed(m >= 10000 ? 1 : 2) + ' km' : Math.round(m) + ' m');
  const fmtTime = (s) => {
    const m = Math.round(s / 60);
    if (m < 1) return '< 1 min';
    return m < 60 ? m + ' min' : Math.floor(m / 60) + ' h ' + (m % 60) + ' min';
  };
  // GeoJSON is [lon, lat]; Leaflet wants [lat, lon]. Convert in exactly one place.
  const toLatLngs = (coords) => coords.map((c) => [c[1], c[0]]);

  const STYLE = {
    shortest: { color: '#2563eb', label: 'Shortest distance' },
    fastest: { color: '#16a34a', label: 'Fastest time' },
    alternative: { color: '#ea580c', label: 'Alternative' },
  };
  const TRAFFIC_COLOR = { low: '#16a34a', medium: '#eab308', high: '#dc2626' };
  const MANEUVER = {
    depart: ['\u2191', 'Head along'], continue: ['\u2191', 'Continue on'],
    slight_left: ['\u2196', 'Bear left onto'], left: ['\u2190', 'Turn left onto'], sharp_left: ['\u21B0', 'Sharp left onto'],
    slight_right: ['\u2197', 'Bear right onto'], right: ['\u2192', 'Turn right onto'], sharp_right: ['\u21B1', 'Sharp right onto'],
    arrive: ['\u25CF', 'Arrive at your destination'],
  };

  const state = {
    map: null, points: { origin: null, dest: null }, markers: {}, layers: [], selected: null,
    pickMode: null, info: null, trafficLayer: null, trafficOn: false, seed: 42, last: null,
  };

  // ---------- Leaflet loading (local copy first, CDN as fallback) ----------
  function loadCss(href) {
    return new Promise((ok, fail) => {
      const l = document.createElement('link');
      l.rel = 'stylesheet'; l.href = href; l.onload = ok; l.onerror = fail;
      document.head.appendChild(l);
    });
  }
  function loadScript(src) {
    return new Promise((ok, fail) => {
      const s = document.createElement('script');
      s.src = src; s.onload = ok; s.onerror = fail;
      document.head.appendChild(s);
    });
  }
  async function loadLeaflet() {
    const sources = [
      ['assets/vendor/leaflet/leaflet.css', 'assets/vendor/leaflet/leaflet.js'],
      ['https://unpkg.com/leaflet@1.9.4/dist/leaflet.css', 'https://unpkg.com/leaflet@1.9.4/dist/leaflet.js'],
      ['https://cdnjs.cloudflare.com/ajax/libs/leaflet/1.9.4/leaflet.css', 'https://cdnjs.cloudflare.com/ajax/libs/leaflet/1.9.4/leaflet.js'],
    ];
    for (const [css, js] of sources) {
      try { await loadCss(css); await loadScript(js); if (window.L) return; } catch (e) { /* try next source */ }
    }
    throw new Error('Leaflet could not be loaded (no local copy and no internet).');
  }

  // ---------- API ----------
  async function api(path, params) {
    const url = CFG.api + path + (params ? '?' + new URLSearchParams(params).toString() : '');
    let res;
    try { res = await fetch(url); } catch (e) { throw new Error('Cannot reach the MapX server. Is it running?'); }
    let body = null;
    try { body = await res.json(); } catch (e) { /* non-JSON error page */ }
    if (!res.ok) throw new Error(body && body.error ? body.error.message : 'Server error (' + res.status + ')');
    return body;
  }

  // ---------- UI helpers ----------
  function setStatus(msg, isError) {
    const el = $('status');
    el.textContent = msg || '';
    el.classList.toggle('error', !!isError);
  }
  function toast(msg) {
    const t = document.createElement('div');
    t.className = 'toast'; t.textContent = msg;
    document.querySelector('.map-wrap').appendChild(t);
    setTimeout(() => t.remove(), 3500);
  }
  const debounce = (fn, ms) => { let t; return (...a) => { clearTimeout(t); t = setTimeout(() => fn(...a), ms); }; };
  const val = (name) => document.querySelector('input[name=' + name + ']:checked').value;

  // ---------- Points and markers ----------
  function setPoint(kind, lat, lon, label, pan) {
    const isA = kind === 'origin';
    state.points[kind] = { lat, lon, label: label || lat.toFixed(5) + ', ' + lon.toFixed(5) };
    $(isA ? 'origin' : 'dest').value = state.points[kind].label;
    if (state.markers[kind]) state.markers[kind].setLatLng([lat, lon]);
    else {
      const icon = L.divIcon({ className: '', html: '<div class="pin ' + (isA ? 'pin-a' : 'pin-b') + '">' + (isA ? 'A' : 'B') + '</div>', iconSize: [30, 30], iconAnchor: [15, 15] });
      const m = L.marker([lat, lon], { draggable: true, icon, title: isA ? 'Start (drag to move)' : 'Destination (drag to move)', keyboard: true }).addTo(state.map);
      m.on('dragend', () => {
        const p = m.getLatLng();
        setPoint(kind, p.lat, p.lng, null, false);
        if (state.points.origin && state.points.dest) findRoute();
      });
      state.markers[kind] = m;
    }
    if (pan) state.map.panTo([lat, lon]);
  }

  function setPickMode(kind) {
    state.pickMode = state.pickMode === kind ? null : kind;
    $('pick-origin').setAttribute('aria-pressed', String(state.pickMode === 'origin'));
    $('pick-dest').setAttribute('aria-pressed', String(state.pickMode === 'dest'));
    state.map.getContainer().style.cursor = state.pickMode ? 'crosshair' : '';
    if (state.pickMode) toast('Click the map to set the ' + (kind === 'origin' ? 'start' : 'destination'));
  }

  function onMapClick(e) {
    const { lat, lng } = e.latlng;
    if (state.pickMode) { const k = state.pickMode; setPickMode(k); setPoint(k, lat, lng); }
    else if (!state.points.origin) setPoint('origin', lat, lng);
    else if (!state.points.dest) setPoint('dest', lat, lng);
    else { toast('Drag the markers, or use the \u25CE buttons to change a point.'); return; }
    if (state.points.origin && state.points.dest) findRoute();
  }

  // ---------- Autocomplete (local place search; never calls a third-party geocoder) ----------
  function setupAutocomplete(kind) {
    const input = $(kind === 'origin' ? 'origin' : 'dest');
    const list = $(kind === 'origin' ? 'sug-origin' : 'sug-dest');
    let hits = [], active = -1, seq = 0;
    const close = () => { list.hidden = true; input.setAttribute('aria-expanded', 'false'); active = -1; };
    const choose = (h) => { close(); setPoint(kind, h.lat, h.lon, h.name, true); };
    const paint = () => {
      list.innerHTML = hits.map((h, i) => '<li role="option" id="' + list.id + '-' + i + '" aria-selected="' + (i === active) + '" data-i="' + i + '">' +
        '<span>' + esc(h.name) + '</span><small>' + esc(h.kind === 'road' ? 'road' : h.kind.replace(/^[a-z]+:/, '')) + '</small></li>').join('');
      list.hidden = hits.length === 0;
      input.setAttribute('aria-expanded', String(hits.length > 0));
    };
    const search = debounce(async () => {
      const q = input.value.trim();
      if (q.length < 2 || /^-?\d+(\.\d+)?\s*,\s*-?\d+(\.\d+)?$/.test(q)) { hits = []; paint(); return; }
      const my = ++seq;
      try {
        const r = await api('/places', { q });
        if (my !== seq) return;
        hits = r.results; active = -1; paint();
      } catch (e) { hits = []; paint(); }
    }, 200);
    input.addEventListener('input', () => { state.points[kind] = null; search(); });
    input.addEventListener('keydown', (e) => {
      if (list.hidden) return;
      if (e.key === 'ArrowDown') { active = Math.min(hits.length - 1, active + 1); paint(); e.preventDefault(); }
      else if (e.key === 'ArrowUp') { active = Math.max(0, active - 1); paint(); e.preventDefault(); }
      else if (e.key === 'Enter' && active >= 0) { choose(hits[active]); e.preventDefault(); }
      else if (e.key === 'Escape') close();
    });
    list.addEventListener('mousedown', (e) => { const li = e.target.closest('li'); if (li) { e.preventDefault(); choose(hits[+li.dataset.i]); } });
    input.addEventListener('blur', () => setTimeout(close, 120));
  }

  // "lat, lon" typed directly is accepted too.
  function resolveTypedPoint(kind) {
    if (state.points[kind]) return true;
    const text = $(kind === 'origin' ? 'origin' : 'dest').value.trim();
    const m = text.match(/^(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)$/);
    if (!m) return false;
    setPoint(kind, parseFloat(m[1]), parseFloat(m[2]), null, true);
    return true;
  }

  // ---------- Routing ----------
  function clearRoutes() {
    state.layers.forEach((l) => l.remove());
    state.layers = []; state.selected = null;
  }

  function drawRoute(route, selected) {
    const style = STYLE[route.kind];
    const ll = toLatLngs(route.geometry.coordinates);
    const casing = L.polyline(ll, { color: '#fff', weight: selected ? 11 : 9, opacity: 0.95, lineCap: 'round', lineJoin: 'round', interactive: false }).addTo(state.map);
    const line = L.polyline(ll, { color: style.color, weight: selected ? 7 : 5, opacity: selected ? 1 : 0.8, lineCap: 'round', lineJoin: 'round', dashArray: route.kind === 'alternative' ? '10 8' : null }).addTo(state.map);
    line.on('click', () => selectRoute(route.id));
    state.layers.push(casing, line);
    if (selected) { casing.bringToFront(); line.bringToFront(); }
  }

  function redraw() {
    const resp = state.last;
    if (!resp) return;
    state.layers.forEach((l) => l.remove());
    state.layers = [];
    const visible = resp.routes.filter((r) => !r.same_as);
    // draw unselected first so the selected route is on top
    visible.filter((r) => r.id !== state.selected).forEach((r) => drawRoute(r, false));
    visible.filter((r) => r.id === state.selected).forEach((r) => drawRoute(r, true));
  }

  function selectRoute(id) {
    state.selected = id;
    redraw();
    renderCards();
  }

  function stepHtml(s) {
    const [icon, verb] = MANEUVER[s.maneuver] || ['\u2191', 'Continue on'];
    if (s.maneuver === 'arrive') return '<li><span class="ico">' + icon + '</span><span>' + verb + '</span><span></span></li>';
    const road = s.road ? esc(s.road) : 'unnamed ' + esc(s.road_type.replace('_', ' '));
    return '<li><span class="ico">' + icon + '</span><span>' + verb + ' <strong>' + road + '</strong><br><small><i class="tr" style="background:' + TRAFFIC_COLOR[s.traffic] +
      '"></i>' + esc(s.traffic) + ' traffic</small></span><span>' + fmtDist(s.distance_m) + '</span></li>';
  }

  function renderCards() {
    const resp = state.last;
    const box = $('results');
    if (!resp) return;
    const html = resp.routes.filter((r) => !r.same_as).map((r) => {
      const style = STYLE[r.kind];
      const sel = r.id === state.selected;
      const same = resp.routes.some((o) => o.same_as === r.id);
      const title = same ? 'Shortest and fastest (same route)' : r.kind === 'alternative' ? 'Alternative ' + r.id.replace('alt', '') : style.label;
      const slower = r.duration_s - r.duration_free_s > 30 ? ' (free flow ' + fmtTime(r.duration_free_s) + ')' : '';
      return '<button type="button" class="card" data-id="' + esc(r.id) + '" aria-pressed="' + sel + '">' +
        '<div class="card-head"><i class="swatch" style="background:' + style.color + '"></i>' + esc(title) + '</div>' +
        '<div class="big"><strong>' + fmtTime(r.duration_s) + '</strong><span>' + fmtDist(r.distance_m) + '</span></div>' +
        '<div class="meta"><span>Traffic: <span class="tag tag-' + esc(r.traffic_condition) + '">' + esc(r.traffic_condition.replace('_', ' ')) + '</span></span>' +
        '<span>Segments: ' + r.segments + '</span>' +
        '<span>Algorithm: ' + esc(r.algorithm.replace('_', '-')) + '</span>' +
        '<span>Search: ' + r.stats.runtime_ms.toFixed(2) + ' ms, ' + r.stats.nodes_expanded + ' nodes</span></div>' +
        (slower ? '<div class="meta"><span>' + esc(slower.trim()) + '</span></div>' : '') +
        (sel ? '<ol class="steps">' + r.steps.map(stepHtml).join('') + '</ol>' : '') + '</button>';
    }).join('');
    box.innerHTML = html + '<button type="button" class="secondary" id="compare-btn">Compare algorithms on this trip</button>';
    box.querySelectorAll('.card').forEach((c) => c.addEventListener('click', () => selectRoute(c.dataset.id)));
    $('compare-btn').addEventListener('click', compareAlgorithms);
  }

  function trafficParams() {
    return { traffic: $('use-traffic').checked ? 'on' : 'off', scenario: $('scenario').value, seed: String(state.seed) };
  }

  function routeParams() {
    const o = state.points.origin, d = state.points.dest;
    return Object.assign({ olat: o.lat, olon: o.lon, dlat: d.lat, dlon: d.lon }, trafficParams());
  }

  async function findRoute() {
    if (!resolveTypedPoint('origin') || !resolveTypedPoint('dest')) {
      setStatus('Choose a start and a destination: pick a suggestion, type "lat, lon", or click the map.', true);
      return;
    }
    const btn = $('find');
    btn.disabled = true; btn.textContent = 'Finding\u2026';
    setStatus('Calculating routes\u2026');
    $('compare-box').hidden = true;
    try {
      const params = Object.assign(routeParams(), {
        mode: val('mode'), algorithm: $('algorithm').value, alternatives: $('alts').checked ? '2' : '0',
      });
      const resp = await api('/route', params);
      state.last = resp;
      const first = resp.routes.find((r) => r.kind === 'fastest') || resp.routes[0];
      state.selected = first.same_as ? first.same_as : first.id;
      redraw(); renderCards();
      const all = L.featureGroup(state.layers);
      state.map.fitBounds(all.getBounds(), { padding: [50, 50] });
      showTrafficBadge(resp.traffic);
      const off = Math.max(resp.snapped.origin.offset_m, resp.snapped.destination.offset_m);
      setStatus(off > 60 ? 'Points were snapped to the nearest road (up to ' + Math.round(off) + ' m away).' : '');
    } catch (e) {
      clearRoutes(); state.last = null;
      $('results').innerHTML = '';
      setStatus(e.message, true);
    } finally {
      btn.disabled = false; btn.textContent = 'Find route';
    }
  }

  function showTrafficBadge(t) {
    const el = $('traffic-badge');
    el.hidden = false;
    el.className = 'badge badge-sim';
    el.textContent = t.applied ? (t.is_real_time ? 'Live traffic' : 'Simulated traffic') + ' \u2013 ' + t.label : t.label;
  }

  async function compareAlgorithms() {
    const box = $('compare-box');
    box.hidden = false;
    box.innerHTML = '<p class="status">Running all algorithms\u2026</p>';
    try {
      const r = await api('/compare', routeParams());
      const rows = r.rows.map((x) => '<tr><td>' + esc(x.metric) + '</td><td>' + esc(x.algorithm.replace('_', '-')) + '</td><td>' +
        (x.found ? x.cost.toFixed(1) : 'n/a') + '</td><td>' + x.stats.nodes_expanded + '</td><td>' + x.stats.relaxations + '</td><td>' +
        x.stats.runtime_ms.toFixed(3) + (x.stats.timed_out ? ' (timeout)' : '') + '</td></tr>').join('');
      box.innerHTML = '<h2 style="font-size:15px;margin:8px 0 0">Algorithm comparison</h2>' +
        '<table class="cmp"><thead><tr><th>Metric</th><th>Algorithm</th><th>Cost</th><th>Expanded</th><th>Relaxed</th><th>ms</th></tr></thead><tbody>' + rows + '</tbody></table>' +
        '<p class="status">' + (r.costs_agree ? 'All algorithms found the same optimal cost (m for distance, s for time).' : 'Costs differ - please report this as a bug.') + '</p>';
    } catch (e) {
      box.innerHTML = '<p class="status error">' + esc(e.message) + '</p>';
    }
  }

  // ---------- Traffic layer ----------
  async function refreshTrafficLayer() {
    if (!state.trafficOn) return;
    const b = state.map.getBounds();
    try {
      const data = await api('/traffic', Object.assign({
        minlat: b.getSouth(), minlon: b.getWest(), maxlat: b.getNorth(), maxlon: b.getEast(), zoom: state.map.getZoom(),
      }, { scenario: $('scenario').value, seed: String(state.seed) }));
      if (!state.trafficOn) return;
      if (state.trafficLayer) state.trafficLayer.remove();
      state.trafficLayer = L.geoJSON(data, {
        pane: 'traffic', interactive: false,
        style: (f) => ({ color: TRAFFIC_COLOR[f.properties.level], weight: 4, opacity: 0.85 }),
      }).addTo(state.map);
      if (data.truncated) toast('Zoom in to see traffic on every road.');
    } catch (e) { setStatus(e.message, true); }
  }

  function toggleTraffic() {
    state.trafficOn = !state.trafficOn;
    $('traffic-toggle').setAttribute('aria-pressed', String(state.trafficOn));
    $('legend').hidden = !state.trafficOn;
    if (state.trafficOn) refreshTrafficLayer();
    else if (state.trafficLayer) { state.trafficLayer.remove(); state.trafficLayer = null; }
  }

  function onTrafficSettingsChanged() {
    $('seed-text').textContent = state.seed;
    refreshTrafficLayer();
    if (state.points.origin && state.points.dest) findRoute();
  }

  // ---------- Start ----------
  async function init() {
    await loadLeaflet();
    let info;
    try { info = await api('/graph/info'); }
    catch (e) { setStatus(e.message, true); info = { center: { lat: 23.78, lon: 90.4 }, synthetic: false }; }
    state.info = info;
    state.map = L.map('map', { zoomControl: true }).setView([info.center.lat, info.center.lon], 14);
    L.tileLayer(CFG.tileUrl, { maxZoom: CFG.tileMaxZoom, attribution: CFG.attribution }).addTo(state.map);
    state.map.createPane('traffic').style.zIndex = 380;
    if (info.bbox) state.map.fitBounds([[info.bbox.min_lat, info.bbox.min_lon], [info.bbox.max_lat, info.bbox.max_lon]], { padding: [30, 30] });

    if (info.synthetic) {
      const b = $('data-banner');
      b.hidden = false;
      b.textContent = 'Synthetic sample data: the road network is a generated test grid, not real roads. Import OpenStreetMap data (see README) to route on real Dhaka roads.';
    }
    if (info.traffic) {
      $('scenario').value = info.traffic.default_scenario;
      state.seed = info.traffic.default_seed;
      $('seed-text').textContent = state.seed;
    }
    $('graph-meta').textContent = info.nodes + ' intersections, ' + info.edges + ' directed road segments. Data: ' + (info.synthetic ? 'synthetic sample' : info.source + ' (' + info.data_date + ')');

    setupAutocomplete('origin'); setupAutocomplete('dest');
    state.map.on('click', onMapClick);
    state.map.on('moveend', debounce(refreshTrafficLayer, 350));
    $('route-form').addEventListener('submit', (e) => { e.preventDefault(); findRoute(); });
    $('pick-origin').addEventListener('click', () => setPickMode('origin'));
    $('pick-dest').addEventListener('click', () => setPickMode('dest'));
    $('swap').addEventListener('click', () => {
      const o = state.points.origin, d = state.points.dest;
      state.points.origin = null; state.points.dest = null;
      if (d) setPoint('origin', d.lat, d.lon, d.label); else { $('origin').value = ''; if (state.markers.origin) { state.markers.origin.remove(); delete state.markers.origin; } }
      if (o) setPoint('dest', o.lat, o.lon, o.label); else { $('dest').value = ''; if (state.markers.dest) { state.markers.dest.remove(); delete state.markers.dest; } }
      if (state.points.origin && state.points.dest) findRoute();
    });
    $('traffic-toggle').addEventListener('click', toggleTraffic);
    $('scenario').addEventListener('change', onTrafficSettingsChanged);
    $('use-traffic').addEventListener('change', () => { if (state.points.origin && state.points.dest) findRoute(); });
    $('new-seed').addEventListener('click', () => { state.seed = Math.floor(Math.random() * 1e9); onTrafficSettingsChanged(); });
    document.querySelectorAll('input[name=mode], #alts, #algorithm').forEach((el) =>
      el.addEventListener('change', () => { if (state.points.origin && state.points.dest) findRoute(); }));
    $('toggle-panel').addEventListener('click', () => {
      const p = $('panel'), collapsed = p.classList.toggle('collapsed');
      $('toggle-panel').textContent = collapsed ? 'Show panel' : 'Hide panel';
      $('toggle-panel').setAttribute('aria-expanded', String(!collapsed));
      setTimeout(() => state.map.invalidateSize(), 50);
    });
  }

  init().catch((e) => setStatus(e.message, true));
})();
