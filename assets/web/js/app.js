var $=id=>document.getElementById(id);
var st={};
let toastTimer=null;
function toast(msg,ms=5000){
  if(msg===undefined||msg===null||msg==='') return;
  let el=document.getElementById('toast');
  if(!el){
    el=document.createElement('div');
    el.id='toast';
    el.setAttribute('role','status');
    el.setAttribute('aria-live','polite');
    document.body.appendChild(el);
  }
  el.textContent=String(msg);
  el.classList.remove('show');
  void el.offsetWidth;
  el.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer=setTimeout(()=>el.classList.remove('show'),ms);
}
const OFFLOADED_TABS=['general','preview','finance','finstyle','style','data','device'];
const MODE_TABS={core:['general','preview','network','files','firmware','device'],weather:['style','data'],finance:['finance','finstyle']};
const modeLast={core:'general',weather:'style',finance:'finance'};
let currentMode='core';
const APP_TAB_PATHS={
  general:'/apps/common/tabs/general.html',
  preview:'/apps/common/tabs/preview.html',
  finance:'/apps/finance/tabs/finance.html',
  finstyle:'/apps/finance/tabs/style.html',
  style:'/apps/weather/tabs/style.html',
  data:'/apps/weather/tabs/data.html',
  device:'/apps/common/tabs/device.html'
};
const tabLoaded={};
let currentInfoSub='device';
function tabSlug(mode, tab){
  if(mode==='finance'){
    if(tab==='finance') return 'source';
    if(tab==='finstyle') return 'style';
  }
  return tab;
}
function tabFromSlug(mode, slug){
  if(mode==='finance'){
    if(slug==='source'||slug==='finance') return 'finance';
    if(slug==='style') return 'finstyle';
  }
  return slug;
}
function updateUrl(mode, tab, sub){
  let hash='#'+mode+'/'+tabSlug(mode,tab);
  if(mode==='core' && tab==='device' && sub) hash+='/'+sub;
  if(location.hash!==hash){
    try{ history.replaceState(null,'',hash); }
    catch(e){ location.hash=hash; }
  }
}
function parseLocation(){
  const parts=location.hash.replace(/^#\/?/,'').split('/').filter(Boolean);
  const mode=parts[0];
  if(!MODE_TABS[mode]) return null;
  const slugTab=parts[1]?tabFromSlug(mode,parts[1]):null;
  const tab=(slugTab&&MODE_TABS[mode].includes(slugTab))?slugTab:null;
  let sub=null;
  if(mode==='core'&&tab==='device'&&['device','ntp','weather'].includes(parts[2])) sub=parts[2];
  return {mode,tab,sub};
}
function showMode(mode, tab, sub){
  if(!MODE_TABS[mode]) return;
  currentMode=mode;
  document.querySelectorAll('.modebtn').forEach(b=>b.classList.toggle('active', b.dataset.mode===mode));
  document.querySelectorAll('.tabbtn').forEach(b=>b.classList.toggle('hidden', !MODE_TABS[mode].includes(b.dataset.tab)));
  const target=(tab&&MODE_TABS[mode].includes(tab))?tab:(modeLast[mode]||MODE_TABS[mode][0]);
  showTab(target,{sub});
}
let mainHelpBtnRef=null;
function placeMainHelpButton(name){
  const panel=$('tab-'+name);
  const hb=mainHelpBtnRef||(mainHelpBtnRef=$('mainHelpBtn'));
  if(!panel || !hb) return;
  panel.appendChild(hb);
  hb.hidden=false;
  const helpKey=(name==='finstyle')?'finance':(name==='data'?'weather':name);
  hb.onclick=()=>Help.topic(helpKey);
}
function showTab(name, opts){
  if(MODE_TABS[currentMode]&&!MODE_TABS[currentMode].includes(name)) return;
  modeLast[currentMode]=name;
  document.querySelectorAll('.tabpanel').forEach(p=>p.classList.toggle('active', p.id==='tab-'+name));
  document.querySelectorAll('.tabbtn').forEach(b=>b.classList.toggle('active', b.dataset.tab===name));
  let sub=null;
  if(name==='device'){
    if(opts&&opts.sub) currentInfoSub=opts.sub;
    sub=currentInfoSub||'device';
    if(tabLoaded.device) showInfoSub(sub,{noUrl:true});
  }
  if(!(opts&&opts.noUrl)) updateUrl(currentMode,name,sub);
  placeMainHelpButton(name);
  if(typeof previewSetActive==='function') previewSetActive(name==='preview');
  if(name==='files' && !fsLoaded) fsLoad('/');
  if(OFFLOADED_TABS.includes(name)) loadTab(name);
}
function showInfoSub(name, opts){
  const root=$('tab-device');
  if(!root) return;
  currentInfoSub=name;
  root.querySelectorAll('.subtabbtn').forEach(b=>b.classList.toggle('active', b.dataset.subtab===name));
  root.querySelectorAll('.subtabpanel').forEach(p=>p.classList.toggle('active', p.id==='info-sub-'+name));
  if(!(opts&&opts.noUrl)) updateUrl(currentMode,'device',name);
}
function syncFromLocation(){
  const loc=parseLocation();
  if(loc) showMode(loc.mode,loc.tab,loc.sub);
  else showMode('core');
}
async function loadTab(name){
  const el=$('tab-'+name);
  if(!el||tabLoaded[name]||el.dataset.loading==='1') return;
  el.dataset.loading='1';
  el.innerHTML='<section><div class="note">Loading&hellip;</div></section>';
  try{
    const r=await fetch(APP_TAB_PATHS[name]||('/apps/common/tabs/'+name+'.html'));
    if(!r.ok) throw new Error('HTTP '+r.status);
    el.innerHTML=await r.text();
    tabLoaded[name]=true;
    if(name==='general'){
      if(typeof initTimeControls==='function') initTimeControls();
      if(typeof populateGeneral==='function') populateGeneral(st);
    } else if(name==='preview'&&typeof previewInit==='function') previewInit();
    else if((name==='finance'||name==='finstyle')&&typeof populateFinance==='function') populateFinance(st);
    else if(name==='style'&&typeof loadStyle==='function') await loadStyle();
    else if(name==='data'&&typeof populateData==='function') populateData(st);
    else if(name==='device'){ populateDevice(); showInfoSub(currentInfoSub||'device',{noUrl:true}); }
  }catch(e){
    el.innerHTML='<section><div class="note">Failed to load '+esc(APP_TAB_PATHS[name]||('/apps/common/tabs/'+name+'.html'))+': '+esc(e.message||e)+'</div></section>';
  }finally{ delete el.dataset.loading; placeMainHelpButton(name); }
}
let fsPath='/',fsEntries=[],fsLocked=false,fsLoaded=false;
function esc(s){return String(s).replace(/[&<>"']/g,c=>'&#'+c.charCodeAt(0)+';');}
function fmt(n){return n>=1048576?(n/1048576).toFixed(2)+' MiB':n>=1024?(n/1024).toFixed(1)+' KiB':n+' B';}
function showPicked(inp){
  const span=$(inp.id+'Name'); if(!span) return;
  const fs=inp.files;
  const empty=!fs||!fs.length;
  span.textContent=empty?'':(fs.length===1?fs[0].name:fs.length+' files selected');
  span.hidden=empty;
}
const FS_TEXT_RE=/\.(json|txt|log|ini|cfg|conf|csv|tsv|md|markdown|xml|ya?ml|html?|css|js|ts|sh|py|toml)$/i;
function fsIsText(n){return FS_TEXT_RE.test(n);}
function fsIsVlw(n){return /\.vlw$/i.test(n);}
function fsIsIcons(n){return /^alt_icons\.bin$/i.test(n);}
function fsCanView(n){return true;}
function fsJoin(d,n){return (d==='/'?'':d)+'/'+n;}
async function fsLoad(p){
  try{
    const r=await fetch('/api/files?path='+encodeURIComponent(p));
    const txt=await r.text();
    if(!r.ok) throw new Error(txt||'Load failed');
    const d=JSON.parse(txt);
    fsPath=p; fsEntries=d.e||[]; fsLocked=!!d.l; fsLoaded=true;
    $('fsInfo').innerHTML='Used <b>'+fmt(d.u)+'</b> of <b>'+fmt(d.t)+'</b> · Free <b>'+fmt(d.f)+'</b>';
    let acc='',ch='<button class="alt" data-open="/">/</button>';
    for(const part of fsPath.split('/').filter(Boolean)){
      acc+='/'+part;
      ch+=' <button class="alt" data-open="'+esc(acc)+'">'+esc(part)+'</button>';
    }
    $('fsCrumbs').innerHTML='<b>Path:</b> '+ch;
    let rows='';
    if(fsPath!=='/'){ const up=fsPath.replace(/\/[^/]+$/,'')||'/'; rows+='<tr><td><a href="#" data-open="'+esc(up)+'">..</a></td><td>—</td><td></td></tr>'; }
    for(const e of fsEntries){
      const fp=fsJoin(fsPath,e.n);
      const nm=e.d?'<a href="#" data-open="'+esc(fp)+'">'+esc(e.n)+'/</a>':esc(e.n);
      rows+='<tr><td>'+nm+(e.x?' &#128274;':'')+'</td><td>'+(e.d?'—':fmt(e.s))+'</td><td>'+
        (!e.d&&fsCanView(e.n)?'<button class="alt" data-view="'+esc(fp)+'">View</button>':'')+
        (e.d?'<button class="alt" data-arc="'+esc(fp)+'">Download</button>':'<button class="alt" data-dl="'+esc(fp)+'">Download</button>')+
        (e.x?'':'<button class="alt" data-ren="'+esc(fp)+'">Rename</button><button class="alt" data-del="'+esc(fp)+'">'+(e.d?'Delete folder':'Delete')+'</button>')+
        '</td></tr>';
    }
    $('fsList').innerHTML=rows?'<table class="styletable"><thead><tr><th>Name</th><th>Size</th><th>Actions</th></tr></thead><tbody>'+rows+'</tbody></table>':'<div class="note">Empty folder</div>';
    $('fsUp').disabled=fsLocked; $('fsUpBtn').disabled=fsLocked; $('fsMk').disabled=fsLocked;
  }catch(e){ toast('Load failed: '+(e.message||e)); }
}
let viewerWin = null;
function viewerOverlay(p){
  if(viewerWin && viewerWin.isOpen()){
    viewerWin.setTitle('View: '+p);
    viewerWin.body.textContent='';
    viewerWin.el.style.zIndex=String((parseInt(viewerWin.el.style.zIndex,10)||1000)+1);
    return viewerWin;
  }
  viewerWin=Overlay.open({title:'View: '+p,width:760,height:540});
  return viewerWin;
}
function hexDump(bytes, len){
  const lines=[]; const chunk=16;
  for(let off=0;off<len;off+=chunk){
    let hex='',asc='';
    for(let i=0;i<chunk;i++){
      if(off+i<len){
        const b=bytes[off+i];
        hex+=b.toString(16).padStart(2,'0')+' ';
        asc+=(b>=32&&b<127)?String.fromCharCode(b):'.';
      }else{ hex+='   '; }
    }
    lines.push((off).toString(16).padStart(6,'0')+'  '+hex+' '+asc);
  }
  return lines.join('\n');
}
function renderFile(body,name,buf){
  body.textContent='';
  const ext=(name.match(/\.[^.]+$/)||[''])[0].toLowerCase();
  if(fsIsVlw(name)){ VlwViewer.render(buf,body,name); return; }
  const first4=buf.byteLength>=4?new Uint8Array(buf,0,4):null;
  const isAic1=first4&&first4[0]===0x41&&first4[1]===0x49&&first4[2]===0x43&&first4[3]===0x31;
  if(fsIsIcons(name)||isAic1){ IconViewer.render(buf,body,name); return; }
  const imgMime={'.jpg':'image/jpeg','.jpeg':'image/jpeg','.png':'image/png','.gif':'image/gif','.webp':'image/webp','.bmp':'image/bmp'}[ext];
  if(imgMime){
    const blob=new Blob([buf],{type:imgMime});
    const url=URL.createObjectURL(blob);
    const img=document.createElement('img');
    img.className='imgview'; img.alt=name; img.src=url;
    img.onload=()=>URL.revokeObjectURL(url);
    body.appendChild(img);
    return;
  }
  if(fsIsText(name)){
    const text=new TextDecoder('utf-8',{fatal:false}).decode(buf);
    let out=text;
    if(ext==='.json'){ try{ out=JSON.stringify(JSON.parse(text),null,2); }catch(e){} }
    const pre=document.createElement('pre');
    pre.className='viewertext'; pre.textContent=out;
    body.appendChild(pre);
    return;
  }
  const sample=buf.byteLength>4096?buf.slice(0,4096):buf;
  const u=new Uint8Array(sample);
  let ctrl=0, printable=0;
  for(let i=0;i<u.length;i++){
    const c=u[i];
    if(c===9||c===10||c===13||(c>=32&&c<127)||c>=128) printable++;
    else ctrl++;
  }
  if(u.length&&ctrl/u.length<0.02&&printable/u.length>0.9){
    const pre=document.createElement('pre');
    pre.className='viewertext'; pre.textContent=new TextDecoder('utf-8',{fatal:false}).decode(buf);
    body.appendChild(pre);
    return;
  }
  const meta=document.createElement('div');
  meta.className='vlwmeta';
  meta.textContent=name+' · '+buf.byteLength+' bytes · binary';
  body.appendChild(meta);
  const pre=document.createElement('pre');
  pre.className='viewertext hexview';
  pre.textContent=hexDump(u,u.length);
  body.appendChild(pre);
  if(buf.byteLength>4096){
    const note=document.createElement('div');
    note.className='vlwmeta';
    note.textContent='Showing first 4096 of '+buf.byteLength+' bytes';
    body.appendChild(note);
  }
}
async function fsView(p){
  const win=viewerOverlay(p);
  const body=win.body;
  body.textContent='Loading…';
  try{
    const r=await fetch('/api/file?path='+encodeURIComponent(p));
    if(!r.ok) throw new Error((await r.text())||'Load failed');
    let buf=await r.arrayBuffer();
    let name=(p.split('/').pop()||p);
    if(/\.gz$/i.test(name)){
      if(typeof DecompressionStream==='undefined') throw new Error('Browser cannot decompress .gz files');
      buf=await new Response(new Blob([buf]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
      name=name.replace(/\.gz$/i,'');
    }
    renderFile(body,name,buf);
  }catch(e){ body.textContent='Load failed: '+(e.message||e); }
}
async function fsPost(url,data){
  try{
    const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(data)});
    const t=await r.text();
    if(r.ok) await fsLoad(fsPath);
    toast((r.ok?'':'Error: ')+t);
  }catch(e){ toast('Request failed: '+e.message); }
}
function fsMkdir(){ const p=prompt('New folder path:',fsJoin(fsPath,'NewFolder')); if(p) fsPost('/api/files',{op:'mkdir',path:p}); }
function fsRename(p){ const to=prompt('Move/rename to:',p); if(to&&to!==p) fsPost('/api/files',{op:'rename',from:p,to}); }
function fsDelete(p){ if(confirm('Delete '+p+'?')) fsPost('/api/files',{op:'delete',path:p}); }
const FS_ASSETS=['alt_icons.bin','AutomateRegular.vlw','AutomateLight.vlw','AutomataRegular.vlw','AutomataLight.vlw','Digital7Mono.vlw'];
function tarPath(name){
  const p=String(name).replace(/\\/g,'/').replace(/^\.?\//,'');
  const parts=p.split('/').filter(x=>x&&x!=='.');
  if(!parts.length||parts.some(x=>x==='..')) return null;
  return parts.join('/');
}
async function fsExtractTar(file){
  if(!confirm('Extract '+file.name+' into '+fsPath+'?')) return 'cancelled';
  const u=new Uint8Array(await file.arrayBuffer()), dec=new TextDecoder();
  let off=0,files=0,dirs=0,skipped=0,errs=[];
  while(off+512<=u.length){
    let zero=true;
    for(let i=0;i<512;i++){ if(u[off+i]){zero=false;break;} }
    if(zero) break;
    const s=(a,b)=>dec.decode(u.subarray(off+a,off+b)).replace(/\0.*$/,'');
    let name=s(0,100); const pre=s(345,500); if(pre) name=pre+'/'+name;
    const size=parseInt(s(124,136).trim(),8)||0;
    const type=String.fromCharCode(u[off+156]||48);
    const ds=off+512;
    if(ds+size>u.length){ errs.push(name+': truncated'); break; }
    const rel=tarPath(name);
    if(rel){
      const dst=fsJoin(fsPath,rel);
      if(type==='5'){
        const r=await fetch('/api/files',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({op:'mkdir',path:dst})});
        if(r.ok) dirs++;
      } else if(type==='0'||type==='\0'){
        const fd=new FormData();
        fd.append('f',new Blob([u.subarray(ds,ds+size)]),rel.split('/').pop());
        const r=await fetch('/api/files/upload?path='+encodeURIComponent(dst)+'&install=1',{method:'POST',body:fd});
        if(r.ok) files++;
        else if(r.status===403) skipped++;
        else errs.push(rel+': '+(await r.text()));
      }
    }
    off=ds+(((size+511)>>9)<<9);
  }
  return 'Extracted '+files+' files'+(dirs?', '+dirs+' folders':'')+(skipped?', skipped '+skipped+' protected':'')+(errs.length?'; errors: '+errs.slice(0,3).join(', '):'');
}
async function fsRestoreArchive(){
  const f=$('fsRestore').files[0]; if(!f){ toast('Choose a .tar or .tgz archive first'); return; }
  if(!confirm('Replace the ENTIRE LittleFS with '+f.name+'?\nAll current files and settings will be deleted.')) return;
  let blob=f, name=f.name;
  try{
    if(/\.(tgz|tar\.gz)$/i.test(f.name)){
      if(typeof DecompressionStream==='undefined') throw new Error('browser cannot decompress .tgz; extract to .tar first');
      toast('Decompressing '+f.name+'...');
      blob=await new Response(f.stream().pipeThrough(new DecompressionStream('gzip'))).blob();
      name=f.name.replace(/\.(tgz|tar\.gz)$/i,'.tar');
    }
    toast('Uploading and replacing LittleFS...');
    const fd=new FormData(); fd.append('archive', blob, name);
    const r=await fetch('/api/files/restore?confirm=replace',{method:'POST',body:fd});
    const t=await r.text();
    toast((r.ok?'':'Restore failed: ')+t);
    await fsLoad('/');
  }catch(e){ toast('Restore failed: '+(e.message||e)); }
}
async function fsUpload(){
  const files=$('fsUp').files; if(!files.length){ toast('Choose file(s) first'); return; }
  let msg='';
  for(const f of files){
    if(f.name.toLowerCase().endsWith('.tar')){
      msg+=f.name+': '+await fsExtractTar(f)+'\n';
      continue;
    }
    const dst=fsJoin(fsPath,f.name);
    const ex=fsEntries.find(e=>e.n===f.name);
    let ow='';
    if(ex){
      if(ex.d){ msg+=f.name+': target is a folder\n'; continue; }
      if(ex.x){
        if(!FS_ASSETS.includes(f.name)){ msg+=f.name+': protected\n'; continue; }
        if(!confirm('Update offload asset '+dst+'?')) continue;
        ow='&install=1';
      } else {
        if(!confirm('Overwrite '+dst+'?')) continue;
        ow='&overwrite=1';
      }
    }
    const fd=new FormData(); fd.append('f',f,f.name);
    const r=await fetch('/api/files/upload?path='+encodeURIComponent(dst)+ow,{method:'POST',body:fd});
    msg+=f.name+': '+await r.text()+'\n';
  }
  $('fsUp').value=''; showPicked($('fsUp'));
  await fsLoad(fsPath);
  toast(msg.trim()||'Done');
}
$('fsCrumbs').onclick=ev=>{ const t=ev.target.closest('[data-open]'); if(t){ ev.preventDefault(); fsLoad(t.dataset.open); } };
$('fsList').onclick=ev=>{
  const t=ev.target.closest('[data-open],[data-view],[data-dl],[data-arc],[data-ren],[data-del]'); if(!t) return;
  ev.preventDefault();
  if(t.dataset.open) fsLoad(t.dataset.open);
  else if(t.dataset.view) fsView(t.dataset.view);
  else if(t.dataset.dl) location.href='/api/file?path='+encodeURIComponent(t.dataset.dl);
  else if(t.dataset.arc) location.href='/api/files/archive?path='+encodeURIComponent(t.dataset.arc);
  else if(t.dataset.ren) fsRename(t.dataset.ren);
  else if(t.dataset.del) fsDelete(t.dataset.del);
};
function fmtUptime(sec){
  let s=Math.max(0,Math.floor(+sec||0));
  const d=Math.floor(s/86400); s%=86400;
  const h=Math.floor(s/3600), m=Math.floor((s%3600)/60), ss=s%60;
  return (d?d+'d ':'')+String(h).padStart(2,'0')+':'+String(m).padStart(2,'0')+':'+String(ss).padStart(2,'0');
}
function fmtAge(sec){
  let s=Math.max(0,Math.floor(+sec||0));
  if(s<60) return s+' s';
  const m=Math.floor(s/60); if(m<60) return m+' min '+(s%60)+' s';
  const h=Math.floor(m/60); if(h<24) return h+' h '+(m%60)+' min';
  const d=Math.floor(h/24); return d+' d '+(h%24)+' h';
}
function populateDevice(){
  if(!$('dvIp')) return;
  if($('dvApp')){ let a=st.app===1?'Finance':'Weather clock'; if(st.app_mode===1) a+=' · cycling every '+st.app_cycle_s+' s'; $('dvApp').textContent=a; }
  $('dvIp').textContent=st.ip||'—';
  $('dvRssi').textContent=st.ap?'AP mode':(st.rssi!==undefined?st.rssi+' dBm':'—');
  const heap=Number(st.heap)||0;
  $('dvHeap').textContent=heap?heap.toLocaleString()+' B ('+fmt(heap)+')':'—';
  $('dvTime').textContent=st.time||'—';
  $('dvVer').textContent=st.ver?'v'+st.ver:'—';
  $('dvUptime').textContent=st.uptime_s!==undefined?fmtUptime(st.uptime_s):'—';
  $('dvSyncInt').textContent=st.sync_min!==undefined?st.sync_min+' min':'—';
  $('dvSyncDrift').textContent=st.sync_drift_ms!==undefined?st.sync_drift_ms+' ms':'—';
  $('dvSyncSkew').textContent=st.sync_skew_ppm!==undefined?Number(st.sync_skew_ppm).toFixed(2)+' ppm':'—';
  $('dvSyncCount').textContent=st.syncs!==undefined?st.syncs:'—';
  populateDeviceWeather(st);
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
async function refresh(){
  try{
    const r=await fetch('/api/status'); st=await r.json();
    if(st.ver){
      const title='SmallTV Ultra - Mutli-App firmware '+st.ver;
      document.title=title;
      if($('appTitle')) $('appTitle').textContent=title;
    }
    if($('st').textContent==='Loading…'||$('st').textContent==='device not reachable') $('st').textContent='';
    if($('fwSize')&&st.fw_size!==undefined) $('fwSize').textContent=`Running image: ${fmt(st.fw_size)} (${st.fw_size.toLocaleString()} B) · Max next OTA image: ${fmt(st.fw_max)} (${st.fw_max.toLocaleString()} B)`;
    $('banner').style.display=st.ap?'block':'none';
    $('banner').textContent='Setup mode: join the Wi-Fi "'+st.ap_ssid+'" and open http://192.168.4.1/';
    if(typeof populateGeneral==='function') populateGeneral(st);
    if(typeof populateData==='function') populateData(st);
    if(typeof populateFinance==='function') populateFinance(st);
    populateDevice();
    if(!$('ssid').value) $('ssid').value=st.ssid||'';
    if($('fsLog')) $('fsLog').checked=!!st.log_enabled;
  }catch(e){ $('st').textContent='device not reachable'; }
}
async function fsToggleLog(){
  const cb=$('fsLog'); if(!cb) return;
  const en=cb.checked?1:0;
  try{
    await post('/api/log',{enabled:en});
    if(st) st.log_enabled=en;
    toast(en?'Logging enabled':'Logging disabled');
  }catch(e){
    cb.checked=!cb.checked;
    toast('Logging toggle failed: '+(e&&e.message?e.message:e));
  }
}
async function post(url,data){
  const body=new URLSearchParams(data||{});
  const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
  return r.text();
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
  toast(t); setTimeout(refresh, 6000);
}
async function apMode(){ if(!confirm('Restart into Wi-Fi setup mode (AP)?')) return; await post('/api/apmode'); toast('Restarting in AP mode...'); }
async function reboot(){ if(!confirm('Reboot?')) return; await post('/api/reboot'); toast('Rebooting...'); }
function upload(){
  const f=$('fw').files[0]; if(!f){ toast('Choose a .bin file first'); return; }
  const fd=new FormData(); fd.append('firmware', f, f.name);
  const x=new XMLHttpRequest(); x.open('POST','/update');
  x.onload=()=>{
    const t=x.responseText||'';
    toast(x.status===200&&t.indexOf('Update OK')===0?'Firmware uploaded':(t||'Upload failed'));
  };
  x.onerror=()=>{ toast('Upload failed'); };
  x.onabort=()=>{ toast('Upload aborted'); };
  toast('Uploading '+f.name+' ('+Math.round(f.size/1024)+' KB)...');
  x.send(fd);
}
function initSelectKeyboardNav(){
  document.addEventListener('keydown', ev=>{
    if(ev.key!=='ArrowUp' && ev.key!=='ArrowDown') return;
    const el=ev.target;
    if(!(el instanceof HTMLSelectElement) || el.disabled || el.multiple) return;
    if(ev.altKey || ev.ctrlKey || ev.metaKey) return;
    const opts=Array.from(el.options).filter(o=>!o.disabled);
    if(!opts.length) return;
    let i=opts.findIndex(o=>o.value===el.value);
    if(i<0) i=0;
    else i += (ev.key==='ArrowDown' ? 1 : -1);
    if(i<0) i=opts.length-1;
    if(i>=opts.length) i=0;
    ev.preventDefault();
    ev.stopPropagation();
    el.value=opts[i].value;
    el.dispatchEvent(new Event('change',{bubbles:true}));
  });
}
initSelectKeyboardNav();
window.addEventListener('hashchange', syncFromLocation);
syncFromLocation();
refresh(); setInterval(refresh, 15000);
