/* Core General settings UI logic (served from /apps/common/js/general-app.js). */
let brtSaveTimer=null;
let appsSaving=false, appsSavePending=false;

function hours(sel,v){
  for(let h=0;h<24;h++){
    const o=document.createElement('option');
    o.value=h;
    o.textContent=String(h).padStart(2,'0')+':00';
    sel.appendChild(o);
  }
  sel.value=v;
}
function initTimeControls(){
  const s=$('nstart'), e=$('nend');
  if(!s||!e) return;
  if(!s.options.length) hours(s,22);
  if(!e.options.length) hours(e,7);
}
function populateGeneral(data){
  const s=data||st;
  if($('appMode')){
    if(document.activeElement!==$('appMode')) $('appMode').value=String(s.app_mode??0);
    if(document.activeElement!==$('appChoice')) $('appChoice').value=String(s.app??0);
    if(document.activeElement!==$('appCycle')) $('appCycle').value=s.app_cycle_s??30;
  }
  if($('city')){
    $('city').textContent=s.city||'not set';
    if(document.activeElement!==$('lat')) $('lat').value=s.lat;
    if(document.activeElement!==$('lon')) $('lon').value=s.lon;
  }
  if($('brt')){
    if(document.activeElement!==$('brt')) $('brt').value=s.brt;
    $('bv').textContent=s.brt;
    if(document.activeElement!==$('nen')) $('nen').checked=!!s.nen;
    if(document.activeElement!==$('nstart')) $('nstart').value=s.nstart;
    if(document.activeElement!==$('nend')) $('nend').value=s.nend;
    if(document.activeElement!==$('nb2')) $('nb2').value=s.nb2;
    if(document.activeElement!==$('tzm')) $('tzm').checked=!!s.tzm;
    if(document.activeElement!==$('tzo')) $('tzo').value=s.tzo;
  }
}
function onBrightnessInput(v){
  if($('bv')) $('bv').textContent=v;
  clearTimeout(brtSaveTimer);
  brtSaveTimer=setTimeout(async()=>{
    try{
      const t=await post('/api/config',{brt:v});
      if(t==='OK'){ st.brt=parseInt(v,10); toast('Brightness: OK'); }
      else toast('Brightness: '+t);
    }catch(e){ toast('Brightness failed'); }
  },180);
}
async function saveApps(){
  if(appsSaving){ appsSavePending=true; return; }
  appsSaving=true;
  try{
    do{
      appsSavePending=false;
      const t=await post('/api/apps',{
        mode:$('appMode').value,
        app:$('appChoice').value,
        cycle:$('appCycle').value
      });
      await refresh();
      toast('Apps: '+t);
    }while(appsSavePending);
  }finally{ appsSaving=false; }
}
async function search(){
  const q=$('q').value.trim();
  if(!q) return;
  $('results').textContent='Searching…';
  try{
    const r=await fetch('/api/search?q='+encodeURIComponent(q));
    const a=await r.json();
    if(!a.length){ $('results').textContent='No match'; return; }
    $('results').innerHTML='';
    a.forEach(x=>{
      const d=document.createElement('div'); d.className='res';
      d.textContent=x.name+(x.admin1?', '+x.admin1:'')+(x.country?', '+x.country:'')+'  ['+x.lat.toFixed(2)+', '+x.lon.toFixed(2)+']';
      d.onclick=()=>{
        $('lat').value=x.lat; $('lon').value=x.lon; $('q').value='';
        $('city').textContent=x.name+(x.country?', '+x.country:'');
        window._city=x.name+(x.country?', '+x.country:''); $('results').innerHTML='';
      };
      $('results').appendChild(d);
    });
  }catch(e){ $('results').textContent='Search failed'; }
}
async function saveGeneral(){
  const t=await post('/api/config',{
    brt:$('brt').value,nen:$('nen').checked?1:0,nstart:$('nstart').value,
    nend:$('nend').value,nb2:$('nb2').value,tzm:$('tzm').checked?1:0,tzo:$('tzo').value,
    lat:$('lat').value,lon:$('lon').value,city:window._city||''
  });
  window._city='';
  await refresh(); toast('Applied: '+t);
}
