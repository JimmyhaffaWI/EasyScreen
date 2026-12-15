"""The Pi box's page for your phone: http://easyscreen-pi.local (or the address the display shows under Diagnostics).

The Pi joins your phone's hotspot (or your home Wi-Fi); open the page on the phone. Log in with the Pi password from the
installer page (stored as a PBKDF2 hash in [web] password; `sudo easyscreen-pi web-password` sets a new one).
Tabs: Status, Settings, Update, Wi-Fi, Tools. Nothing updates unless you tap Install.

Python's own HTTP server in a thread (no extra packages). Anything that touches the running service is handed to the
event loop (App.call). POSTs need the session cookie (SameSite=Strict) and an X-ES header that only the page's own
script sends.
"""
import base64, hashlib, hmac, html, http.server, json, logging, os, re, secrets, socketserver, subprocess, threading, time
from urllib.parse import parse_qs, urlparse

from . import VERSION

log = logging.getLogger("web")
SESSION_S = 12 * 3600


# ---------------------------------------------------------------- password (PBKDF2-SHA256, same format the page makes)
def hash_password(pw, iters=200000, salt=None):
    salt = salt or secrets.token_bytes(16)
    dk = hashlib.pbkdf2_hmac("sha256", pw.encode(), salt, iters)
    return "pbkdf2_sha256$%d$%s$%s" % (iters, base64.b64encode(salt).decode(), base64.b64encode(dk).decode())


def check_password(pw, stored):
    try:
        algo, iters, salt, want = stored.split("$")
        if algo != "pbkdf2_sha256":
            return False
        dk = hashlib.pbkdf2_hmac("sha256", pw.encode(), base64.b64decode(salt), int(iters))
        return hmac.compare_digest(dk, base64.b64decode(want))
    except (ValueError, TypeError):
        return False


# ---------------------------------------------------------------- the settings file, edited in place (comments kept)
def ini_set(text, section, key, value):
    lines = text.splitlines()
    sec, start, end = None, None, len(lines)
    for i, l in enumerate(lines):
        m = re.match(r"\s*\[([^\]]+)\]\s*$", l)
        if m:
            if sec == section:
                end = i
                break
            sec = m.group(1).strip()
            if sec == section:
                start = i
    if start is None:
        return "\n".join(lines + ["", "[%s]" % section, "%s = %s" % (key, value)]) + "\n"
    for i in range(start + 1, end):
        if re.match(r"\s*%s\s*=" % re.escape(key), lines[i]):
            lines[i] = "%s = %s" % (key, value)
            return "\n".join(lines) + "\n"
    j = end
    while j > start + 1 and not lines[j - 1].strip():
        j -= 1
    lines.insert(j, "%s = %s" % (key, value))
    return "\n".join(lines) + "\n"


# What the Settings tab can change: (section, key, kind, choices / limits, label)
SETTINGS = [
    ("box", "label", "text", 15, "Box name (shown on the display)"),
    ("area", "state", "state", None, "State (local radio channels)"),
    ("area", "counties", "text", 120, "Counties (comma-separated; empty: the whole state)"),
    ("area", "gps", "choice", ["auto", "off"], "Follow a GPS puck when one is plugged in"),
    ("area", "radius_km", "number", (5, 150), "GPS radius (km)"),
    ("sdr", "enabled", "choice", ["auto", "off"], "SDR listening"),
    ("sdr", "dongles", "choice", ["1", "2"], "RTL-SDR dongles"),
    ("sdr", "gain", "text", 6, "SDR gain (dB, or auto)"),
    ("sdr", "threshold_db", "number", (4, 30), "SDR threshold (dB above usual)"),
    ("update", "branch", "choice", ["main", "test-branch"], "Updates from"),
]
STATES = ("AL AK AZ AR CA CO CT DE DC FL GA HI ID IL IN IA KS KY LA ME MD MA MI MN MS MO MT NE NV NH NJ NM NY NC ND OH "
          "OK OR PA RI SC SD TN TX UT VT VA WA WV WI WY PR").split()


def validate(form):
    """{(section, key): value} for the posted settings; raises ValueError with a readable reason."""
    out = {}
    for sec, key, kind, arg, label in SETTINGS:
        name = "%s.%s" % (sec, key)
        if name not in form:
            continue
        v = str(form[name]).strip()
        if kind == "text":
            v = re.sub(r"[^A-Za-z0-9 ,.'_-]", "", v)[:arg]
        elif kind == "state":
            v = v.upper()
            if v and v not in STATES:
                raise ValueError("%s: not a state" % label)
        elif kind == "choice":
            if v not in arg:
                raise ValueError("%s: choose %s" % (label, " or ".join(arg)))
        elif kind == "number":
            try:
                x = float(v)
            except ValueError:
                raise ValueError("%s: a number" % label)
            if not arg[0] <= x <= arg[1]:
                raise ValueError("%s: %g to %g" % (label, arg[0], arg[1]))
            v = ("%g" % x)
        out[(sec, key)] = v
    if "sdr.gain" in form and out.get(("sdr", "gain")) not in (None, "auto") and not re.fullmatch(r"\d{1,2}(\.\d)?", out[("sdr", "gain")]):
        raise ValueError("SDR gain: a number of dB, or auto")
    return out


# ---------------------------------------------------------------- the server
class Handler(http.server.BaseHTTPRequestHandler):
    server_version = "EasyScreen-Pi"
    app = None                                     # set by serve()

    def log_message(self, fmt, *a):
        log.debug("%s %s", self.address_string(), fmt % a)

    def _session(self):
        c = self.headers.get("Cookie", "")
        m = re.search(r"es_session=([A-Za-z0-9_-]+)", c)
        if not m:
            return False
        exp = self.app.sessions.get(m.group(1))
        return bool(exp and exp > time.time())

    def _send(self, code, body, ctype="application/json", headers=None):
        if not isinstance(body, bytes):
            body = (json.dumps(body) if ctype == "application/json" else body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype + "; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        for k, v in (headers or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def _body(self):
        n = min(int(self.headers.get("Content-Length") or 0), 65536)
        raw = self.rfile.read(n) if n else b""
        if "json" in (self.headers.get("Content-Type") or ""):
            try:
                return json.loads(raw or b"{}")
            except ValueError:
                return {}
        return {k: v[0] for k, v in parse_qs(raw.decode(errors="replace")).items()}

    def do_GET(self):
        path = urlparse(self.path).path
        if path == "/":
            return self._send(200, PAGE if self._session() else LOGIN.replace("__MSG__", self.app.login_note()), "text/html")
        if not self._session():
            return self._send(401, {"error": "log in"})
        if path == "/api/status":
            return self._send(200, self.app.status())
        if path == "/api/settings":
            return self._send(200, self.app.settings())
        if path == "/api/log":
            return self._send(200, {"log": self.app.journal()})
        if path == "/api/wifi":
            return self._send(200, {"networks": self.app.wifi_list()})
        if path == "/api/job":
            return self._send(200, self.app.job)
        self._send(404, {"error": "not found"})

    def do_POST(self):
        path = urlparse(self.path).path
        if path == "/login":
            f = self._body()
            stored = self.app.cfg.web_password
            if stored and check_password(f.get("password", ""), stored):
                tok = secrets.token_urlsafe(24)
                self.app.sessions[tok] = time.time() + SESSION_S
                return self._send(303, b"", "text/html", {"Location": "/",
                                  "Set-Cookie": "es_session=%s; HttpOnly; SameSite=Strict; Path=/; Max-Age=%d" % (tok, SESSION_S)})
            time.sleep(1.5)                             # slows down guessing
            return self._send(200, LOGIN.replace("__MSG__", "Wrong password." if stored else self.app.login_note()), "text/html")
        if not self._session() or self.headers.get("X-ES") != "1":
            return self._send(401, {"error": "log in"})
        f = self._body()
        try:
            if path == "/api/settings":
                return self._send(200, self.app.save_settings(f))
            if path == "/api/update/check":
                return self._send(200, self.app.start_job("check"))
            if path == "/api/update/install":
                return self._send(200, self.app.start_job("install", f.get("parts") or []))
            if path == "/api/wifi/add":
                return self._send(200, self.app.wifi_add(f.get("ssid", ""), f.get("password", "")))
            if path == "/api/action":
                return self._send(200, self.app.action(f.get("do", "")))
            if path == "/logout":
                return self._send(200, {"ok": True}, headers={"Set-Cookie": "es_session=; Path=/; Max-Age=0"})
        except ValueError as e:
            return self._send(400, {"error": str(e)})
        except Exception as e:                          # shown on the page, so it can be sent along
            log.warning("%s failed: %s", path, e)
            return self._send(500, {"error": str(e)})
        self._send(404, {"error": "not found"})


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def serve(app, port):
    Handler.app = app
    srv = Server(("", port), Handler)
    threading.Thread(target=srv.serve_forever, name="web", daemon=True).start()
    log.info("phone page on port %d (http://easyscreen-pi.local%s)", port, "" if port == 80 else ":%d" % port)
    return srv


LOGIN = """<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>EasyScreen Pi box</title><style>
body{font:16px/1.4 system-ui,sans-serif;margin:0;background:#0f1217;color:#e6e9ef;display:flex;min-height:100vh;align-items:center;justify-content:center}
form{background:#181c23;border:1px solid #2a303b;border-radius:14px;padding:22px;width:min(340px,90vw)}
h1{font-size:19px;margin:0 0 14px}h1 b{color:#ff9a00}input,button{font:inherit;width:100%;box-sizing:border-box;padding:11px;border-radius:9px;border:1px solid #363d4a;background:#20252e;color:inherit;margin:6px 0}
button{background:linear-gradient(90deg,#ffb000,#ff9a00);color:#1a1100;font-weight:700;border:0}.m{color:#9aa4b4;font-size:14px}
</style></head><body><form method="post" action="/login"><h1>Easy<b>Screen</b> Pi box</h1>
<input type="password" name="password" placeholder="Pi password" autocomplete="current-password" autofocus>
<button>Log in</button><div class="m">__MSG__</div></form></body></html>"""

PAGE = r"""<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>EasyScreen Pi box</title><style>
:root{--bg:#0f1217;--card:#181c23;--line:#2a303b;--tx:#e6e9ef;--mu:#9aa4b4;--am:#ff9a00;--ok:#3ccf85;--bad:#ff6b6b}
*{box-sizing:border-box}body{font:15px/1.45 system-ui,sans-serif;margin:0;background:var(--bg);color:var(--tx)}
header{padding:12px 14px;display:flex;align-items:center;gap:10px;border-bottom:1px solid var(--line)}header h1{font-size:17px;margin:0;flex:1}header h1 b{color:var(--am)}
nav{display:flex;overflow-x:auto;gap:6px;padding:10px 12px;position:sticky;top:0;background:var(--bg);border-bottom:1px solid var(--line)}
nav button{flex:none}main{padding:12px;max-width:720px;margin:0 auto}.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:12px 14px;margin:0 0 12px}
.card h2{font-size:15px;margin:0 0 8px}button,select,input{font:inherit;color:inherit;background:#20252e;border:1px solid #363d4a;border-radius:9px;padding:9px 12px}
button.pri{background:linear-gradient(90deg,#ffb000,#ff9a00);color:#1a1100;border:0;font-weight:700}button.on{background:var(--am);color:#1a1100;border-color:var(--am)}
button:disabled{opacity:.45}.row{display:flex;justify-content:space-between;gap:10px;padding:5px 0;border-bottom:1px solid #222832}.row:last-child{border:0}
.row span:first-child{color:var(--mu)}.ok{color:var(--ok)}.bad{color:var(--bad)}.mu{color:var(--mu);font-size:13px}label{display:block;margin:8px 0 3px;color:var(--mu);font-size:13px}
input,select{width:100%}pre{white-space:pre-wrap;font:12px/1.4 ui-monospace,monospace;background:#0a0c10;border-radius:9px;padding:10px;max-height:60vh;overflow:auto}
.hit{padding:5px 0;border-bottom:1px solid #222832}.hit b{color:var(--am)}.btns{display:flex;flex-wrap:wrap;gap:8px;margin-top:8px}
</style></head><body>
<header><h1>Easy<b>Screen</b> Pi box</h1><button id="out">Log out</button></header>
<nav><button data-t="status" class="on">Status</button><button data-t="settings">Settings</button><button data-t="update">Update</button><button data-t="wifi">Wi-Fi</button><button data-t="tools">Tools</button></nav>
<main>
<section id="t-status"><div class="card"><h2>Now</h2><div id="st"></div></div><div class="card"><h2>Hits on the display</h2><div id="hits" class="mu">None.</div></div></section>
<section id="t-settings" hidden><div class="card"><h2>Settings</h2><div id="set"></div><div class="btns"><button class="pri" id="save">Save and restart</button></div><div class="mu" id="setmsg"></div></div></section>
<section id="t-update" hidden><div class="card"><h2>Update from GitHub</h2><div class="mu">Uses the phone's hotspot (or home Wi-Fi). Nothing changes until you tap Install. Best while parked.</div>
<div class="btns"><button class="pri" id="check">Check for updates</button></div><div id="upd"></div><pre id="job" hidden></pre></div></section>
<section id="t-wifi" hidden><div class="card"><h2>Saved Wi-Fi networks</h2><div id="nets" class="mu"></div></div>
<div class="card"><h2>Add a network</h2><label>Name (SSID)</label><input id="wssid" autocomplete="off"><label>Password</label><input id="wpsk" type="password" autocomplete="off">
<div class="btns"><button class="pri" id="wadd">Add</button></div><div class="mu" id="wmsg"></div></div></section>
<section id="t-tools" hidden><div class="card"><h2>Tools</h2><div class="btns">
<button data-a="restart">Restart the service</button><button data-a="forget-rides">Forget devices riding in my car</button>
<button data-a="repair">Pair with the display again</button><button data-a="protect-on">Protect the SD card (restarts)</button>
<button data-a="protect-off">Unprotect the SD card (restarts)</button><button data-a="reboot">Restart the Pi</button></div><div class="mu" id="amsg"></div></div>
<div class="card"><h2>Log</h2><div class="btns"><button id="logb">Show the log</button><button id="logc">Copy</button></div><pre id="log" hidden></pre></div></section>
</main><script>
const $=id=>document.getElementById(id),esc=s=>String(s??"").replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]));
async function api(p,b){const r=await fetch(p,b===undefined?{}:{method:"POST",headers:{"Content-Type":"application/json","X-ES":"1"},body:JSON.stringify(b)});
 if(r.status===401){location.reload();throw new Error("log in")}const j=await r.json();if(!r.ok)throw new Error(j.error||r.status);return j}
document.querySelectorAll("nav button").forEach(b=>b.onclick=()=>{document.querySelectorAll("nav button").forEach(x=>x.classList.toggle("on",x===b));
 document.querySelectorAll("main section").forEach(s=>s.hidden=s.id!=="t-"+b.dataset.t);if(b.dataset.t==="settings")loadSet();if(b.dataset.t==="wifi")loadNets()});
const row=(k,v,c)=>`<div class="row"><span>${esc(k)}</span><span class="${c||""}">${esc(v)}</span></div>`;
async function loadSt(){try{const s=await api("/api/status");
 $("st").innerHTML=row("Version",s.version)+row("Display",s.display.up?"linked "+s.display.address:"not linked"+(s.display.address?" ("+s.display.address+")":" (not paired yet)"),s.display.up?"ok":"bad")
 +row("Spotter",s.spotter.up?(s.spotter.fw+" on "+s.spotter.port+", BT "+s.spotter.ble+"/s, Wi-Fi "+s.spotter.wifi+"/s"):"not found",s.spotter.up?"ok":"bad")
 +s.sdr.map(d=>row(d.name,d.bands.join(", "))).join("")+row("Area",s.area||"(none set)")+row("GPS",s.gps)+row("Speed source",s.speed)
 +row("Network",s.net.ssid?s.net.ssid+" ("+s.net.ip+")":s.net.ip||"?")+row("SD card",s.protected?"protected (read-only)":"writable",s.protected?"ok":"");
 $("hits").innerHTML=s.hits.length?s.hits.map(h=>`<div class="hit"><b>${esc(h.score>=70?"! ":"")}${esc(h.rule)}</b> ${esc(h.name)} <span class="mu">${esc(h.rssi)} · ${esc(h.ago)} s ago</span></div>`).join(""):"None."}catch(e){}}
loadSt();setInterval(()=>{if(!$("t-status").hidden)loadSt()},3000);
async function loadSet(){const s=await api("/api/settings");$("set").innerHTML=s.fields.map(f=>{const id="s_"+f.name.replace(".","_");
 let inp=f.choices?`<select id="${id}">${f.choices.map(c=>`<option${c===f.value?" selected":""}>${esc(c)}</option>`).join("")}</select>`:`<input id="${id}" value="${esc(f.value)}">`;
 return `<label>${esc(f.label)}</label>${inp}`}).join("");$("set").dataset.names=JSON.stringify(s.fields.map(f=>f.name))}
$("save").onclick=async()=>{const b={};JSON.parse($("set").dataset.names||"[]").forEach(n=>b[n]=$("s_"+n.replace(".","_")).value);
 try{const r=await api("/api/settings",b);$("setmsg").textContent=r.message}catch(e){$("setmsg").textContent="Not saved: "+e.message}};
let polling=null;function showJob(j){$("job").hidden=!j.lines.length;$("job").textContent=j.lines.join("\n");
 if(j.result&&j.kind==="check"){const u=j.result;let h="";
  h+=row("Pi program",u.pi.have+(u.pi.update?" → "+u.pi.new+" ("+u.pi.files+" files)":" (current)"),u.pi.update?"":"ok");
  h+=row("Radio channels",u.channels.state?(u.channels.update?"new data for "+u.channels.state:(u.channels.available?"current":"none on GitHub yet")):"no state set",u.channels.update?"":"ok");
  h+=row("Spotter firmware",u.spotter.have+(u.spotter.update?" → "+u.spotter.new:" (current)"),u.spotter.update?"":"ok");
  const parts=["pi","channels","spotter"].filter(k=>u[k].update);
  h+=parts.length?`<div class="btns"><button class="pri" id="inst">Install ${parts.length} update${parts.length>1?"s":""}</button></div>`:`<div class="mu">Everything is current (branch ${esc(u.branch)}).</div>`;
  $("upd").innerHTML=h;if(parts.length)$("inst").onclick=()=>run("/api/update/install",{parts})}}
async function run(p,b){$("check").disabled=true;try{await api(p,b||{})}catch(e){$("upd").textContent=e.message;$("check").disabled=false;return}
 clearInterval(polling);polling=setInterval(async()=>{let j;try{j=await api("/api/job")}catch(e){return}showJob(j);if(!j.running){clearInterval(polling);$("check").disabled=false;
  if(j.error)$("upd").innerHTML+=`<div class="bad">${esc(j.error)}</div>`;if(j.kind==="install"&&!j.error)$("upd").innerHTML=`<div class="ok">Done. ${esc(j.note||"")}</div>`}},1000)}
$("check").onclick=()=>run("/api/update/check");
async function loadNets(){const r=await api("/api/wifi");$("nets").innerHTML=r.networks.length?r.networks.map(n=>row(n.name,n.active?"connected":"",n.active?"ok":"")).join(""):"None found."}
$("wadd").onclick=async()=>{try{const r=await api("/api/wifi/add",{ssid:$("wssid").value,password:$("wpsk").value});$("wmsg").textContent=r.message;$("wpsk").value="";loadNets()}catch(e){$("wmsg").textContent="Not added: "+e.message}};
document.querySelectorAll("[data-a]").forEach(b=>b.onclick=async()=>{if(["reboot","protect-on","protect-off"].includes(b.dataset.a)&&!confirm(b.textContent+"?"))return;
 try{const r=await api("/api/action",{do:b.dataset.a});$("amsg").textContent=r.message}catch(e){$("amsg").textContent=e.message}});
$("logb").onclick=async()=>{const r=await api("/api/log");$("log").hidden=false;$("log").textContent=r.log;$("log").scrollTop=1e9};
$("logc").onclick=()=>navigator.clipboard&&navigator.clipboard.writeText($("log").textContent);
$("out").onclick=async()=>{await api("/logout",{});location.reload()};
</script></body></html>"""
