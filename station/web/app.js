(() => {
  const trailMax = 1500;
  const trail = [];
  const smoothTrail = [];
  let latest = null;
  let map, markerEl, imuPlot, baroPlot;
  const tRing = [];
  const rollRing = [];
  const pitchRing = [];
  const yawRing = [];
  const altRing = [];
  const WINDOW_S = 45;
  let lastSeq = -1;
  let lastFix = 0;

  const $ = (id) => document.getElementById(id);

  const num = (v, d = 1) => (v == null ? "—" : v.toFixed(d)); // null: that sensor isn't there

  function remember(nav) {
    const t = nav.t_ms / 1000;
    const rings = [tRing, rollRing, pitchRing, yawRing, altRing];
    if (tRing.length && t < tRing[tRing.length - 1]) rings.forEach((r) => (r.length = 0)); // the pod restarted
    [t, nav.roll, nav.pitch, nav.yaw, nav.alt_rel_m].forEach((v, i) => rings[i].push(v));
    while (tRing[0] < t - WINDOW_S) rings.forEach((r) => r.shift());
  }

  function connect() {
    const proto = location.protocol === "https:" ? "wss" : "ws";
    const ws = new WebSocket(`${proto}://${location.host}/ws/nav`);
    ws.onmessage = (ev) => {
      latest = JSON.parse(ev.data);
    };
    ws.onclose = () => setTimeout(connect, 800);
  }

  function initMap() {
    map = new maplibregl.Map({
      container: "map",
      style: {
        version: 8,
        sources: {
          osm: {
            type: "raster",
            tiles: ["https://tile.openstreetmap.org/{z}/{x}/{y}.png"],
            tileSize: 256,
            maxzoom: 19,
            attribution: "© OpenStreetMap contributors",
          },
        },
        // brightness from 1 to 0 turns the ordinary map into a night one
        layers: [{ id: "osm", type: "raster", source: "osm", paint: { "raster-saturation": -0.85, "raster-brightness-min": 0.8, "raster-brightness-max": 0.05 } }],
      },
      center: [90.378600, 23.762500],
      zoom: 16,
      attributionControl: true,
    });
    map.on("load", () => {
      map.addSource("trail", {
        type: "geojson",
        data: { type: "Feature", geometry: { type: "LineString", coordinates: [] } },
      });
      map.addLayer({
        id: "trail-line",
        type: "line",
        source: "trail",
        paint: { "line-color": "#e3c56e", "line-width": 2.4, "line-opacity": 0.9 },
      });
      map.addSource("raw", {
        type: "geojson",
        data: { type: "FeatureCollection", features: [] },
      });
      map.addLayer({
        id: "raw-dots",
        type: "circle",
        source: "raw",
        paint: {
          "circle-radius": 2.2,
          "circle-color": "#d9d2c5",
          "circle-opacity": 0.55,
        },
      });
    });
    markerEl = document.createElement("div");
    const arrow = markerEl.appendChild(document.createElement("div")); // MapLibre owns markerEl's transform, so the arrow turns inside it
    arrow.style.cssText =
      "width:0;height:0;border-left:7px solid transparent;border-right:7px solid transparent;border-bottom:16px solid #e3c56e;transform-origin:50% 70%;";
  }

  let poseMarker;
  function ensureMarker() {
    if (poseMarker) return poseMarker;
    poseMarker = new maplibregl.Marker({ element: markerEl }).setLngLat([90.378600, 23.762500]).addTo(map);
    return poseMarker;
  }

  function initPlots() {
    const optsCommon = {
      width: $("plot-imu").clientWidth || 400,
      height: 122,
      pxAlign: false,
      cursor: { show: false },
      legend: { show: false },
      scales: { x: { time: false } },
      axes: [
        { stroke: "#7fa3ab", grid: { stroke: "rgba(217,210,197,0.08)" }, ticks: { stroke: "#4f7d86" } },
        { stroke: "#7fa3ab", grid: { stroke: "rgba(217,210,197,0.08)" } },
      ],
    };
    imuPlot = new uPlot(
      {
        ...optsCommon,
        series: [
          {},
          { stroke: "#e3c56e", width: 1.2 },
          { stroke: "#6fa9b4", width: 1.2 },
          { stroke: "#d9d2c5", width: 1 },
        ],
      },
      [[], [], [], []],
      $("plot-imu")
    );
    baroPlot = new uPlot(
      {
        ...optsCommon,
        series: [{}, { stroke: "#e3c56e", width: 1.2 }],
      },
      [[], []],
      $("plot-baro")
    );
    new ResizeObserver(() => {
      imuPlot.setSize({ width: $("plot-imu").clientWidth, height: 122 });
      baroPlot.setSize({ width: $("plot-baro").clientWidth, height: 122 });
    }).observe($("plot-imu"));
  }

  function drawRose(nav, fix) {
    const c = $("rose");
    const ctx = c.getContext("2d");
    const w = c.width;
    const h = c.height;
    ctx.clearRect(0, 0, w, h);
    const cx = w / 2;
    const cy = h / 2 + 8;
    const r = Math.min(w, h) * 0.36;
    ctx.strokeStyle = fix ? "#e3c56e" : "#4f7d86";
    ctx.globalAlpha = fix ? 1 : 0.55;
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.arc(cx, cy, r, 0, Math.PI * 2);
    ctx.stroke();
    const yaw = ((nav.yaw || 0) * Math.PI) / 180;
    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(yaw);
    ctx.beginPath();
    ctx.moveTo(0, -r + 8);
    ctx.lineTo(7, 10);
    ctx.lineTo(-7, 10);
    ctx.closePath();
    ctx.fillStyle = fix ? "#e3c56e" : "#4f7d86";
    if (nav.yaw != null) ctx.fill();
    ctx.restore();
    ctx.globalAlpha = 1;
    ctx.fillStyle = "#d9d2c5";
    ctx.font = "13px 'Spline Sans Mono'";
    ctx.fillText(nav.yaw == null ? "no compass" : `roll ${num(nav.roll)}  pitch ${num(nav.pitch)}`, 12, 18);
    const horizon = Math.max(-1, Math.min(1, nav.pitch / 90));
    ctx.fillStyle = "rgba(79,125,134,0.25)";
    ctx.fillRect(12, h - 28, (w - 24) * ((horizon + 1) / 2), 8);
  }

  function hud(q, nav) {
    const age = q.age_ms;
    $("hud-link").textContent = q.serial_ok ? "cdc" : "down";
    $("hud-link").className = q.serial_ok ? "lock" : "fault";
    $("hud-age").textContent = Number.isFinite(age) ? `${age.toFixed(0)} ms` : "—";
    $("hud-hz").textContent = q.hz_ema.toFixed(1);
    $("hud-drops").textContent = String(q.drops);
    $("hud-sats").textContent = String(nav.sats);
    const fixEl = $("hud-fix");
    if (nav.fix) {
      fixEl.textContent = "lock";
      fixEl.className = "lock";
    } else {
      fixEl.textContent = "denied";
      fixEl.className = "denied";
    }
    $("cam-meta").textContent = q.camera_ok
      ? `${q.camera_note} · ${q.camera_fps.toFixed(1)} fps`
      : q.camera_note;
  }

  function tick() {
    const snap = latest;
    if (snap) {
      const nav = snap.nav;
      const q = snap.quality;
      hud(q, nav);
      drawRose(nav, nav.fix);
      $("yaw-src").textContent = nav.yaw == null ? "no compass" : "yaw from imu";
      const fresh = snap.seq !== lastSeq;
      lastSeq = snap.seq;
      if (!fresh) return requestAnimationFrame(tick); // nothing new to draw
      remember(nav);
      if (imuPlot) imuPlot.setData([tRing, rollRing, pitchRing, yawRing]);
      if (baroPlot) baroPlot.setData([tRing, altRing]);

      if (nav.fix && nav.lat && nav.lon) {
        const ll = [nav.lon, nav.lat];
        lastFix = nav.t_ms;
        markerEl.style.opacity = 1;
        trail.push(ll);
        if (trail.length > trailMax) trail.shift();
        const useSmooth = $("smooth").checked;
        if (useSmooth && trail.length) {
          const prev = smoothTrail.length ? smoothTrail[smoothTrail.length - 1] : ll;
          smoothTrail.push([prev[0] * 0.7 + ll[0] * 0.3, prev[1] * 0.7 + ll[1] * 0.3]);
          if (smoothTrail.length > trailMax) smoothTrail.shift();
        }
        const path = useSmooth && smoothTrail.length > 1 ? smoothTrail : trail;
        if (map && map.getSource("trail")) {
          map.getSource("trail").setData({
            type: "Feature",
            geometry: { type: "LineString", coordinates: path },
          });
          map.getSource("raw").setData({
            type: "FeatureCollection",
            features: trail.slice(-80).map((c) => ({
              type: "Feature",
              geometry: { type: "Point", coordinates: c },
            })),
          });
        }
        const mk = ensureMarker();
        mk.setLngLat(ll);
        markerEl.firstChild.style.transform = `rotate(${nav.yaw || 0}deg)`;
        if (trail.length === 1) map.jumpTo({ center: ll, zoom: 16.5 });
        const at = map.project(ll);
        const { clientWidth: w, clientHeight: h } = map.getContainer();
        if (at.x < w * 0.2 || at.x > w * 0.8 || at.y < h * 0.2 || at.y > h * 0.8) map.easeTo({ center: ll, duration: 900 });
        $("fixline").textContent = `${nav.lat.toFixed(6)}, ${nav.lon.toFixed(6)}  ·  ${nav.sats} sats`;
      } else {
        // Lost the satellites: hold the last place we were sure of, and keep turning with the compass.
        if (lastFix) {
          markerEl.firstChild.style.transform = `rotate(${nav.yaw || 0}deg)`;
          markerEl.style.opacity = 0.45;
        }
        $("fixline").textContent = lastFix
          ? `no satellites. Last sure of ourselves ${((nav.t_ms - lastFix) / 1000).toFixed(0)} s ago`
          : "waiting for satellites";
      }
    }
    requestAnimationFrame(tick);
  }

  window.addEventListener("load", () => {
    initMap();
    initPlots();
    connect();
    requestAnimationFrame(tick);
    setInterval(() => {
      const img = $("finder");
      if (latest && latest.quality.camera_ok) {
        img.src = "/snapshot.jpg?t=" + Date.now();
        img.classList.add("live");
        img.parentElement.classList.add("has-feed");
      }
    }, 120);
  });
})();
