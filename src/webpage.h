#pragma once
#include <Arduino.h>

static const char PAGE_HTML[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>SmallTV Ultra Alt</title>
<style>
body{font-family:system-ui,-apple-system,Segoe UI,sans-serif;background:#0e1115;color:#d7dee6;margin:0;padding:12px;max-width:640px;margin:auto}
h1{font-size:17px;margin:4px 0 8px;color:#fff}
h2{font-size:14px;margin:0 0 8px;color:#19c2e0;font-weight:600}
section{background:#1a1f26;border:1px solid #2a323c;border-radius:8px;padding:10px 12px;margin-bottom:10px}
label{margin:3px 8px 3px 0;font-size:13px}
input,select{background:#0b0e12;border:1px solid #38424e;color:#e8eef5;border-radius:4px;padding:5px 6px;font-size:13px}
input[type=number]{width:72px}
input[type=range]{-webkit-appearance:none;appearance:none;width:160px;height:22px;background:transparent;border:0;padding:0;accent-color:#19c2e0}
input[type=range]::-webkit-slider-runnable-track{height:6px;border-radius:3px;background:#38424e}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:16px;height:16px;margin-top:-5px;border-radius:50%;background:#19c2e0;border:0}
input[type=range]::-moz-range-track{height:6px;border-radius:3px;background:#38424e}
input[type=range]::-moz-range-thumb{width:16px;height:16px;border:0;border-radius:50%;background:#19c2e0}
input[type=checkbox]{-webkit-appearance:none;appearance:none;width:16px;height:16px;padding:0;margin:0 4px 0 0;border:1px solid #38424e;border-radius:3px;background:#0b0e12;display:inline-block;vertical-align:middle;position:relative;cursor:pointer}
input[type=checkbox]:checked{background:#19c2e0;border-color:#19c2e0}
input[type=checkbox]:checked::after{content:"";position:absolute;left:4px;top:1px;width:5px;height:9px;border:solid #001219;border-width:0 2px 2px 0;transform:rotate(45deg)}
button{background:#19c2e0;color:#001219;border:0;border-radius:4px;padding:6px 11px;font-weight:600;cursor:pointer;margin:3px 4px 3px 0}
button.alt{background:#38424e;color:#e8eef5}
.tabs{display:flex;gap:4px;margin:0 0 10px;flex-wrap:wrap}
.tabbtn{background:#1a1f26;color:#93a2b3;border:1px solid #2a323c;border-radius:6px;padding:7px 12px;font-size:13px;font-weight:600;cursor:pointer;margin:0}
.tabbtn.active{background:#19c2e0;color:#001219;border-color:#19c2e0}
.tabpanel{display:none}
.tabpanel.active{display:block}
.note{font-size:12px;color:#93a2b3;line-height:1.45;margin:6px 0 2px}
.row{margin:5px 0;font-size:13px}
#st{font-size:12px;color:#93a2b3;margin-bottom:8px;line-height:1.5}
.res{padding:5px 7px;border:1px solid #38424e;border-radius:4px;margin:3px 0;cursor:pointer;font-size:13px}
.res:hover{background:#24303b}
#msg{font-size:12px;color:#39ff6a;white-space:pre-wrap;margin-top:4px}
progress{width:100%;height:8px}
.banner{background:#3a2a00;border:1px solid #ffb300;color:#ffd75e;padding:8px;border-radius:6px;margin-bottom:10px;display:none;font-size:13px}
input[type=color]{padding:0;width:32px;height:26px;border:1px solid #38424e;border-radius:4px;background:#0b0e12}
input[type=color]::-webkit-color-swatch-wrapper{padding:0}
input[type=color]::-webkit-color-swatch{border:0;border-radius:3px}
input[type=color]::-moz-color-swatch{border:0;border-radius:3px}
.tablewrap{overflow-x:auto}
.styletable{width:100%;border-collapse:collapse;font-size:13px;margin:4px 0 8px}
.styletable th{text-align:left;font-weight:600;color:#93a2b3;font-size:11px;text-transform:uppercase;letter-spacing:.04em;padding:4px 6px;border-bottom:1px solid #2a323c;white-space:nowrap}
.styletable td{padding:4px 6px;border-bottom:1px solid #222a33;vertical-align:middle;white-space:nowrap}
.styletable td:first-child{color:#e8eef5;font-weight:600}
.styletable td.dim{color:#52606d}
.styletable input[type=number]{width:56px}
.styletable select{max-width:96px}
.styletable input[type=color]{width:28px;height:24px}
</style></head><body>
<h1>SmallTV Ultra &middot; Alternative firmware</h1>
<div id="banner" class="banner"></div>
<div id="st">Loading&hellip;</div>

<nav class="tabs" role="tablist">
<button class="tabbtn active" data-tab="network" onclick="showTab('network')">Network</button>
<button class="tabbtn" data-tab="weather" onclick="showTab('weather')">Weather</button>
<button class="tabbtn" data-tab="time" onclick="showTab('time')">Time</button>
<button class="tabbtn" data-tab="style" onclick="showTab('style')">Style</button>
<button class="tabbtn" data-tab="firmware" onclick="showTab('firmware')">Firmware</button>
</nav>

<div id="tab-network" class="tabpanel active">
<section><h2>Network / Wi-Fi</h2>
<div class="row">SSID <input id="ssid" size="20"> <button class="alt" onclick="scan()">Scan</button></div>
<div id="aps"></div>
<div class="row">Password <input id="pass" type="password" size="20"></div>
<div class="row"><button onclick="saveWifi()">Save Wi-Fi &amp; restart</button>
<button class="alt" onclick="apMode()">Restart in AP setup mode</button></div>
<div class="note">Saving Wi-Fi restarts the device. In AP setup mode join <b>SmallTV-ALT-&hellip;</b> and open <b>http://192.168.4.1/</b>.</div>
</section>
</div>

<div id="tab-weather" class="tabpanel">
<section><h2>Weather</h2>
<div class="row">City: <b id="city">&mdash;</b></div>
<div class="row"><input id="q" placeholder="Search city, e.g. Berlin" size="22"> <button onclick="search()">Search</button></div>
<div id="results"></div>
<div class="row">Lat <input id="lat" type="number" step="0.0001"> Lon <input id="lon" type="number" step="0.0001"></div>
<div class="row">Units <select id="unit"><option value="0">&deg;C</option><option value="1">&deg;F</option></select>
Refresh <input id="refresh" type="number" min="5" max="240"> min</div>
<div class="row"><button onclick="saveWeather()">Save weather</button></div>
</section>
</div>

<div id="tab-time" class="tabpanel">
<section><h2>Time &amp; display</h2>
<div class="row">Brightness <input id="brt" type="range" min="0" max="100" oninput="bv.textContent=this.value"> <span id="bv"></span></div>
<div class="row"><label><input id="nen" type="checkbox"> Night dimming</label> from <select id="nstart"></select> to <select id="nend"></select> brightness <input id="nb2" type="number" min="0" max="100"></div>
<div class="row"><label><input id="tzm" type="checkbox"> Manual UTC offset</label> <input id="tzo" type="number" step="0.25"> h</div>
<div class="row"><button onclick="saveTime()">Save time settings</button></div>
<div class="note">Time is synchronized automatically from NTP / the weather service. Manual UTC offset overrides the API timezone offset; night dimming uses local time.</div>
</section>
</div>

<div id="tab-style" class="tabpanel">
<section><h2>Style</h2>
<div id="styleRows"></div>
<div class="row"><button onclick="saveStyle()">Apply Style</button>
<button class="alt" onclick="resetStyle()">Reset defaults</button>
<button class="alt" onclick="downloadStyle()">Download Style JSON</button></div>
<div class="row"><input id="st_file" type="file" accept=".json,application/json">
<button class="alt" onclick="uploadStyle()">Upload Style JSON</button></div>
<div class="note">Fonts come from the stock LittleFS VLW files. Weight is normal or synthetic bold; sizes are cap heights in pixels. The date/weekday line auto-scales to fill the width while keeping their configured size ratio; weekday size also controls the forecast day labels.</div>
</section>
</div>

<div id="tab-firmware" class="tabpanel">
<section><h2>Firmware update</h2>
<div class="row"><input id="fw" type="file" accept=".bin"></div>
<div class="row"><button onclick="upload()">Upload firmware</button></div>
<progress id="prg" max="100" value="0"></progress>
<div id="msg"></div>
</section>
<section><button class="alt" onclick="reboot()">Reboot</button></section>
</div>

<script>
const $=id=>document.getElementById(id);
let st={};
function showTab(name){
  document.querySelectorAll('.tabpanel').forEach(p=>p.classList.toggle('active', p.id==='tab-'+name));
  document.querySelectorAll('.tabbtn').forEach(b=>b.classList.toggle('active', b.dataset.tab===name));
}
function hours(sel,v){ for(let h=0;h<24;h++){ let o=document.createElement('option'); o.value=h; o.textContent=String(h).padStart(2,'0')+':00'; sel.appendChild(o);} sel.value=v; }
hours($('nstart'),22); hours($('nend'),7);
async function refresh(){
  try{
    const r=await fetch('/api/status'); st=await r.json();
    $('st').textContent=`IP ${st.ip} · RSSI ${st.rssi} dBm · heap ${st.heap} B · ${st.time} · v${st.ver}`;
    $('banner').style.display=st.ap?'block':'none';
    $('banner').textContent='Setup mode: join the Wi-Fi "'+st.ap_ssid+'" and open http://192.168.4.1/';
    $('city').textContent=st.city||'not set';
    $('lat').value=st.lat; $('lon').value=st.lon; $('unit').value=st.unit; $('refresh').value=st.refresh;
    $('brt').value=st.brt; $('bv').textContent=st.brt;
    $('nen').checked=!!st.nen; $('nstart').value=st.nstart; $('nend').value=st.nend; $('nb2').value=st.nb2;
    $('tzm').checked=!!st.tzm; $('tzo').value=st.tzo;
    if(!$('ssid').value) $('ssid').value=st.ssid||'';
  }catch(e){ $('st').textContent='device not reachable'; }
}
async function post(url,data){
  const body=new URLSearchParams(data||{});
  const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
  return r.text();
}
async function search(){
  const q=$('q').value.trim(); if(!q) return;
  $('results').textContent='Searching…';
  try{
    const r=await fetch('/api/search?q='+encodeURIComponent(q)); const a=await r.json();
    if(!a.length){ $('results').textContent='No match'; return; }
    $('results').innerHTML='';
    a.forEach(x=>{
      const d=document.createElement('div'); d.className='res';
      d.textContent=x.name+(x.admin1?', '+x.admin1:'')+(x.country?', '+x.country:'')+'  ['+x.lat.toFixed(2)+', '+x.lon.toFixed(2)+']';
      d.onclick=()=>{ $('lat').value=x.lat; $('lon').value=x.lon; $('q').value='';
        $('city').textContent=x.name+(x.country?', '+x.country:'');
        window._city=x.name+(x.country?', '+x.country:''); $('results').innerHTML=''; };
      $('results').appendChild(d);
    });
  }catch(e){ $('results').textContent='Search failed'; }
}
async function saveWeather(){
  const t=await post('/api/config',{lat:$('lat').value,lon:$('lon').value,city:window._city||'',unit:$('unit').value,refresh:$('refresh').value});
  window._city='';
  await refresh(); $('st').textContent='Saved: '+t;
}
async function saveTime(){
  const t=await post('/api/config',{brt:$('brt').value,nen:$('nen').checked?1:0,nstart:$('nstart').value,nend:$('nend').value,nb2:$('nb2').value,tzm:$('tzm').checked?1:0,tzo:$('tzo').value});
  await refresh(); $('st').textContent='Saved: '+t;
}
async function scan(){
  $('aps').textContent='Scanning…';
  try{
    const r=await fetch('/api/scan'); const a=await r.json();
    $('aps').innerHTML='';
    a.forEach(x=>{ const d=document.createElement('div'); d.className='res';
      d.textContent=x.s+(x.e?' 🔒':'')+' ('+x.r+' dBm)';
      d.onclick=()=>{ $('ssid').value=x.s; $('aps').innerHTML=''; }; $('aps').appendChild(d); });
  }catch(e){ $('aps').textContent='Scan failed'; }
}
async function saveWifi(){
  if(!confirm('Save Wi-Fi and restart?')) return;
  const t=await post('/api/wifi',{ssid:$('ssid').value,pass:$('pass').value});
  $('st').textContent=t; setTimeout(refresh, 6000);
}
async function apMode(){ if(!confirm('Restart into Wi-Fi setup mode (AP)?')) return; await post('/api/apmode'); $('st').textContent='Restarting in AP mode...'; }
async function reboot(){ if(!confirm('Reboot?')) return; await post('/api/reboot'); $('st').textContent='Rebooting...'; }
function upload(){
  const f=$('fw').files[0]; if(!f){ $('msg').textContent='Choose a .bin file first'; return; }
  const fd=new FormData(); fd.append('firmware', f, f.name);
  const x=new XMLHttpRequest(); x.open('POST','/update');
  x.upload.onprogress=e=>{ if(e.lengthComputable) $('prg').value=Math.round(e.loaded*100/e.total); };
  x.onload=()=>{ $('prg').value=100; $('msg').textContent=x.responseText; };
  x.onerror=()=>{ $('msg').textContent='Upload failed'; };
  $('msg').textContent='Uploading '+f.name+' ('+Math.round(f.size/1024)+' KB)...';
  x.send(fd);
}
const STYLE_DEFS=[['clock','Clock',20,58,true],['seconds','Seconds',10,28,false],['date','Date',8,20,false],['day','Weekday',8,20,false],['high','High',8,16,false],['low','Low',8,16,false],['curtemp','Current',8,16,false]];
const STYLE_DEFAULT={clock:{f:0,s:58,w:0,c:0xFFFF},seconds:{f:0,s:24,w:0,c:0x8EDF},date:{f:0,s:20,w:0,c:0x3FED},day:{f:5,s:20,w:0,c:0x3FED},high:{f:0,s:13,w:0,c:0xF527},low:{f:0,s:13,w:0,c:0x8EDF},curtemp:{f:0,s:13,w:0,c:0xFFFF},accent:0xF527,border:0x130E,bg:0,cur_icon:42,fc_icon:64,bottom_margin:2};
let stStyle=STYLE_DEFAULT;
function c565hex(c){let r=(c>>11)&31,g=(c>>5)&63,b=c&31;r=(r*255/31)|0;g=(g*255/63)|0;b=(b*255/31)|0;return '#'+[r,g,b].map(v=>v.toString(16).padStart(2,'0')).join('');}
function hex565(h){const n=parseInt(h.slice(1),16);return ((n>>16&248)<<8)|((n>>8&252)<<3)|((n&255)>>3);}
function buildStyleRows(fonts){
  let rows='';
  for(const [k,label,min,max,accent] of STYLE_DEFS){
    const e=stStyle[k]||STYLE_DEFAULT[k];
    const opts=fonts.map((n,i)=>`<option value="${i}"${i===e.f?' selected':''}>${n}</option>`).join('');
    rows+=`<tr><td>${label}</td><td><select id="st_${k}_f">${opts}</select></td><td><input id="st_${k}_s" type="number" min="${min}" max="${max}" value="${e.s}"> px</td><td><select id="st_${k}_w"><option value="0">normal</option><option value="1"${e.w?' selected':''}>bold</option></select></td><td><input id="st_${k}_c" type="color" value="${c565hex(e.c)}"></td><td>${accent?`<input id="st_accent" type="color" value="${c565hex(stStyle.accent)}">`:'<span class="dim">—</span>'}</td></tr>`;
  }
  rows+=`<tr><td>Current icon</td><td class="dim">—</td><td><input id="st_cur_icon" type="number" min="20" max="48" value="${stStyle.cur_icon||42}"> px</td><td class="dim">—</td><td class="dim">—</td><td class="dim">—</td></tr>`;
  rows+=`<tr><td>Forecast icon</td><td class="dim">—</td><td><input id="st_fc_icon" type="number" min="24" max="72" value="${stStyle.fc_icon||64}"> px</td><td class="dim">—</td><td class="dim">—</td><td class="dim">—</td></tr>`;
  rows+=`<tr><td>Bottom margin</td><td class="dim">—</td><td><input id="st_bottom_margin" type="number" min="0" max="20" value="${stStyle.bottom_margin??2}"> px</td><td class="dim">—</td><td class="dim">—</td><td class="dim">—</td></tr>`;
  rows+=`<tr><td>Grid lines</td><td class="dim">—</td><td class="dim">—</td><td class="dim">—</td><td><input id="st_border" type="color" value="${c565hex(stStyle.border)}"></td><td class="dim">—</td></tr>`;
  rows+=`<tr><td>Background</td><td class="dim">—</td><td class="dim">—</td><td class="dim">—</td><td><input id="st_bg" type="color" value="${c565hex(stStyle.bg)}"></td><td class="dim">—</td></tr>`;
  $('styleRows').innerHTML=`<div class="tablewrap"><table class="styletable"><thead><tr><th>Element</th><th>Font</th><th>Size</th><th>Weight</th><th>Color</th><th>Accent</th></tr></thead><tbody>${rows}</tbody></table></div>`;
  $('st_border').value=c565hex(stStyle.border);
  $('st_bg').value=c565hex(stStyle.bg);
}
async function loadStyle(){
  try{
    const r=await fetch('/api/style'); const d=await r.json();
    stStyle=d; buildStyleRows(d.fonts||[]);
  }catch(e){ buildStyleRows(['DX60','AF120','AF80','AF40','DD120','Alibaba20','apps']); }
}
function readStyleForm(){
  const d={};
  for(const [k] of STYLE_DEFS){
    d[k]={f:+$('st_'+k+'_f').value,s:+$('st_'+k+'_s').value,w:+$('st_'+k+'_w').value,c:hex565($('st_'+k+'_c').value)};
  }
  d.accent=hex565($('st_accent').value); d.border=hex565($('st_border').value); d.bg=hex565($('st_bg').value);
  d.cur_icon=+$('st_cur_icon').value; d.fc_icon=+$('st_fc_icon').value; d.bottom_margin=+$('st_bottom_margin').value;
  return d;
}
function styleJsonText(d){
  const keys=['clock','seconds','date','day','high','low','curtemp'];
  const quoted=keys.map(k=>JSON.stringify(k));
  const maxLen=Math.max(...quoted.map(k=>k.length));
  const lines=['{'];
  keys.forEach((k,i)=>{
    const qk=quoted[i], e=d[k]||STYLE_DEFAULT[k];
    const pad=' '.repeat(maxLen-qk.length+1);
    lines.push(`  ${qk}:${pad}{ "f": ${e.f}, "s": ${e.s}, "w": ${e.w}, "c": ${e.c} },`);
  });
  lines.push(`  "accent": ${d.accent},`);
  lines.push(`  "border": ${d.border},`);
  lines.push(`  "bg": ${d.bg},`);
  lines.push(`  "cur_icon": ${d.cur_icon},`);
  lines.push(`  "fc_icon": ${d.fc_icon},`);
  lines.push(`  "bottom_margin": ${d.bottom_margin}`);
  lines.push('}');
  return lines.join('\n');
}
async function saveStyle(){
  const d=readStyleForm();
  const r=await fetch('/api/style',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(d)});
  $('st').textContent='Style applied: '+await r.text();
}
function downloadStyle(){
  try{
    const blob=new Blob([styleJsonText(readStyleForm())+'\n'],{type:'application/json'});
    const a=document.createElement('a');
    a.href=URL.createObjectURL(blob);
    a.download='smalltv-style.json';
    document.body.appendChild(a); a.click(); a.remove();
    URL.revokeObjectURL(a.href);
    $('st').textContent='Style JSON downloaded';
  }catch(e){ $('st').textContent='Style download failed'; }
}
async function resetStyle(){
  try{
    const r=await fetch('/api/style/defaults'); const d=await r.json();
    stStyle=d; buildStyleRows(d.fonts||STYLE_FONTS); $('st').textContent='Baked-in defaults loaded; press Apply Style';
  }catch(e){
    stStyle=JSON.parse(JSON.stringify(STYLE_DEFAULT)); buildStyleRows(STYLE_FONTS); $('st').textContent='Defaults loaded; press Apply Style';
  }
}
async function uploadStyle(){
  const f=$('st_file').files[0]; if(!f){ $('st').textContent='Choose a style .json first'; return; }
  const fd=new FormData(); fd.append('style', f, f.name);
  try{
    const r=await fetch('/api/style/upload',{method:'POST',body:fd});
    const t=await r.text();
    $('st').textContent='Style upload: '+t;
    if(r.ok) await loadStyle();
  }catch(e){ $('st').textContent='Style upload failed'; }
}
let STYLE_FONTS=['DX60','AF120','AF80','AF40','DD120','Alibaba20','apps'];
refresh(); loadStyle(); setInterval(refresh, 15000);
</script>
</body></html>
)HTML";

