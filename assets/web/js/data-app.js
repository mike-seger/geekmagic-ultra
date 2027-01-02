/* Weather Data settings UI logic (served from /apps/weather/js/data-app.js). */
function populateData(data){
  const s=data||st;
  if($('unit')&&document.activeElement!==$('unit')) $('unit').value=s.unit;
  if($('refresh')&&document.activeElement!==$('refresh')) $('refresh').value=s.refresh;
}
async function saveData(){
  const t=await post('/api/config',{unit:$('unit').value,refresh:$('refresh').value});
  await refresh(); toast('Applied: '+t);
}
