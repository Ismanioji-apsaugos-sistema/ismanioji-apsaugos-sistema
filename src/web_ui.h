#pragma once

// T07: the whole page (HTML+CSS+JS) as one string, served by `GET /` in
// web_api.cpp. No CDN, no external fonts, no filesystem image — on ESP32
// this literal just lands in .rodata, which is already flash-mapped, so no
// PROGMEM macro is needed (that's an AVR-only concern).
inline const char WEB_UI_HTML[] = R"RAWHTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Alarm</title>
<style>
:root{font-family:system-ui,sans-serif;color-scheme:light dark}
body{margin:0;padding:12px;max-width:640px;margin:0 auto}
h2{font-size:1em;margin:1.4em 0 .4em;border-bottom:1px solid #8884;padding-bottom:.2em}
#state{border-radius:10px;padding:18px;text-align:center;font-size:1.6em;font-weight:700;color:#fff}
.state-disarmed{background:#2ecc71}
.state-exit_delay{background:#f39c12}
.state-armed{background:#c0392b}
.state-entry_delay{background:#e67e22;animation:flash .4s steps(1) infinite}
.state-alarm{animation:alarmBlink .2s steps(1) infinite}
@keyframes flash{50%{opacity:.4}}
@keyframes alarmBlink{0%,49%{background:#e74c3c}50%,100%{background:#2980ff}}
#sub{display:flex;justify-content:space-between;margin-top:8px;font-size:.9em;opacity:.8}
#actions{display:flex;gap:10px;margin-top:14px}
button{font-size:1em;padding:12px;border-radius:8px;border:1px solid #8884;cursor:pointer;flex:1}
#armBtn{background:#2ecc71;color:#fff}
#disarmBtn{background:#c0392b;color:#fff}
button.small{flex:none;padding:8px 12px}
#msg{min-height:1.4em;margin-top:8px;font-weight:600}
#msg.err{color:#c0392b}
#msg.ok{color:#2ecc71}
ul#cardList{list-style:none;padding:0}
ul#cardList li{display:flex;justify-content:space-between;align-items:center;padding:6px 0;border-bottom:1px solid #8884}
#cardAdd{display:flex;gap:8px;margin-top:8px}
#cardAdd input{flex:1}
table{width:100%;border-collapse:collapse;font-size:.85em}
th,td{text-align:left;padding:4px 6px;border-bottom:1px solid #8884}
form#settingsForm{display:flex;flex-direction:column;gap:8px}
form#settingsForm label{display:flex;justify-content:space-between;gap:8px;font-size:.9em}
input{padding:8px;border-radius:6px;border:1px solid #8884;font-size:1em}
dialog{border:none;border-radius:10px;padding:16px;max-width:280px}
dialog::backdrop{background:#0008}
dialog .row{display:flex;gap:8px;margin-top:10px}
</style>
</head>
<body>

<div id="state" class="state-disarmed">DISARMED</div>
<div id="sub">
  <span id="countdown"></span>
  <span id="dist">dist -- cm (baseline -- cm)</span>
</div>
<div id="actions">
  <button id="armBtn">ARM</button>
  <button id="disarmBtn">DISARM</button>
</div>
<div id="msg"></div>

<h2>Cards</h2>
<ul id="cardList"></ul>
<div id="cardAdd">
  <input id="newLabel" placeholder="label (max 15 chars)" maxlength="15">
  <button id="learnBtn" class="small">Add card</button>
</div>

<h2>Log</h2>
<table>
  <thead><tr><th>seq</th><th>t</th><th>type</th><th>src</th><th>detail</th></tr></thead>
  <tbody id="logBody"></tbody>
</table>
<button id="loadMore" class="small">Load more</button>

<h2>Settings</h2>
<form id="settingsForm">
  <label>exit delay (s) <input id="cfgExit" type="number" min="5" max="120"></label>
  <label>entry delay (s) <input id="cfgEntry" type="number" min="1" max="60"></label>
  <label>trip min (cm) <input id="cfgTripMin" type="number" min="1" max="500"></label>
  <label>trip pct <input id="cfgTripPct" type="number" min="1" max="100"></label>
  <label>trip samples <input id="cfgTripSamples" type="number" min="1" max="20"></label>
  <label>new PIN (blank = unchanged) <input id="cfgNewPin" type="password" inputmode="numeric" maxlength="8"></label>
  <button type="submit" class="small">Save settings</button>
</form>

<dialog id="pinDialog">
  <p id="pinMsg">Enter PIN</p>
  <input id="pinInput" type="password" inputmode="numeric" maxlength="8" autocomplete="off">
  <div class="row">
    <button id="pinOk" class="small">OK</button>
    <button id="pinCancel" class="small">Cancel</button>
  </div>
</dialog>

<script>
(function(){
"use strict";

var token = null, tokenExpiry = 0;
var pinDialog = document.getElementById("pinDialog");
var pinInput = document.getElementById("pinInput");
var pinMsg = document.getElementById("pinMsg");
var pinPending = null;

function askPin(msg){
  pinMsg.textContent = msg || "Enter PIN";
  pinInput.value = "";
  pinDialog.showModal();
  pinInput.focus();
  return new Promise(function(resolve, reject){ pinPending = {resolve: resolve, reject: reject}; });
}
document.getElementById("pinOk").addEventListener("click", function(e){
  e.preventDefault();
  var v = pinInput.value;
  pinDialog.close();
  if (pinPending) { var p = pinPending; pinPending = null; p.resolve(v); }
});
document.getElementById("pinCancel").addEventListener("click", function(e){
  e.preventDefault();
  pinDialog.close();
  if (pinPending) { var p = pinPending; pinPending = null; p.reject(new Error("cancelled")); }
});

function showMsg(text, isErr){
  var el = document.getElementById("msg");
  el.textContent = text;
  el.className = isErr ? "err" : "ok";
  clearTimeout(el._t);
  el._t = setTimeout(function(){ el.textContent = ""; el.className = ""; }, 5000);
}

function readError(res, data){
  return (data && data.message) ? data.message : ("HTTP " + res.status);
}

async function login(pin){
  var res = await fetch("/api/login", {
    method: "POST",
    headers: {"Content-Type": "application/json"},
    body: JSON.stringify({pin: pin})
  });
  var data = await res.json().catch(function(){ return {}; });
  if (!res.ok) throw new Error(readError(res, data));
  token = data.token;
  tokenExpiry = Date.now() + data.expires_s * 1000 - 2000;
}

var tokenPromise = null;
// Serialized so two concurrent callers (e.g. loadCards()+loadSettings() on
// page load) share one PIN prompt instead of opening the <dialog> twice.
function ensureToken(forcePrompt){
  if (!forcePrompt && token && Date.now() < tokenExpiry) return Promise.resolve();
  if (tokenPromise) return tokenPromise;
  tokenPromise = (async function(){
    var pin = await askPin(forcePrompt ? "Session expired, re-enter PIN" : "Enter PIN");
    await login(pin);
  })();
  tokenPromise.finally(function(){ tokenPromise = null; });
  return tokenPromise;
}

// Does one PIN-protected call, reusing the cached token; on 401 re-prompts
// once and retries, since the token may have expired server-side without
// us noticing yet.
async function authedFetch(url, opts){
  opts = opts || {};
  await ensureToken(false);
  opts.headers = Object.assign({}, opts.headers, {"X-Token": token});
  var res = await fetch(url, opts);
  if (res.status === 401) {
    token = null;
    await ensureToken(true);
    opts.headers["X-Token"] = token;
    res = await fetch(url, opts);
  }
  return res;
}

var STATES = ["disarmed", "exit_delay", "armed", "entry_delay", "alarm"];
var lastLearnMode = false;

function renderStatus(s){
  var stateEl = document.getElementById("state");
  stateEl.textContent = s.state.toUpperCase().replace("_", " ");
  stateEl.className = "state-" + s.state;

  var cd = document.getElementById("countdown");
  cd.textContent = s.remaining_ms > 0 ? (Math.ceil(s.remaining_ms / 1000) + "s") : "";

  document.getElementById("dist").textContent =
    "dist " + s.distance_cm + " cm (baseline " + s.baseline_cm + " cm)" +
    (s.sensor_ok === false ? " – sensor fault" : "");

  if (lastLearnMode && !s.learn_mode) loadCards();
  lastLearnMode = !!s.learn_mode;
}

async function pollStatus(){
  try {
    var res = await fetch("/api/status");
    var data = await res.json();
    renderStatus(data);
  } catch (e) { /* network hiccup; next poll or SSE tick will catch up */ }
}

var lastSseStatusAt = 0;
function connectEvents(){
  var es = new EventSource("/events");
  es.addEventListener("status", function(e){
    lastSseStatusAt = Date.now();
    renderStatus(JSON.parse(e.data));
  });
  es.addEventListener("log", function(e){
    prependLogEntry(JSON.parse(e.data));
  });
  es.onerror = function(){ /* polling below covers any gap */ };
}
setInterval(function(){
  if (Date.now() - lastSseStatusAt > 2000) pollStatus();
}, 1000);

document.getElementById("armBtn").addEventListener("click", async function(){
  try {
    var res = await fetch("/api/arm", {method: "POST"});
    var data = await res.json();
    if (!res.ok) { showMsg(readError(res, data), true); return; }
    renderStatus(data);
  } catch (e) { showMsg("network error", true); }
});

document.getElementById("disarmBtn").addEventListener("click", async function(){
  try {
    var res = await authedFetch("/api/disarm", {method: "POST"});
    var data = await res.json();
    if (!res.ok) { showMsg(readError(res, data), true); return; }
    renderStatus(data);
  } catch (e) { showMsg(e.message === "cancelled" ? "" : "could not disarm", e.message !== "cancelled"); }
});

function cardRow(card){
  var li = document.createElement("li");
  var label = document.createElement("span");
  label.textContent = card.label + " (" + card.uid.slice(-4) + ")";
  var rm = document.createElement("button");
  rm.className = "small";
  rm.textContent = "Remove";
  rm.addEventListener("click", async function(){
    try {
      var res = await authedFetch("/api/cards/" + card.uid, {method: "DELETE"});
      var data = await res.json();
      if (!res.ok) { showMsg(readError(res, data), true); return; }
      loadCards();
    } catch (e) { showMsg(e.message === "cancelled" ? "" : "could not remove card", e.message !== "cancelled"); }
  });
  li.appendChild(label);
  li.appendChild(rm);
  return li;
}

async function loadCards(){
  try {
    var res = await authedFetch("/api/cards");
    var data = await res.json();
    if (!res.ok) { showMsg(readError(res, data), true); return; }
    var list = document.getElementById("cardList");
    list.textContent = "";
    data.cards.forEach(function(c){ list.appendChild(cardRow(c)); });
  } catch (e) { showMsg(e.message === "cancelled" ? "" : "could not load cards", e.message !== "cancelled"); }
}

document.getElementById("learnBtn").addEventListener("click", async function(){
  var input = document.getElementById("newLabel");
  var label = input.value.trim();
  if (!label) { showMsg("enter a label first", true); return; }
  try {
    var res = await authedFetch("/api/cards/learn", {
      method: "POST",
      headers: {"Content-Type": "application/json"},
      body: JSON.stringify({label: label})
    });
    var data = await res.json();
    if (!res.ok) { showMsg(readError(res, data), true); return; }
    input.value = "";
    var secs = 15;
    showMsg("Learn mode: present card (" + secs + "s)", false);
    var iv = setInterval(function(){
      secs--;
      if (secs <= 0) { clearInterval(iv); return; }
      showMsg("Learn mode: present card (" + secs + "s)", false);
    }, 1000);
  } catch (e) { showMsg(e.message === "cancelled" ? "" : "could not start learn mode", e.message !== "cancelled"); }
});

var oldestSeq = null;
function logRow(entry){
  var tr = document.createElement("tr");
  [String(entry.seq), String(entry.t), entry.type, entry.source, entry.detail].forEach(function(v){
    var td = document.createElement("td");
    td.textContent = v;
    tr.appendChild(td);
  });
  return tr;
}
function prependLogEntry(entry){
  var body = document.getElementById("logBody");
  body.insertBefore(logRow(entry), body.firstChild);
}

async function loadLog(before){
  try {
    var url = "/api/log?limit=50" + (before ? ("&before=" + before) : "");
    var res = await fetch(url);
    var data = await res.json();
    if (!res.ok) { showMsg(readError(res, data), true); return; }
    var body = document.getElementById("logBody");
    data.entries.forEach(function(entry){
      body.appendChild(logRow(entry));
      if (oldestSeq === null || entry.seq < oldestSeq) oldestSeq = entry.seq;
    });
  } catch (e) { showMsg("could not load log", true); }
}
document.getElementById("loadMore").addEventListener("click", function(){
  loadLog(oldestSeq);
});

async function loadSettings(){
  try {
    var res = await authedFetch("/api/config");
    var data = await res.json();
    if (!res.ok) { showMsg(readError(res, data), true); return; }
    document.getElementById("cfgExit").value = data.exit_delay_s;
    document.getElementById("cfgEntry").value = data.entry_delay_s;
    document.getElementById("cfgTripMin").value = data.trip_min_cm;
    document.getElementById("cfgTripPct").value = data.trip_pct;
    document.getElementById("cfgTripSamples").value = data.trip_samples;
  } catch (e) { showMsg(e.message === "cancelled" ? "" : "could not load settings", e.message !== "cancelled"); }
}

document.getElementById("settingsForm").addEventListener("submit", async function(e){
  e.preventDefault();
  var body = {
    exit_delay_s: parseInt(document.getElementById("cfgExit").value, 10),
    entry_delay_s: parseInt(document.getElementById("cfgEntry").value, 10),
    trip_min_cm: parseInt(document.getElementById("cfgTripMin").value, 10),
    trip_pct: parseInt(document.getElementById("cfgTripPct").value, 10),
    trip_samples: parseInt(document.getElementById("cfgTripSamples").value, 10)
  };
  var newPin = document.getElementById("cfgNewPin").value;
  if (newPin) body.new_pin = newPin;
  try {
    var res = await authedFetch("/api/config", {
      method: "POST",
      headers: {"Content-Type": "application/json"},
      body: JSON.stringify(body)
    });
    var data = await res.json();
    if (!res.ok) { showMsg(readError(res, data), true); return; }
    document.getElementById("cfgNewPin").value = "";
    showMsg("Settings saved", false);
  } catch (e) { showMsg(e.message === "cancelled" ? "" : "could not save settings", e.message !== "cancelled"); }
});

pollStatus();
connectEvents();
loadLog(null);
loadCards();
loadSettings();

})();
</script>
</body>
</html>
)RAWHTML";
