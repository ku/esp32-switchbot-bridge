const vm=require('node:vm'),fs=require('node:fs'),assert=require('node:assert/strict');
const nodes={},get=id=>nodes[id]??={dataset:{},children:[],replaceChildren(){this.children=[]},prepend(n){this.children.unshift(n)},removeAttribute(k){delete this[k]}};
let timer,resume,closed=false,ips=[];
const writes=[],port={
 open(){},close(){closed=true},
 readable:{getReader:()=>({read:()=>new Promise(r=>resume=r),releaseLock(){},cancel(){resume({done:true})}})},
 writable:{getWriter:()=>({write:b=>writes.push(new TextDecoder().decode(b)),releaseLock(){}})}
};
const env={document:{getElementById:get,createElement:()=>({})},navigator:{serial:{requestPort:async()=>port}},
 location:{protocol:'http:'},fetch:async()=>({ok:true,json:async()=>ips}),AbortSignal,TextEncoder,TextDecoder,setInterval:f=>timer=f,clearInterval(){}};
vm.runInNewContext(fs.readFileSync(require('node:path').join(__dirname,'../setup/health.js'),'utf8'),env);
const tick=()=>new Promise(r=>setImmediate(r));
const send=async line=>{resume({value:new TextEncoder().encode(line)});await tick()};
(async()=>{
 await get('connect').onclick();await tick();
 await send('@ver');await send('sion 1.4.4+ge09d853c.dirty\r\n@WAIT\nhb t=310s setup=done wifi=down ws=down raw=down ble=companion\n');
 assert.equal(get('version').textContent,'1.4.4');
 assert.match(get('status').textContent,/未接続/);
 await send('W (123) wifi: station disconnected reason=201 rssi=-90\nSSID secret\n@URL http://127.0.0.1/\n');
 assert.match(get('hint').textContent,/201/);
 assert(!JSON.stringify(nodes).includes('secret'));assert(get('direct').hidden);
 await send('hb t=320s setup=done wifi=up ws=up raw=down ble=companion\n@CURTAIN BOUND IDLE HTTPS\n@URL http://192.168.1.9/\n');
 assert.match(get('status').textContent,/解決できません/);
 assert.equal(get('direct').href,'http://192.168.1.9/');
 ips=['192.168.1.8'];get('refresh').onclick();await tick();assert.match(get('status').textContent,/不一致/);
 ips=['192.168.1.9'];get('refresh').onclick();await tick();assert.match(get('status').textContent,/が一致/);
 await send('@NET HTTP_FAILED\n');assert.match(get('status').textContent,/HTTP/);
 await send('@WAIT\n');assert(get('direct').hidden);
 assert(writes.length&&writes.every(x=>x==='\n>version\n>curtain.status\n>curtain.url\n'));
 await get('stop').onclick();assert(closed);assert(!get('connect').disabled);
 console.log('USB diagnostics passed');
})();
