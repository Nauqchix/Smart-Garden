#include "web_local.h"

#include <WebServer.h>

namespace web {
namespace {
WebServer server(80);
StatusFn statusFn = nullptr;
PumpFn pumpFn = nullptr;
ModeFn modeFn = nullptr;

const char PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Smart Garden Hub</title>
<style>body{font-family:system-ui,sans-serif;margin:16px;background:#eef3ee;color:#1b1b1b}
h1{font-size:20px}.g{display:grid;grid-template-columns:repeat(auto-fill,minmax(140px,1fr));gap:10px}
.c{background:#fff;border-radius:8px;padding:12px}.l{font-size:12px;color:#666}.v{font-size:22px;font-weight:600}
button{padding:10px 14px;margin:4px 4px 0 0;border:1px solid #2e7d32;background:#fff;color:#2e7d32;border-radius:6px}
button.on{background:#2e7d32;color:#fff}</style></head><body>
<h1>Smart Garden Hub (Local)</h1><div class="g" id="cards"></div>
<h3>Pump Relay (Node 1)</h3><button onclick="pump(1)">ON</button><button onclick="pump(0)">OFF</button>
<h3>Mode</h3><div id="modes"></div>
<script>
const F=[["soil_pct","Soil","%"],["temperature","Temperature","°C"],["humidity","Humidity","%"],
["lux","Light","lx"],["rain_pct","Rain / Water","%"],["relay_on","Pump",""],["mode","Mode",""],
["pump_trigger","Trigger",""],["garden_state","State",""],["next_irrigation","Next",""],
["node1_online","Node 1",""],["mqtt","CoreIOT",""]];
async function refresh(){const s=await (await fetch('/api/status')).json();
document.getElementById('cards').innerHTML=F.map(([k,l,u])=>{let v=s[k];
if(typeof v==='boolean')v=v?'ON':'OFF';if(v===undefined||v===null)v='-';
return `<div class="c"><div class="l">${l}</div><div class="v">${v}${u&&v!=='-'?' '+u:''}</div></div>`}).join('');
document.getElementById('modes').innerHTML=['MANUAL','AUTO','SCHEDULE','AI'].map(m=>
`<button class="${s.mode===m?'on':''}" onclick="mode('${m}')">${m}</button>`).join('');}
async function pump(on){await fetch('/api/pump?on='+on,{method:'POST'});refresh();}
async function mode(m){await fetch('/api/mode?m='+m,{method:'POST'});refresh();}
setInterval(refresh,2000);refresh();
</script></body></html>)HTML";

void sendJson(int code, const JsonDocument &d) {
    String out;
    serializeJson(d, out);
    server.send(code, "application/json", out);
}
}  // namespace

void begin(StatusFn s, PumpFn p, ModeFn m) {
    statusFn = s;
    pumpFn = p;
    modeFn = m;
    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", PAGE); });
    server.on("/api/status", HTTP_GET, [] {
        JsonDocument d;
        if (statusFn) statusFn(d);
        sendJson(200, d);
    });
    server.on("/api/pump", HTTP_POST, [] {
        JsonDocument d;
        d["success"] = server.hasArg("on") && pumpFn && pumpFn(server.arg("on") == "1");
        sendJson(d["success"] ? 200 : 400, d);
    });
    server.on("/api/mode", HTTP_POST, [] {
        JsonDocument d;
        d["success"] = server.hasArg("m") && modeFn && modeFn(server.arg("m").c_str());
        sendJson(d["success"] ? 200 : 400, d);
    });
    server.begin();
}

void loop() { server.handleClient(); }

}  // namespace web
