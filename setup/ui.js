'use strict';
const el=id=>document.getElementById(id), say=(id,s)=>el(id).textContent=s;
const codec=new TextEncoder(), hex=a=>Array.from(a,x=>x.toString(16).padStart(2,'0')).join('');
let port,reader,poll,timer,verified=false,configured=false,phase='',sending=false,last=0;
const target=el('target');
function update(){
 if(!verified)el('lan').hidden=true;
 const free=verified&&!phase&&!sending;
 el('link').disabled=!!port||!navigator.serial;
 el('disconnect').disabled=!reader||sending;
 el('scan').disabled=el('refresh').disabled=!free;
 target.disabled=!free||target.length<2;
 el('save').disabled=!free||!target.value;
 el('openCurtain').disabled=el('closeCurtain').disabled=el('clear').disabled=!free||!configured;
 say('badge',verified?'USB 接続済み':'USB 未接続');
}
function resetList(){target.length=1;target.value='';say('found','')}
function waitFor(name){
 clearTimeout(timer);phase=name;update();
 if(name)timer=setTimeout(()=>{
  verified=false;resetList();waitFor('');say('status','応答待ちです。戻らない場合は切断して再接続してください。')
 },20000);
}
function result(s){
 const msgs={IDLE:'操作待ち',CONNECTING:'Bluetooth接続中',SENT:'応答待ち',ACCEPTED:'カーテンが指示を受理しました。実際の開閉状態を確認してください。',DEVICE_BUSY:'カーテンは使用中です。'};
 say('result',msgs[s]||'操作を確認できませんでした（'+s+'）。アプリを閉じ、基板を近づけてください。');
}
function line(s){
 let m=s.match(/^@HW678-CLOSE 1\.2\.0 ([01]) (\d{1,3}(?:\.\d{1,3}){3}) (\d+) ([A-Z_]+)$/);
 if(m){
  verified=true;last=Date.now();configured=m[1]==='1';
  if(phase==='restart')waitFor('');
  say('status','HW678-CLOSE 1.2.0　'+(configured?'設定済み':'未設定'));
  say('wifi',!configured?'未設定':m[3]!=='0'?'Wi-Fi再接続中（理由 '+m[3]+'）。SSIDとパスワードを確認してください。':m[2]==='0.0.0.0'?'Wi-Fi接続中…':'Wi-Fi接続済み　'+m[2]);
  el('lan').hidden=true;
  if(configured&&m[3]==='0'&&/^(10\.|192\.168\.|172\.(1[6-9]|2[0-9]|3[01])\.)/.test(m[2])&&m[2].split('.').every(v=>String(Number(v))===v&&Number(v)<256)){
   el('lan').href='http://'+m[2]+'/api/hw678local/lights';el('lan').hidden=false;
  }
  if(!phase)result(m[4]);update();return;
 }
 if(!verified)return;
 m=s.match(/^@FOUND ([0-9]|1[01]) ([0-9A-F]{6}) (-?\d+) [01]$/);
 if(m&&phase==='SCAN')target.add(new Option('末尾 '+m[2]+'　'+m[3]+' dBm',m[1]));
 if(s==='@DONE'&&phase==='SCAN'){
  say('found',target.length>1?(target.length-1)+'台検出。末尾を照合して選んでください。':'見つかりません。アプリを閉じて近くで再検索してください。');waitFor('');
 }
 if(['@BUSY','@SCANFAIL','@INVALID'].includes(s)){
  say(phase==='SCAN'?'found':phase==='SET'?'wifi':'result',s==='@INVALID'?'保存できません。再検索して入力を確認してください。':'処理できませんでした。5秒以上待って再試行してください。');waitFor('');
 }
 if(s==='@SAVED'||s==='@CLEARED'){
  verified=configured=false;resetList();say('echo','');say('result','');say('wifi','再起動中…');
  say('status',s==='@SAVED'?'設定を保存しました。':'設定を消去しました。');waitFor('restart');
 }
 if(s==='@QUEUED')say('result','指示を送信中…');
 if(/^@RESULT [A-Z_]+$/.test(s)){if(phase==='CLOSE'||phase==='OPEN')waitFor('');result(s.slice(8))}
 const events={'@ALEXA_OFF':'LANからオフ指示を受信（開ける）','@ALEXA_ON':'LANからオン指示を受信（閉める）','@TLS CONNECTED':'HTTPS 接続成立','@TLS ERROR':'TLS 通信エラー'};
 let label=events[s];
 const net=s.match(/^@NET (\d+) (HTTP|HTTPS|SSDP) ([A-Z]+) ([A-Z]+)$/);
 if(net)label='端末 '+(net[1]==='0'?'不明':net[1])+'　'+net.slice(2).join(' ');
 if(/^@TLS (READY|WAIT|FAILED)( \d+)?$/.test(s)){
  say('tls',s.startsWith('@TLS READY')?'HTTPS 起動済み':'HTTPS 起動未確認');
 }
 if(label){
  const log=el('echo'),item=document.createElement('li');
  item.textContent=new Date().toLocaleTimeString('ja-JP')+'　'+label;
  log.prepend(item);
  if(log.children.length>40)log.lastElementChild.remove();
 }
}
async function disconnect(msg){
 const p=port,r=reader;reader=null;clearInterval(poll);verified=configured=false;waitFor('');resetList();
 el('pw').value='';say('status',msg);for(const id of ['wifi','echo','result','tls'])say(id,'');
 try{await r?.cancel()}catch{}
 try{await p?.close()}catch{}
 port=null;update();
}
async function read(r){
 const decoder=new TextDecoder();let buf='';
 try{
  while(reader===r){
   const {value,done}=await r.read();if(done||reader!==r)break;
   const parts=(buf+decoder.decode(value,{stream:true})).split('\n');
   buf=parts.pop().slice(-512);for(const part of parts)line(part.trim());
  }
 }catch{}finally{r.releaseLock();if(reader===r)await disconnect('USB通信が終了しました。再接続してください。')}
}
async function send(cmd,action=''){
 if(!reader||sending||(action&&(!verified||phase)))return;
 sending=true;if(action)waitFor(action);update();
 try{
  const w=port.writable.getWriter();
  try{await w.write(codec.encode(cmd+'\n'))}finally{w.releaseLock()}
 }catch{if(reader)await disconnect('送信できません。再接続してください。')}
 finally{sending=false;update()}
}
function statusCheck(){
 if(verified&&Date.now()-last>12000&&!phase){verified=false;resetList();say('status','応答待ち…');update()}
 if(!phase||phase==='restart')send('\nSTATUS\nDIAG');
}
el('link').onclick=async()=>{
 el('link').disabled=true;
 try{
  port=await navigator.serial.requestPort({filters:[{usbVendorId:6790,usbProductId:21971}]});
  const info=port.getInfo();if(info.usbVendorId!==6790||info.usbProductId!==21971)throw Error();
  await port.open({baudRate:115200,bufferSize:65536,flowControl:'none'});
  try{await port.setSignals({dataTerminalReady:false,requestToSend:false})}catch{}
  reader=port.readable.getReader();read(reader);say('status','基板を確認中… 応答がなければRSTを一度押してください。');
  update();poll=setInterval(statusCheck,3000);statusCheck();
 }catch{await disconnect('未接続です。他のタブのUSB接続を閉じ、USB Single Serialを選んでください。')}
};
el('disconnect').onclick=()=>disconnect('切断しました。');
el('refresh').onclick=statusCheck;
el('scan').onclick=()=>{resetList();say('found','検索中…');send('SCAN','SCAN')};
target.onchange=update;
el('save').onclick=()=>{
 const ssid=codec.encode(el('ssid').value),pw=codec.encode(el('pw').value);
 if(!target.value||!ssid.length||ssid.length>32||pw.length<8||pw.length>63||ssid.includes(0)||pw.includes(0)){
  say('wifi','機器を選び、SSIDは1〜32バイト、パスワードは8〜63バイトで入力してください。');return;
 }
 el('pw').value='';say('wifi','保存中…');send('SET '+target.value+' '+hex(ssid)+' '+hex(pw),'SET');pw.fill(0);
};
el('closeCurtain').onclick=()=>{if(configured&&confirm('保存済みのカーテンが閉まります。人や物がないことを確認しましたか？'))send('CLOSE','CLOSE')};
el('clear').onclick=()=>{if(configured&&confirm('基板に保存したWi-Fiとカーテンの設定を消去しますか？'))send('CLEAR','CLEAR')};
if(!navigator.serial)say('status','このページをMacのChromeで開いてください。');
update();
el('openCurtain').onclick=()=>{if(configured&&confirm('保存済みのカーテンが開きます。人や物がないことを確認しましたか？'))send('OPEN','OPEN')};
