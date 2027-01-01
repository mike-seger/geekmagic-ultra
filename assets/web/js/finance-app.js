/* Finance app UI logic (served from /apps/finance/js/finance-app.js). */
let finSaving=false, finSavePending=false;
let finColorState='';
let finColorsDirty=false;
function finRgb565(r,g,b){ return ((r&248)<<8)|((g&252)<<3)|(b>>3); }
function finC565Hex(c){ let r=(c>>11)&31,g=(c>>5)&63,b=c&31; r=(r*255/31)|0; g=(g*255/63)|0; b=(b*255/31)|0; return '#'+[r,g,b].map(v=>v.toString(16).padStart(2,'0')).join(''); }
function finHex565(h){ const n=parseInt(h.slice(1),16); return ((n>>16&248)<<8)|((n>>8&252)<<3)|((n&255)>>3); }
const FIN_COLOR_DEFS=[
  ['bg','Background'],['panel','Card background'],['border','Card border'],
  ['badge','Badge'],['badge_text','Badge text'],['symbol','Symbol'],['clock','Clock'],
  ['price','Price'],['up','Positive change & chart'],['down','Negative change & chart'],
  ['muted','Loading / muted'],['grid','Chart grid'],['range','Trend range label']
];
const FIN_COLOR_DEFAULT={
  bg:finRgb565(7,12,24), panel:finRgb565(15,26,48), border:finRgb565(28,48,80),
  badge:finRgb565(60,130,246), badge_text:finRgb565(245,248,255),
  symbol:finRgb565(245,248,255), clock:finRgb565(245,248,255), price:finRgb565(245,248,255),
  up:finRgb565(61,220,151), down:finRgb565(255,91,91), muted:finRgb565(150,168,196),
  grid:finRgb565(27,46,76), range:finRgb565(245,248,255), badge_auto:true
};
function buildFinColors(c){
  const wrap=$('finColorRows'); if(!wrap) return;
  const cc=c||FIN_COLOR_DEFAULT;
  let rows='';
  for(const [k,label] of FIN_COLOR_DEFS){
    const v=(cc[k]!==undefined)?cc[k]:FIN_COLOR_DEFAULT[k];
    rows+=`<tr><td>${label}</td><td><input id="fin_c_${k}" type="color" value="${finC565Hex(v)}" onchange="saveFinance()"></td></tr>`;
  }
  const auto=(cc.badge_auto!==undefined)?!!cc.badge_auto:true;
  rows+=`<tr><td>Badge auto colors</td><td><label><input id="fin_badge_auto" type="checkbox"${auto?' checked':''} onchange="saveFinance()"> Auto per symbol</label></td></tr>`;
  wrap.innerHTML=`<div class="tablewrap"><table class="styletable"><thead><tr><th>Component</th><th>Color</th></tr></thead><tbody>${rows}</tbody></table></div>`;
  finColorState=JSON.stringify(cc);
  finColorsDirty=false;
}
function readFinColors(){
  const c={badge_auto:$('fin_badge_auto')?$('fin_badge_auto').checked:true};
  for(const [k] of FIN_COLOR_DEFS){
    const el=$('fin_c_'+k);
    if(el) c[k]=finHex565(el.value);
  }
  return c;
}
function buildFinStay(s){
  const sel=$('finStay'); if(!sel) return;
  const cur=String(s.fin_stay??-1);
  const opts='<option value="-1">Cycle through all symbols</option>'+
    (s.fin_symbols||[]).map((n,i)=>`<option value="${i}">Stay on ${esc(n)}</option>`).join('');
  const rebuilt=sel.dataset.opts!==opts;
  if(rebuilt){ sel.innerHTML=opts; sel.dataset.opts=opts; }
  if(rebuilt || document.activeElement!==sel){
    sel.value=cur;
    if(sel.value!==cur) sel.value='-1';
  }
}
function populateFinance(data){
  if(!$('finSymbols')) return;
  const s=data||st;
  if(document.activeElement!==$('finSymbols')) $('finSymbols').value=(s.fin_symbols||[]).join(', ');
  if(document.activeElement!==$('finCycle')) $('finCycle').value=s.fin_cycle_s??8;
  if(document.activeElement!==$('finRefresh')) $('finRefresh').value=s.fin_refresh_min??5;
  if(document.activeElement!==$('finRowGap')) $('finRowGap').value=s.fin_row_gap??4;
  buildFinStay(s);
  const colors=s.fin_colors||s.colors||FIN_COLOR_DEFAULT;
  const key=JSON.stringify(colors);
  if(!$('finColorRows').children.length || (!finColorsDirty && key!==finColorState)) buildFinColors(colors);
}
async function saveFinance(){
  if(finSaving){ finSavePending=true; return; }
  finSaving=true;
  try{
    do{
      finSavePending=false;
      const c=readFinColors();
      const payload={
        symbols:$('finSymbols').value,
        cycle:$('finCycle').value,
        refresh:$('finRefresh').value,
        row_gap:$('finRowGap').value,
        stay:$('finStay').value,
        badge_auto:c.badge_auto?1:0
      };
      for(const [k] of FIN_COLOR_DEFS) payload[k]=c[k];
      const t=await post('/api/finance',payload);
      finColorsDirty=false;
      await refresh();
      $('st').textContent='Finance: '+t;
    }while(finSavePending);
  }finally{ finSaving=false; }
}
function resetFinanceColors(){
  buildFinColors(FIN_COLOR_DEFAULT);
  finColorsDirty=true;
  if($('st')) $('st').textContent='Finance colors reset to defaults; press Save finance settings to apply';
}
