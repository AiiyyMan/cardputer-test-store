// The Test Store catalogue page. Reads registry.json (the same file the
// Test Store app reads) and shows every app, and one app at #/apps/CODE.
"use strict";

const view = document.getElementById("view");
let apps = [];
let category = "All";

const esc = (s) => String(s ?? "").replace(/[&<>"']/g, (c) =>
  ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
const size = (n) => n >= 1048576 ? (n / 1048576).toFixed(1) + " MB" : Math.round(n / 1024) + " KB";
const day = (t) => (t || "").slice(0, 10);
const PERMS = { camera: "Camera", microphone: "Microphone", imu: "Motion sensor", network: "Network",
  additional_hardware: "Extra hardware", background_service: "Runs in background",
  external_display: "External display" };

function list() {
  const cats = ["All", ...new Set(apps.flatMap((a) => a.categories || []))];
  const shown = apps.filter((a) => category === "All" || (a.categories || []).includes(category));
  view.innerHTML = `
    <div class="filters">${cats.map((c) =>
      `<button type="button" aria-pressed="${c === category}" data-cat="${esc(c)}">${esc(c)}</button>`).join("")}</div>
    <div class="grid">${shown.map((a) => `
      <a class="card" href="#/apps/${esc(a.share_code)}">
        <img src="${esc(a.icon)}" alt="">
        <div><h2>${esc(a.title)}</h2>
          <div class="meta">${esc(a.version)} · ${esc(a.author?.display_name)}</div>
          <p>${esc(a.summary)}</p></div>
      </a>`).join("") || '<p class="muted">No apps yet.</p>'}</div>`;
  view.querySelectorAll("[data-cat]").forEach((b) =>
    b.addEventListener("click", () => { category = b.dataset.cat; list(); }));
  document.title = "Test Store";
}

function detail(code) {
  const a = apps.find((x) => x.share_code.toUpperCase() === code.toUpperCase());
  if (!a) { view.innerHTML = `<p>No app has the share code ${esc(code)}. <a href="#/">All apps</a></p>`; return; }
  const perms = Object.entries(a.permissions || {}).filter(([, on]) => on).map(([k]) => PERMS[k] || k);
  view.innerHTML = `
    <p><a href="#/">← All apps</a></p>
    <div class="hero"><img src="${esc(a.icon)}" alt="">
      <div><h1>${esc(a.title)}</h1><div class="muted">${esc(a.summary)}</div></div></div>
    <div class="tiles">
      <div class="tile"><b>VERSION</b>${esc(a.version)}</div>
      <div class="tile"><b>AUTHOR</b>${esc(a.author?.display_name)}</div>
      <div class="tile"><b>SIZE</b>${size(a.download?.size || 0)}</div>
      <div class="tile"><b>UPDATED</b>${esc(day(a.updated_at))}</div>
    </div>
    <p>Share code: <span class="code">${esc(a.share_code)}</span><br>
      <span class="muted">In the Test Store, press 5 and type this code to open the app.</span></p>
    ${(a.screenshots || []).length ? `<div class="shots">${a.screenshots.map((s) =>
      `<img src="${esc(s)}" alt="Screenshot of ${esc(a.title)}" loading="lazy">`).join("")}</div>` : ""}
    <h2>About</h2><p class="description">${esc(a.description)}</p>
    <h2>Details</h2>
    <p>Categories: ${(a.categories || []).map((c) => `<span class="chip">${esc(c)}</span>`).join(" ")}</p>
    <p>Permissions: ${perms.length ? `<span class="perms">${perms.map((p) => `<span class="chip">${esc(p)}</span>`).join("")}</span>` : "none"}</p>
    <p>Licence: ${esc(a.license)} · Package: <code>${esc(a.download?.package)}</code>
      · <a href="${esc(a.source_repo)}">Source</a>
      ${a.release ? ` · <a href="${esc(a.release.url)}">Release ${esc(a.release.tag)}</a>` : ""}</p>`;
  document.title = a.title + " · Test Store";
}

function route() {
  const m = location.hash.match(/^#\/apps\/([A-Za-z0-9]{4})$/);
  if (m) detail(m[1]); else list();
}

fetch("registry.json", { cache: "no-store" })
  .then((r) => { if (!r.ok) throw new Error(r.status); return r.json(); })
  .then((data) => { apps = data.apps || []; route(); })
  .catch(() => { view.innerHTML = '<p>The catalogue could not be loaded. Try again later.</p>'; });
window.addEventListener("hashchange", route);
