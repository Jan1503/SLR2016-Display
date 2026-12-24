// The web UI, one page. Talks to /api/* with fetch().
#pragma once
#include <Arduino.h>

static const char WEB_PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SLR2016-Display</title>
<style>
:root{--bg:#111;--card:#1c1c1c;--fg:#ddd;--dim:#888;--red:#ff2a2a;--line:#333}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:15px system-ui,sans-serif}
main{max-width:560px;margin:auto;padding:12px}
h1{font-size:20px;margin:8px 0 12px}
h2{font-size:15px;margin:0 0 10px;color:var(--dim);font-weight:600;text-transform:uppercase;letter-spacing:.05em}
section{background:var(--card);border-radius:10px;padding:14px;margin-bottom:12px}
#glass{background:#000;border-radius:8px;padding:10px 6px;font:bold 17px/1.25 ui-monospace,Consolas,monospace;
 color:var(--red);text-shadow:0 0 6px #f00a;white-space:pre;text-align:center;overflow:hidden}
label{display:flex;align-items:center;gap:10px;margin:8px 0}
label>span{min-width:90px;color:var(--dim)}
input,select,textarea,button{font:inherit;color:var(--fg);background:#262626;border:1px solid var(--line);border-radius:6px;padding:7px 9px}
input[type=text],input[type=password],select{flex:1;min-width:0}
input[type=range]{flex:1;padding:0;border:0;background:none;accent-color:#c22;margin:0}
.val{min-width:58px;text-align:right;color:var(--dim)}
.lines input{display:block;width:100%;margin:3px 0;font-family:ui-monospace,Consolas,monospace}
button{cursor:pointer;background:#333}
button.main{background:#a11;border-color:#c22;color:#fff}
.fx{display:flex;align-items:center;gap:8px;margin:4px 0}.fx span{flex:1}
.seg{display:flex;gap:6px}.seg button{flex:1}.seg button.on{background:#a11;border-color:#c22;color:#fff}
.row{display:flex;gap:8px;margin-top:8px}.row>*{flex:1}
#places button,#nets button{display:block;width:100%;text-align:left;margin:4px 0}
small{color:var(--dim)}
</style></head><body><main>
<h1>SLR2016-Display</h1>
<div id="glass"></div>

<section><h2>Mode</h2>
<div class="seg"><button data-mode="0">Clock</button><button data-mode="1">Text</button><button data-mode="2">Ticker</button></div>
<label><span>Brightness</span><input type="range" id="bright" min="0" max="100"><small class="val" id="bv"></small></label>
<label><span>Changes</span><select id="anim"><option value="0">at once</option><option value="1">split-flap</option><option value="2">decrypt</option></select></label>
<label><span>German</span><input type="checkbox" id="german"></label>
</section>

<section><h2>Effects</h2>
<small>In clock mode, below date and time, the weather takes turns with these effects.</small>
<div id="fx"></div>
<label><span>Weather</span><input type="range" id="clockSec" min="5" max="300" step="5"><small class="val" id="csv"></small></label>
<label><span>Each effect</span><input type="range" id="effectSec" min="5" max="120" step="5"><small class="val" id="esv"></small></label>
<small id="fxNow"></small>
</section>

<section><h2>Quotes</h2>
<small>For the Quotes effect. A saying is only taken if it fits the six rows below the clock.</small>
<div id="qs"></div>
<textarea id="own" rows="4" maxlength="470" style="width:100%;margin-top:6px" placeholder="Your own sayings, one per line"></textarea>
<div class="row"><button onclick="post({ownQuotes:$('own').value})">Save lines</button><button class="main" onclick="post({showEffect:1})">Show one now</button></div>
<small id="qNow"></small>
</section>

<section><h2>Text</h2>
<div class="lines" id="lines"></div>
<div class="row"><button onclick="clearLines()">Clear</button><button class="main" onclick="sendText()">Show</button></div>
</section>

<section><h2>Ticker</h2>
<input type="text" id="ticker" maxlength="240" style="width:100%">
<label><span>Speed</span><input type="range" id="tickerMs" min="30" max="500" step="10"><small class="val" id="msv"></small></label>
<button class="main" onclick="post({ticker:$('ticker').value,tickerMs:$('tickerMs').value,mode:2})" style="width:100%">Run</button>
</section>

<section><h2>Message</h2>
<input type="text" id="msg" style="width:100%" placeholder="Shown over everything for a while">
<div class="row"><select id="msgs"><option>5</option><option selected>15</option><option>60</option><option>300</option></select>
<button class="main" onclick="notify()">Show</button></div>
<small>Also from scripts: <code>/api/notify?text=Hello&amp;s=15</code></small>
</section>

<section><h2>Weather</h2>
<div id="placeNow"></div>
<div class="row"><input type="text" id="q" placeholder="Search a place"><button onclick="search()">Search</button></div>
<div id="places"></div>
<label><span>Time zone</span><select id="tz">
<option value="CET-1CEST,M3.5.0,M10.5.0/3">Central Europe</option>
<option value="GMT0BST,M3.5.0/1,M10.5.0">UK, Ireland</option>
<option value="EET-2EEST,M3.5.0/3,M10.5.0/4">Eastern Europe</option>
<option value="UTC0">UTC</option></select></label>
</section>

<section><h2>WiFi</h2>
<div id="wifiNow"></div>
<button onclick="scan()" style="width:100%;margin-top:8px">Search networks</button>
<div id="nets"></div>
<label><span>Network</span><input type="text" id="ssid"></label>
<label><span>Password</span><input type="password" id="pass"></label>
<label><span>Name</span><input type="text" id="host"></label>
<button class="main" onclick="wifi()" style="width:100%">Save and restart</button>
</section>

<section><h2>Home Assistant (MQTT)</h2>
<div id="mqttNow"></div>
<label><span>Broker</span><input type="text" id="mqttHost" placeholder="e.g. 192.168.1.10, empty: off"></label>
<label><span>Port</span><input type="number" id="mqttPort" min="1" max="65535"></label>
<label><span>User</span><input type="text" id="mqttUser" autocomplete="off"></label>
<label><span>Password</span><input type="password" id="mqttPass" autocomplete="new-password"></label>
<button class="main" onclick="mqtt()" style="width:100%">Save</button>
<small>Home Assistant finds the display by itself through MQTT discovery.</small>
</section>

<section><h2>Firmware</h2>
<div id="ver"></div>
<div class="row"><input type="file" id="fw" accept=".bin"><button onclick="upload()">Update</button></div>
<small id="up"></small>
</section>
</main>
<script>
const $=id=>document.getElementById(id);
let st={},busy=0,touched=0;
// The poll must not overwrite a control the user is working on. Phones fire no focus on sliders,
// so any touch counts for 4 s; a focused text field counts until it is left.
const editing=()=>{const a=document.activeElement;
 return Date.now()-touched<4000||(a&&(a.tagName=='SELECT'||(a.tagName=='INPUT'&&!['range','checkbox'].includes(a.type))));};
const enc=o=>new URLSearchParams(o);
async function post(o){busy++;try{const r=await fetch('/api/settings',{method:'POST',body:enc(o)});show(await r.json());}finally{busy--;}}
function show(s){
 st=s;$('glass').textContent=(s.screen.match(/.{1,16}/g)||[]).join('\n');
 document.querySelectorAll('[data-mode]').forEach(b=>b.classList.toggle('on',b.dataset.mode==s.mode));
 $('placeNow').textContent=s.place?`${s.place}${s.temp!==undefined?': '+s.temp.toFixed(1)+' °C, '+s.weather:''}`:'No place set.';
 $('mqttNow').textContent='Status: '+s.mqtt;
 if(!$('fx').children.length)s.effectNames.forEach((n,i)=>{const d=document.createElement('div');d.className='fx';
  d.innerHTML=`<input type="checkbox" data-fx="${i}"><span>${n}</span><button>Show</button>`;
  d.querySelector('input').onchange=()=>post({effects:[...document.querySelectorAll('[data-fx]')].reduce((m,e)=>m|(e.checked?1<<e.dataset.fx:0),0)});
  d.querySelector('button').onclick=()=>post({showEffect:i});$('fx').append(d);});
 $('fxNow').textContent=s.effectNow?'Now: '+s.effectNow:'';
 if(!$('qs').children.length)['German quotations (zitat-service.de)','Confucius (zitat-service.de)','Chuck Norris facts, English (chucknorris.io)','My own lines'].forEach((n,i)=>{
  const d=document.createElement('label');d.className='fx';d.innerHTML=`<input type="checkbox" data-q="${i}"><span>${n}</span>`;
  d.querySelector('input').onchange=()=>post({quoteSrc:[...document.querySelectorAll('[data-q]')].reduce((m,e)=>m|(e.checked?1<<e.dataset.q:0),0)});$('qs').append(d);});
 $('qNow').textContent='Fetching: '+s.quotes;
 $('mqttPass').placeholder=s.mqttPassSet?'(stored, empty keeps it)':'';
 $('wifiNow').textContent=s.online?`Connected to ${s.ssid}, ${s.ip}, ${s.rssi} dBm on channel ${s.channel}, AP ${s.bssid}`+(s.roam?`. Last look: ${s.roam}`:'')+(s.apChanges?`, ${s.apChanges} AP changes`:''):'Not connected.';
 $('ver').textContent='Version '+s.version+', up '+Math.floor(s.uptime/3600)+' h';
 if(editing())return;
 $('bright').value=s.bright;$('bv').textContent=s.bright+' %';$('anim').value=s.flap?(s.decrypt?2:1):0;$('german').checked=s.german;
 $('ticker').value=s.ticker;$('tickerMs').value=s.tickerMs;$('msv').textContent=s.tickerMs+' ms';
 const l=s.text.split('\n');document.querySelectorAll('#lines input').forEach((e,i)=>e.value=l[i]||'');
 $('tz').value=s.tz;
 document.querySelectorAll('[data-q]').forEach(e=>e.checked=!!(s.quoteSrc&1<<e.dataset.q));
 if(document.activeElement!==$('own'))$('own').value=s.ownQuotes;
 document.querySelectorAll('[data-fx]').forEach(e=>e.checked=!!(s.effects&1<<e.dataset.fx));
 $('clockSec').value=s.clockSec;$('csv').textContent=s.clockSec+' s';$('effectSec').value=s.effectSec;$('esv').textContent=s.effectSec+' s';
 $('mqttHost').value=s.mqttHost;$('mqttPort').value=s.mqttPort;$('mqttUser').value=s.mqttUser;
 $('ssid').value=$('ssid').value||s.ssid;$('host').value=$('host').value||s.host;
}
// one request at a time: the board serves them one after the other, a click must not queue behind polls
async function poll(){if(busy)return;busy++;try{show(await (await fetch('/api/status')).json());}catch(e){}finally{busy--;}}
for(let i=0;i<8;i++){const e=document.createElement('input');e.maxLength=16;$('lines').append(e);}
document.querySelectorAll('input,select').forEach(e=>['pointerdown','input','focus'].forEach(t=>e.addEventListener(t,()=>touched=Date.now())));
document.querySelectorAll('[data-mode]').forEach(b=>b.onclick=()=>post({mode:b.dataset.mode}));
$('bright').oninput=e=>$('bv').textContent=e.target.value+' %';
$('bright').onchange=e=>post({bright:e.target.value});
$('anim').onchange=e=>post({flap:e.target.value>0?1:0,decrypt:e.target.value==2?1:0});
$('german').onchange=e=>post({german:e.target.checked?1:0});
$('tickerMs').oninput=e=>$('msv').textContent=e.target.value+' ms';
$('tz').onchange=e=>post({tz:e.target.value});
$('clockSec').oninput=e=>$('csv').textContent=e.target.value+' s';
$('clockSec').onchange=e=>post({clockSec:e.target.value});
$('effectSec').oninput=e=>$('esv').textContent=e.target.value+' s';
$('effectSec').onchange=e=>post({effectSec:e.target.value});
function lines(){return [...document.querySelectorAll('#lines input')].map(e=>e.value).join('\n').replace(/\n+$/,'');}
function sendText(){post({text:lines(),mode:1});}
function clearLines(){document.querySelectorAll('#lines input').forEach(e=>e.value='');post({text:''});}
async function notify(){await fetch('/api/notify',{method:'POST',body:enc({text:$('msg').value,s:$('msgs').value})});setTimeout(poll,300);}
async function search(){
 const r=await (await fetch('https://geocoding-api.open-meteo.com/v1/search?count=6&language=de&name='+encodeURIComponent($('q').value))).json();
 $('places').innerHTML='';(r.results||[]).forEach(p=>{const b=document.createElement('button');
  b.textContent=[p.name,p.admin1,p.country].filter(x=>x).join(', ');
  b.onclick=()=>{post({place:p.name.slice(0,32),lat:p.latitude,lon:p.longitude});$('places').innerHTML='';};$('places').append(b);});
 if(!(r.results||[]).length)$('places').textContent='Nothing found.';
}
async function scan(){$('nets').textContent='Searching ...';const n=await (await fetch('/api/scan')).json();$('nets').innerHTML='';
 n.forEach(x=>{const b=document.createElement('button');b.textContent=`${x.ssid} (${x.rssi} dBm${x.open?', open':''})`;b.onclick=()=>{$('ssid').value=x.ssid;$('pass').focus();};$('nets').append(b);});}
async function wifi(){const r=await fetch('/api/wifi',{method:'POST',body:enc({ssid:$('ssid').value,pass:$('pass').value,host:$('host').value})});alert(await r.text());}
function upload(){const f=$('fw').files[0];if(!f)return;const x=new XMLHttpRequest(),d=new FormData();d.append('fw',f);
 x.upload.onprogress=e=>$('up').textContent=Math.round(e.loaded*100/e.total)+' %';
 x.onload=()=>$('up').textContent=x.responseText;x.open('POST','/update');x.send(d);}
poll();setInterval(poll,2000);
async function mqtt(){busy++;try{const r=await fetch('/api/mqtt',{method:'POST',body:enc({mqttHost:$('mqttHost').value,mqttPort:$('mqttPort').value,mqttUser:$('mqttUser').value,mqttPass:$('mqttPass').value})});$('mqttPass').value='';show(await r.json());}finally{busy--;}}
</script></body></html>)rawliteral";
