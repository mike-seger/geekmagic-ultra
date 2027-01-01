/* Core Apps tab logic (served from /apps/common/js/apps-app.js). */
let appsSaving=false, appsSavePending=false;
function populateApps(data){
  if(!$('appMode')) return;
  const s=data||st;
  if(document.activeElement!==$('appMode')) $('appMode').value=String(s.app_mode??0);
  if(document.activeElement!==$('appChoice')) $('appChoice').value=String(s.app??0);
  if(document.activeElement!==$('appCycle')) $('appCycle').value=s.app_cycle_s??30;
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
      $('st').textContent='Apps: '+t;
    }while(appsSavePending);
  }finally{ appsSaving=false; }
}
