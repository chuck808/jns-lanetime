#pragma once
static const char kPhonePage[]=R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>JNS LaneTime · Track control</title>
<style>
*{box-sizing:border-box}body{margin:auto;max-width:520px;background:#091622;color:#fcf8ed;font:16px system-ui,sans-serif;padding:16px;font-variant-numeric:tabular-nums}
header,nav,.row,.bar{display:flex;align-items:center;justify-content:space-between;gap:8px}
header{font-weight:700}header b{font:italic 1000 32px Arial;letter-spacing:-2px}i,.green{color:#71f8b0}i{letter-spacing:-3px}
nav{border-bottom:1px solid #3a5366;margin:10px 0 20px;gap:0}nav button{background:none;border-radius:0;border-bottom:4px solid transparent;padding:12px 0}
nav .active{border-color:#71f8b0;color:#71f8b0}
button,select,input{font:inherit;color:inherit;min-width:0;padding:13px 9px;border:0;border-radius:10px;background:#233f54;font-weight:700;accent-color:#71f8b0}
button{cursor:pointer;flex:1;min-height:48px}button:disabled{opacity:.42;cursor:default}
.primary{background:#71f8b0;color:#071a25}.danger{color:#ff9d94;border:1px solid;background:none}
section,.badge{background:linear-gradient(120deg,#1a3448,#102635);border:1px solid #284355;border-radius:14px;padding:16px;margin:14px 0}
h1,h2,p{margin:8px 0}h1{font-size:26px;font-style:italic}h2{font-size:20px}label{display:block;margin:16px 0 6px}
#time{font:bold italic clamp(42px,14vw,74px) Arial;letter-spacing:-2px}
.row{padding:12px 0;border-bottom:1px solid #344e60}.row:last-child{border:0}
p,small{color:#b4c9d6;font-size:14px;line-height:1.45}
#note,#phase,#why,#wait{color:#ffc064}#note:empty,#why:empty,#wait:empty{display:none}
.badge{font-size:14px;text-transform:uppercase;font-weight:bold;letter-spacing:1px}
input,select{width:100%}input[type=range]{padding:0}output{float:right;color:#71f8b0}
table{width:100%;border-collapse:collapse;font-size:14px}td,th{padding:12px 0;border-bottom:1px solid #345064;text-align:right}td:first-child,th:first-child{text-align:left}
[hidden]{display:none!important}progress{width:100%;accent-color:#71f8b0}
</style>
<header><b>JNS <i>//</i></b><span>LaneTime <span id="link">○</span></span></header>
<nav><button>Run</button><button>Setup</button><button>IR</button><button>Stats</button></nav>
<p id="note" role="status"></p>
<main>
<div class="badge" id="summary">Connecting…</div>
<section><h1 id="phase">Waiting for ST-1</h1><div id="time">—</div><h2 id="speed"></h2><p id="why"></p></section>
<section><div class="row">ST-1 · Start <strong id="start"></strong></div><div class="row">FN-1 · Finish <strong id="finish"></strong></div></section>
<h2 id="wait"></h2><progress id="bar" hidden></progress>
<div class="bar"><button class="primary" id="arm" disabled>Arm lane</button><button id="pause" hidden>Pause</button><button class="danger" id="cancel" disabled>Cancel</button></div>
<p id="guide"></p>
</main>
<main hidden><h1>Session setup</h1><section>
<label for="mode">One lane · 10 m</label>
<select id="mode"><option value="1">Anonymous Free-ride</option><option value="0">Flying · manual arm</option></select>
<label for="hold">Free-ride result hold <output id="seconds">10 s</output></label>
<input id="hold" type="range" min="8" max="60" value="10">
<p>Free-ride skips RFID, effort recording and uploads. The next run arms automatically after a successful finish. A fault pauses the session.</p>
<p>Flying keeps the normal effort queue. Set other distances or Standing on the MagTag.</p></section>
<div class="bar"><button id="setup" class="primary" disabled>Apply setup</button></div><p>Applies for this boot. Return to Run to start.</p></main>
<main hidden><h1>IR calibration</h1>
<select id="post"><option value="0">ST-1 · Start</option><option value="1">FN-1 · Finish</option></select>
<section><h2 id="signal"></h2><p id="actual"></p>
<label for="tx">Transmitter</label><select id="tx"><option value="1">On · 38 kHz</option><option value="0">Off · diagnostic</option></select>
<label for="pwm">PWM <output id="power"></output></label><input id="pwm" type="range" min="1" max="128" value="8">
<label for="us">Confirm break (µs)</label><input id="us" type="number" min="100" max="5000" value="200">
<div class="row">Clear time <b>20 ms</b></div>
<div class="bar"><button id="defaults">Defaults</button><button id="apply" disabled>Apply</button></div>
</section><div class="bar"><button id="save" class="primary" disabled>Apply and save</button></div>
<p>Defaults fill the form. Save stores PWM and confirmation on the selected post. TX restarts on. Pause before editing. Check the return with and without the reflector.</p></main>
<main hidden><h1>Diagnostics</h1><section id="counts"></section>
<section><table><thead><tr><th>Beam</th><th>ST-1</th><th>FN-1</th></tr></thead><tbody id="stats"></tbody></table></section>
<p>Widths in µs. Completed pulses only. FN-1 widths saturate at 65,535 µs. Beam counters restart on calibration. One bike can cause several breaks.</p>
<div class="bar"><button id="clear" disabled>Clear counters</button></div></main>
<p id="feedback"></p>
<script>
const $=id=>document.getElementById(id), put=(id,v)=>$(id).textContent=v;
let view='',rev=0,posts=[],busy=false,queued=null,poll,dirty=false,setupDirty=false,online=false,last;
function tab(n){
 document.querySelectorAll('main').forEach((e,i)=>e.hidden=i!==n);
 document.querySelectorAll('nav button').forEach((e,i)=>e.className=i===n?'active':'');
}
document.querySelectorAll('nav button').forEach((e,i)=>e.onclick=()=>tab(i));tab(0);
function power(){put('power',$('pwm').value+' · '+(100*$('pwm').value/256).toFixed(2)+'%')}
function fill(p){$('pwm').value=p[0];$('us').value=p[1];$('tx').value=p[2];power()}
function optics(){
 const p=posts[+$('post').value];
 put('signal',!p?'No live data':!p[2]?'TX off':p[3]?'Beam clear':'No stable return');
 put('actual',p?'Applied PWM '+p[0]+' · '+p[1]+' µs':'');
 if(p&&!dirty)fill(p);
}
$('post').onchange=()=>{dirty=false;optics();if(last)render(last)};
$('defaults').onclick=()=>{dirty=true;fill([8,200,1])};
for(const k of ['tx','us','pwm'])$(k).oninput=()=>{dirty=true;power()};
$('hold').oninput=$('mode').onchange=()=>{setupDirty=true;put('seconds',$('hold').value+' s')};
function render(d){
 if(d.length<15)throw Error();
 last=d;$('pause').disabled=$('defaults').disabled=false;
 const [v,free,cycling,edit,linked,pending,hold,remaining,starts,finishes,faults,timeouts]=d[14].split(',').map(Number);
 rev=v;view=d.slice(0,3).join('/');posts=[d[12].split(',').map(Number),linked?d[13].split(',').map(Number):null];
 const ms=+d[9],state=d[5],good=+d[6];
 put('link','●');$('link').className='green';
 put('summary',(free?'Free-ride':+d[4]?'Flying':'Standing')+' / '+d[3]+' lane'+(d[3]==1?'':'s')+' / '+d[2]+' m');
 put('phase',state);put('time',ms?(ms/1000).toFixed(3)+' s':'—');
 put('speed',ms?(Math.floor((+d[2]*36000+Math.floor(ms/2))/ms)/10).toFixed(1)+' km/h':'');
 put('why',d[11]==='Ready'?'':d[11]);put('start',+d[8]?'Clear':'Check beam');put('finish',d[10]);
 $('start').className=+d[8]?'green':'';$('finish').className=d[10]==='Ready'?'green':'';
 put('wait',remaining?'Next arm in '+remaining+' s':cycling&&state==='Finished'?'Waiting for readiness':'');
 $('bar').hidden=!remaining;$('bar').max=hold;$('bar').value=hold-remaining;
 $('arm').hidden=!!cycling;$('arm').disabled=!good;
 put('arm',free?'Start / resume':state==='Finished'?'Arm next run':'Arm lane');
 $('pause').hidden=!cycling;$('cancel').disabled=!+d[7];put('cancel',free?'End session':'Cancel');
 put('guide',free?'Arm only on a clear course. Pause cancels any live run. Check for Armed before each rider.':'Use Setup for anonymous testing. Flying records efforts in RAM.');
 if(!setupDirty){$('mode').value=free;$('hold').value=hold;put('seconds',hold+' s')}
 $('setup').disabled=!edit;
 for(const k of ['apply','save'])$(k).disabled=!edit||(+$('post').value&&!linked)||!+d[4]||+d[3]!==1;
 $('clear').disabled=!edit||!+d[4]||+d[3]!==1;
 optics();
 $('counts').innerHTML=['Starts','Finishes','Timeouts','Faults (incl. timeouts)'].map((k,i)=>'<div class="row">'+k+'<b>'+[starts,finishes,timeouts,faults][i]+'</b></div>').join('');
 $('stats').innerHTML=['Last break','Shortest','Raw','Confirmed','Rejected'].map((k,i)=>'<tr><td>'+k+'</td>'+posts.map((p,j)=>{const x=p?p[[7,8,4,5,6][i]]:null;return '<td>'+(x===null||(!x&&i<2)?'—':x+(j&&i<2&&x===65535?'+':''))+'</td>'}).join('')+'</tr>').join('');
 put('feedback',pending?'Waiting for FN-1…':d[15]||'');
}
async function sync(cmd){
 if(busy||(!online&&cmd))return;
 clearTimeout(poll);busy=true;
 const ctl=new AbortController(),limit=setTimeout(()=>ctl.abort(),3000);
 try{
  if(cmd){
   const r=await fetch('/control',{method:'POST',headers:{'X-LaneTime-View':view,'X-LaneTime-Command':[rev,...cmd].join('/')},signal:ctl.signal});
   put('note',r.ok?'Command queued. Check status.':'State changed. Check before retrying.');
   if(r.ok){dirty=setupDirty=false;if(cmd[0]===3)tab(0)}
  }
  const r=await fetch('/status',{cache:'no-store',signal:ctl.signal});
  if(!r.ok)throw Error();
  const d=(await r.text()).split('\n');
  if(!cmd)put('note','');
  online=true;render(d);
 }catch(e){online=false;put('link','Offline');document.querySelectorAll('main button').forEach(b=>b.disabled=true);$('link').className='';put('note','Offline · last reading only. Check ST-1 before continuing.')}
 finally{
  clearTimeout(limit);busy=false;
  const q=queued; queued=null;
  if(q&&online&&q.view===view&&q.rev===rev)sync(q.args);
  else {if(q&&online)put('note','Attempt changed. Check status and tap again.');poll=setTimeout(()=>sync(),350)}
 }
}
function send(...args){if(busy){if(!queued||args[0]===2||args[0]===4)queued={args,view,rev};return}sync(args)}
$('arm').onclick=()=>send(1,0,0,8,200,1,10);
$('cancel').onclick=()=>send(2,0,0,8,200,1,10);
$('pause').onclick=()=>send(4,0,0,8,200,1,10);
$('setup').onclick=()=>send(3,+$('mode').value,0,8,200,1,+$('hold').value);
$('clear').onclick=()=>send(6,posts[1]?1:0,3,8,200,1,10);
for(const k of ['apply','save'])$(k).onclick=()=>{
 if(!$('us').value||!$('us').reportValidity())return;
 send(5,+$('post').value,k==='save'?2:1,+$('pwm').value,+$('us').value,+$('tx').value,10)
};
// Phones suspend background pages: refresh as soon as the page is shown again.
document.addEventListener('visibilitychange',()=>{if(!document.hidden&&!busy)sync()});
sync();
</script></html>)HTML";
