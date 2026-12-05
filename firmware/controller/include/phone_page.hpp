#pragma once
static const char kPhonePage[]=R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>JNS LaneTime · Track control</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#f6f4ec;color:#171918;font:18px system-ui,sans-serif}
main{max-width:34rem;margin:auto;padding:1rem;min-height:95vh;display:flex;flex-direction:column;gap:1rem}
header,.row{display:flex;align-items:center;justify-content:space-between;gap:1rem}
header{border-bottom:1px solid #bbb;padding-bottom:1rem}header strong{font-size:1.45rem}
h1{font-size:2.2rem;margin:0}p{margin:.35rem 0}section{padding:1.2rem;border-radius:.75rem}
#card{background:#222624;color:white}#card.ready,button.primary{background:#b6f63b;color:#111}
h2{font-size:clamp(2rem,10vw,3.8rem);margin:0;font-variant-numeric:tabular-nums}
.row{border-bottom:1px solid #ccc;padding:.65rem 0}button{margin-top:auto;padding:1rem;border:2px solid #171918;border-radius:.6rem;font:700 1.4rem system-ui;background:transparent;color:inherit}
button:disabled{opacity:.55}small{font-size:.9rem}
</style>
<main><header><strong>JNS LaneTime</strong><small id="link">Connecting…</small></header>
<div><h1>Track control</h1><p id="setup"></p></div>
<section id="card" aria-live="polite"><h2 id="title">Connecting…</h2><p id="detail"></p></section>
<div><div class="row"><b>ST-1 · Start beam</b><span id="beam">—</span></div>
<div class="row"><b>FN-1 · Finish post</b><span id="finish">—</span></div>
<p id="why" role="status"></p></div><button id="act" disabled>Waiting for ST-1</button></main>
<script>
const el=id=>document.getElementById(id),button=el('act');
let command='',view='',timer,polling=false,sending=false,serial=0;
async function call(path,options={}){
  const abort=new AbortController(),limit=setTimeout(()=>abort.abort(),2500);
  try {const res=await fetch(path,{...options,cache:'no-store',signal:abort.signal});
    if(!res.ok)throw Error(res.status);return await res.text();}
  finally{clearTimeout(limit);}
}
function render(text){
  const [boot,run,metres,lanes,flying,state,arm,cancel,clear,ms,finish,reason]=text.split('\n');
  if(!reason || !boot)throw Error('Incomplete state');
  view=[boot,run,metres].join('/');
  const ready=arm==='1',active=cancel==='1',finished=state==='Finished',pilot=lanes==='1'&&flying==='1';
  command=ready?'arm':active?'cancel':'';
  el('link').textContent='● ST-1 connected';
  el('setup').textContent=(lanes==='1'?'Lane 1':'Lanes 1–'+lanes)+' · '+metres+' m · '+(flying==='1'?'Beam start':'Standing start');
  el('finish').textContent=finish;
  el('beam').textContent=clear==='1'?'Clear':'Not clear';
  el('title').textContent=finished?(+ms?(+ms/1000).toFixed(3)+' s':'DNF'):state==='Idle'?(ready?'Ready to arm':'Waiting'):state;
  el('detail').textContent=finished?'Run '+run+' · Lane 1 · Finished':state==='Armed'&&pilot?'Waiting for start beam':state==='Running'?'Waiting for finish':state==='Idle'&&ready?'Start and finish ready':state==='Fault'?'Attempt invalid':'';
  el('why').textContent=reason==='Ready'?'':reason;
  el('card').className=state==='Idle'&&ready?'ready':'';
  button.textContent=active?'Cancel run':finished?'Arm next run':'Arm lane';
  button.className=active?'':'primary';button.disabled=!command;
}
function offline(){command='';el('link').textContent='Disconnected';el('title').textContent='Reconnecting…';
  el('detail').textContent='Waiting for ST-1 status';el('card').className='';el('beam').textContent='—';el('finish').textContent='—';
  el('why').textContent='';button.disabled=true;}
async function poll(){
  if(polling||sending)return;polling=true;const version=serial;clearTimeout(timer);
  try{const text=await call('/status');if(version===serial)render(text);}catch{if(version===serial)offline();}
  finally{polling=false;if(!sending)timer=setTimeout(poll,version===serial?500:0);}
}
button.onclick=async()=>{
  if(!command||sending)return;
  clearTimeout(timer);sending=true;serial++;button.disabled=true;
  try{await call('/'+command,{method:'POST',headers:{'X-LaneTime-View':view}});}
  catch{el('why').textContent='Checking controller state…';}
  finally{sending=false;poll();}
};
document.addEventListener('visibilitychange',()=>{if(!document.hidden)poll();});poll();
</script></html>)HTML";
