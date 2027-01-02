/* Finance app UI logic (served from /apps/finance/js/finance-app.js). */
let finSaving=false, finSavePending=false;
let finColorState='';
let finColorsDirty=false;
let finSymbols=[];

function finRgb565(r,g,b){ return ((r&248)<<8)|((g&252)<<3)|(b>>3); }
function finC565Hex(c){ let r=(c>>11)&31,g=(c>>5)&63,b=c&31; r=(r*255/31)|0; g=(g*255/63)|0; b=(b*255/31)|0; return '#'+[r,g,b].map(v=>v.toString(16).padStart(2,'0')).join(''); }
function finHex565(h){ const n=parseInt(h.slice(1),16); return ((n>>16&248)<<8)|((n>>8&252)<<3)|((n&255)>>3); }
const FIN_COLOR_DEFS=[
  ['bg','Background'],['quotes_bg','Quotes background'],['chart_bg','Chart background'],['border','Card border'],
  ['badge','Badge'],['badge_text','Badge text'],['symbol','Symbol'],['clock','Clock'],
  ['price','Price'],['up','Positive change & chart'],['down','Negative change & chart'],
  ['muted','Loading / muted'],['grid','Chart grid'],['range','Trend range label']
];
const FIN_COLOR_DEFAULT={
  bg:finRgb565(7,12,24), quotes_bg:finRgb565(15,26,48), chart_bg:finRgb565(15,26,48), border:finRgb565(28,48,80),
  badge:finRgb565(60,130,246), badge_text:finRgb565(245,248,255),
  symbol:finRgb565(245,248,255), clock:finRgb565(245,248,255), price:finRgb565(245,248,255),
  up:finRgb565(61,220,151), down:finRgb565(255,91,91), muted:finRgb565(150,168,196),
  grid:finRgb565(27,46,76), range:finRgb565(245,248,255), badge_auto:true
};
const FIN_ALIASES={APPLE:'AAPL',NVIDIA:'NVDA',MICROSOFT:'MSFT',TESLA:'TSLA',AMAZON:'AMZN',ALPHABET:'GOOGL',GOOGLE:'GOOGL',META:'META'};

function canonicalFinSymbol(raw){
  let s='';
  for(const ch of String(raw||'').toUpperCase()) if((ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')) s+=ch;
  return s ? (FIN_ALIASES[s]||s) : '';
}
function renderFinSymbols(){
  const list=$('finSymbolList'); if(!list) return;
  list.dataset.key=finSymbols.join(',');
  list.innerHTML=finSymbols.map((sym,i)=>
    `<div class="finitem" role="option"><span>${esc(sym)}</span>`+
    `<button type="button" class="finitem-del" onclick="removeFinSymbol(${i})" title="Delete ${esc(sym)}" aria-label="Delete ${esc(sym)}">&times;</button></div>`
  ).join('');
}
function renderFinStay(selected){
  const sel=$('finStay'); if(!sel) return;
  const cur=String(selected!==undefined?selected:(sel.value||'-1'));
  const opts='<option value="-1">Cycle through all symbols</option>'+
    finSymbols.map((n,i)=>`<option value="${i}">Stay on ${esc(n)}</option>`).join('');
  const rebuilt=sel.dataset.opts!==opts;
  if(rebuilt){ sel.innerHTML=opts; sel.dataset.opts=opts; }
  if(rebuilt || document.activeElement!==sel){
    sel.value=cur;
    if(sel.value!==cur) sel.value='-1';
  }
}
function addFinSymbol(){
  const inp=$('finSymbolInput'); if(!inp) return;
  const sym=canonicalFinSymbol(inp.value);
  inp.value='';
  if(!sym) return;
  if(finSymbols.includes(sym)){ toast('Finance: '+sym+' is already in the list'); return; }
  if(finSymbols.length>=8){ toast('Finance: maximum 8 symbols'); return; }
  const sel=$('finStay');
  const stay=sel?sel.value:(st.fin_stay??-1);
  finSymbols.push(sym);
  renderFinSymbols();
  renderFinStay(stay);
  saveFinance('Symbol added');
}
function removeFinSymbol(index){
  if(index<0||index>=finSymbols.length) return;
  const sel=$('finStay');
  let selectedSym=null;
  if(sel && sel.value!=='-1' && finSymbols[+sel.value]!==undefined) selectedSym=finSymbols[+sel.value];
  const removed=finSymbols[index];
  finSymbols.splice(index,1);
  renderFinSymbols();
  if(!finSymbols.length){ renderFinStay(-1); toast('Finance: add at least one symbol'); return; }
  let stay=-1;
  if(selectedSym && selectedSym!==removed) stay=finSymbols.indexOf(selectedSym);
  renderFinStay(stay);
  saveFinance('Symbol removed');
}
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
function populateFinance(data){
  const s=data||st;
  const syms=Array.isArray(s.fin_symbols)?s.fin_symbols:[];
  const key=syms.join(',');
  if(key!==finSymbols.join(',')) finSymbols=syms.slice();
  if($('finSymbolList') && $('finSymbolList').dataset.key!==key) renderFinSymbols();
  if($('finStay') && (document.activeElement!==$('finStay') || $('finStay').dataset.opts===undefined))
    renderFinStay(s.fin_stay??-1);
  if($('finCycle') && document.activeElement!==$('finCycle')) $('finCycle').value=s.fin_cycle_s??8;
  if($('finRefresh') && document.activeElement!==$('finRefresh')) $('finRefresh').value=s.fin_refresh_min??5;
  if($('finRowGap') && document.activeElement!==$('finRowGap')) $('finRowGap').value=s.fin_row_gap??4;
  if($('finStay') && document.activeElement!==$('finStay')) renderFinStay(s.fin_stay??-1);
  const colors=s.fin_colors||s.colors||FIN_COLOR_DEFAULT;
  const ckey=JSON.stringify(colors);
  if($('finColorRows') && (!$('finColorRows').children.length || (!finColorsDirty && ckey!==finColorState))) buildFinColors(colors);
}
function onFinStayChange(){
  const sel=$('finStay');
  const label=(sel && sel.selectedIndex>=0) ? sel.options[sel.selectedIndex].text.trim() : 'Symbol display';
  saveFinance(label+': OK');
}
function finFieldOr(id, fallback){ const el=$(id); return el ? el.value : fallback; }
async function saveFinance(okMsg){
  if(!finSymbols.length){ toast('Finance: add at least one symbol'); return; }
  if(finSaving){ finSavePending=true; return; }
  finSaving=true;
  try{
    do{
      finSavePending=false;
      const s=st||{};
      const payload={
        symbols:finSymbols.join(', '),
        cycle:finFieldOr('finCycle', s.fin_cycle_s??8),
        refresh:finFieldOr('finRefresh', s.fin_refresh_min??5),
        row_gap:finFieldOr('finRowGap', s.fin_row_gap??4),
        stay:finFieldOr('finStay', s.fin_stay??-1)
      };
      if($('fin_c_bg')){
        const c=readFinColors();
        payload.badge_auto=c.badge_auto?1:0;
        for(const [k] of FIN_COLOR_DEFS) payload[k]=c[k];
      }
      const t=await post('/api/finance',payload);
      finColorsDirty=false;
      await refresh();
      toast(okMsg||('Finance: '+t));
    }while(finSavePending);
  }finally{ finSaving=false; }
}
function resetFinanceColors(){
  buildFinColors(FIN_COLOR_DEFAULT);
  finColorsDirty=true;
  toast('Finance colors reset to defaults; press Save color settings to apply');
}
