const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const html=fs.readFileSync(__dirname+'/../preview.html','utf8');
const code=html.split('<script>')[1].split('</script>')[0];
async function check(demo){
 const nodes={},requests=[];
 for(const [,id] of html.matchAll(/ id="(\w+)"/g))nodes[id]={setAttribute(k,v){this[k]=v}};
 const buttons=Array.from(html.matchAll(/data-c="(\w+)"/g),m=>({dataset:{c:m[1]}}));
 const ctx={location:{protocol:demo?'file:':'http:',origin:'http://curtain.local',host:'curtain.local'},document:{getElementById:id=>nodes[id],querySelectorAll:()=>buttons,addEventListener(){}},AbortSignal,setInterval(){},fetch:async(path,opts)=>{
 if(opts.method==='POST'){assert.equal(opts.headers['X-Curtain'],'1');requests.push(path);return {ok:true,json:()=>({})}}
 return {ok:true,json:()=>vm.runInContext('mock',ctx)};
 },WebSocket:class{constructor(url){assert.equal(url,'ws://curtain.local/ws')}}};
 vm.createContext(ctx);vm.runInContext(code,ctx);
 await new Promise(r=>setImmediate(r));
 assert.equal(nodes.level.textContent,'64%');assert.equal(nodes.ota.disabled,true);
 assert.equal(nodes.lum.value,25);
 nodes.lum.value='40';nodes.lum.oninput();
 nodes.night.checked=true;nodes.night.oninput();
 assert.equal(nodes.hours.hidden,false);
 nodes.from.valueAsNumber=nodes.until.valueAsNumber=420*60000;
 await nodes.lightSave.onclick();assert.match(nodes.lightNote.textContent,/時刻/);
 nodes.from.valueAsNumber=1320*60000;await nodes.lightSave.onclick();
 nodes.dark.checked=true;nodes.dark.oninput();assert.equal(nodes.lum.disabled,true);
 await nodes.lightSave.onclick();
 for(const b of buttons)await b.onclick();
 nodes.range.value=28;await nodes.move.onclick();
 nodes.eo.checked=nodes.ec.checked=true;nodes.o.value=nodes.c.value='07:10';await nodes.save.onclick();
 assert.match(nodes.saved.textContent,/確認/);
 nodes.c.value='20:00';await nodes.save.onclick();
 nodes.eo.checked=nodes.ec.checked=false;await nodes.save.onclick();
 assert.deepEqual(requests,demo?[]:['led/40/2/1320/420','led/40/1/1320/420','refresh','close','stop','open','position/28','schedule/430/1200','schedule/off/off'].map(x=>'/v1/'+x));
 if(demo)assert.equal(nodes.level.textContent,'28%');
}
check(true).then(()=>check(false)).then(()=>console.log('Web dashboard tests passed'));
