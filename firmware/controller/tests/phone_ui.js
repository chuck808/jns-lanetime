// Run with node firmware/controller/tests/phone_ui.js
const fs=require('fs'), assert=require('assert'), vm=require('vm');
const html=fs.readFileSync(__dirname+'/../include/phone_page.hpp','utf8');
const nodes={};
for(const [,id] of html.matchAll(/ id="(\w+)"/g))nodes[id]={value:'0'};
const listeners={};
const context={document:{getElementById:k=>nodes[k],querySelectorAll:()=>[],hidden:false,
  addEventListener:(type,fn)=>{listeners[type]=fn}},console};
const js=html.split('<script>')[1].split('</script>')[0].replace(/sync\(\);\s*$/,'');
vm.runInNewContext(js,context);
const fields=['deadbeef',2,10,1,1,'Finished',0,1,1,1500,'Ready','Ready',
 '8,200,1,1,20,19,1,3500,150','8,200,1,1,10,10,0,3900,250','0,1,1,0,1,0,10,7,24,23,1,1',''];
context.render(fields);
assert.equal(nodes.time.textContent,'1.500 s');
assert.equal(nodes.speed.textContent,'24.0 km/h');
assert.equal(nodes.wait.textContent,'Next arm in 7 s');
assert(nodes.arm.hidden && nodes.apply.disabled && !nodes.pause.hidden);
fields[14]='0,1,0,1,0,0,10,0,24,23,1,1';
nodes.post.value='1';context.render(fields);
assert(nodes.apply.disabled && nodes.signal.textContent==='No live data');
// Showing the page again refreshes it at once (phones suspend background pages).
assert.equal(typeof listeners.visibilitychange,'function');
let synced=0; context.sync=()=>{++synced};
vm.runInNewContext('sync=globalThis.sync',context);
listeners.visibilitychange(); assert.equal(synced,1);
context.document.hidden=true; listeners.visibilitychange(); assert.equal(synced,1);
console.log('Phone render tests passed');
