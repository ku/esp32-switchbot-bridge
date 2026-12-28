import assert from 'node:assert/strict';
const nodes={},get=id=>nodes[id]??={value:'',disabled:true};
globalThis.document={getElementById:get};
globalThis.window={addEventListener(){}};
let ctl,ver='1.2.0',sends=0;
const port={
 getInfo:()=>({usbVendorId:6790,usbProductId:21971}),
 async open(){
  this.readable=new ReadableStream({start(c){ctl=c}});
  this.writable=new WritableStream({write(chunk){
   const s=new TextDecoder().decode(chunk).trim();
   if(s==='>version')ctl.enqueue(new TextEncoder().encode('@version '+ver+'\n'));
   if(s.startsWith('>sdk_token=')){sends++;ctl.enqueue(new TextEncoder().encode('@sdk_token ok\n'));}
  }});
 },async setSignals(){},async close(){this.readable=this.writable=null}
};
navigator.serial={requestPort:async()=>port,addEventListener(){}};
await import('../setup/token.js');
await get('check').onclick();assert(get('secret').disabled);assert.equal(sends,0);
ver='1.4.2+ge09d853c.dirty';await get('check').onclick();
assert(!get('secret').disabled);
get('secret').value='invalid';get('secret').oninput();assert(get('send').disabled);
get('secret').value='mgst_'+'A'.repeat(43);get('secret').oninput();assert(!get('send').disabled);
await get('send').onclick();assert.equal(sends,1);assert.equal(get('secret').value,'');assert.match(get('result').textContent,/保存できました/);
console.log('Version gate and SDK mock send passed');
