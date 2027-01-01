/* Clock & weather app UI logic (served from /apps/weather/js/weather-app.js). */
function hours(sel,v){ for(let h=0;h<24;h++){ let o=document.createElement('option'); o.value=h; o.textContent=String(h).padStart(2,'0')+':00'; sel.appendChild(o);} sel.value=v; }
function initTimeControls(){
  const s=$('nstart'), e=$('nend'); if(!s||!e) return;
  if(!s.options.length) hours(s,22);
  if(!e.options.length) hours(e,7);
}
function populateWeather(data){
  if(!$('city')) return;
  const s=data||st;
  $('city').textContent=s.city||'not set';
  $('lat').value=s.lat; $('lon').value=s.lon; $('unit').value=s.unit; $('refresh').value=s.refresh;
}
function populateTime(data){
  if(!$('brt')) return;
  const s=data||st;
  $('brt').value=s.brt; $('bv').textContent=s.brt;
  $('nen').checked=!!s.nen; $('nstart').value=s.nstart; $('nend').value=s.nend; $('nb2').value=s.nb2;
  $('tzm').checked=!!s.tzm; $('tzo').value=s.tzo;
}
function populateDeviceWeather(data){
  if(!$('dvWxAt')) return;
  const s=data||st;
  $('dvWxAt').textContent=s.weather_attempted?s.weather_at:'never';
  $('dvWxDur').textContent=s.weather_ms!==undefined?s.weather_ms+' ms':'—';
  let res='—';
  if(s.weather_attempted) res=(s.weather_ok?'OK':'Failed')+(s.weather_http?' · HTTP '+s.weather_http:' · no HTTP response');
  $('dvWxRes').textContent=res;
  $('dvWxSvc').textContent=s.weather_host?String(s.weather_scheme||'http').toUpperCase()+' · '+s.weather_host+':'+s.weather_port:'—';
  $('dvWxPath').textContent=s.weather_path||'—';
  if(s.lat!==undefined&&s.lon!==undefined){
    $('dvWxParams').textContent='latitude='+Number(s.lat).toFixed(4)+', longitude='+Number(s.lon).toFixed(4)+
      ' · current=temperature_2m,weather_code,is_day · daily=weather_code,temperature_2m_max,temperature_2m_min · forecast_days=4 · timezone=auto';
  }else{ $('dvWxParams').textContent='—'; }
  $('dvWxTimeout').textContent=s.weather_connect_timeout_ms!==undefined?('connect '+s.weather_connect_timeout_ms+' ms · HTTP '+s.weather_timeout_ms+' ms'):'—';
  $('dvWxRefresh').textContent=s.refresh!==undefined?s.refresh+' min':'—';
  $('dvWxAge').textContent=s.weather_valid?fmtAge(s.weather_age_s):'no data';
  $('dvWxCounts').textContent=s.weather_requests!==undefined?(s.weather_requests+' requests · '+s.weather_ok_count+' ok · '+s.weather_failures+' failed'):'—';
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

const STYLE_DEFS=[['clock','Clock',20,58,true],['seconds','Seconds',10,58,false],['date','Date',8,20,false],['date_day','Date Weekday',8,20,false],['day','Weekday',8,20,false],['high','High',8,16,false],['low','Low',8,16,false],['curtemp','Current',8,16,false]];
const STYLE_DEFAULT={clock:{f:0,s:58,w:0,c:0xFFFF},seconds:{f:0,s:24,w:0,c:0x8EDF},date:{f:0,s:20,w:0,c:0x3FED},date_day:{f:6,s:20,w:0,c:0x3FED},day:{f:6,s:20,w:0,c:0x3FED},high:{f:0,s:13,w:0,c:0xF527},low:{f:0,s:13,w:0,c:0x8EDF},curtemp:{f:0,s:13,w:0,c:0xFFFF},accent:0xF527,border:0x130E,bg:0,cur_icon:42,fc_icon:64,bottom_margin:2};
let stStyle=STYLE_DEFAULT;
function c565hex(c){let r=(c>>11)&31,g=(c>>5)&63,b=c&31;r=(r*255/31)|0;g=(g*255/63)|0;b=(b*255/31)|0;return '#'+[r,g,b].map(v=>v.toString(16).padStart(2,'0')).join('');}
function hex565(h){const n=parseInt(h.slice(1),16);return ((n>>16&248)<<8)|((n>>8&252)<<3)|((n&255)>>3);}
function buildStyleRows(fonts,ids){
  ids = (ids && ids.length===fonts.length) ? ids : fonts.map((_,i)=>i);
  let rows='';
  for(const [k,label,min,max,accent] of STYLE_DEFS){
    const e=stStyle[k]||STYLE_DEFAULT[k];
    const opts=fonts.map((n,i)=>{const id=ids[i];return `<option value="${id}"${id===e.f?' selected':''}>${n}</option>`;}).join('');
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
let stThemes=[];
function buildThemeOptions(names,current){
  stThemes=(names&&names.length)?names:stThemes;
  const sel=$('themeSel');
  sel.innerHTML='<option value="">Custom</option>'+stThemes.map(n=>`<option value="${n}">${n}</option>`).join('');
  sel.value=(current&&stThemes.includes(current))?current:'';
}
async function applyTheme(){
  const name=$('themeSel').value;
  if(!name) return;
  try{
    const r=await fetch('/api/theme?name='+encodeURIComponent(name),{method:'POST'});
    const t=await r.text();
    $('st').textContent=(r.ok?'Theme applied: ':'Theme failed: ')+t;
    if(r.ok) await loadStyle();
  }catch(e){ $('st').textContent='Theme failed'; }
}
async function loadStyle(){
  if(!$('styleRows')) return;
  try{
    const r=await fetch('/api/style'); const d=await r.json();
    stStyle=d; buildStyleRows(d.fonts||STYLE_FONTS, d.font_ids||STYLE_FONT_IDS);
    buildThemeOptions(d.themes||[], d.theme||'');
  }catch(e){ buildStyleRows(STYLE_FONTS, STYLE_FONT_IDS); buildThemeOptions([], ''); }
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
  const keys=['clock','seconds','date','date_day','day','high','low','curtemp'];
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
  if(r.ok) await loadStyle();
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
    stStyle=d; buildStyleRows(d.fonts||STYLE_FONTS, d.font_ids||STYLE_FONT_IDS); $('st').textContent='Baked-in defaults loaded; press Apply Style';
  }catch(e){
    stStyle=JSON.parse(JSON.stringify(STYLE_DEFAULT)); buildStyleRows(STYLE_FONTS, STYLE_FONT_IDS); $('st').textContent='Defaults loaded; press Apply Style';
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
const STYLE_FONTS=['Alibaba20','apps','AutomateRegular','AutomateLight','AutomataRegular','AutomataLight','Digital7Mono'];
const STYLE_FONT_IDS=[5,6,7,8,9,10,11];
