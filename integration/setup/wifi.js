'use strict';
const $=id=>document.getElementById(id), say=(id,v)=>$(id).textContent=v;
let port, reader, timer, check, probe, received=0, ready=false, busy=false;
$('ssid').value=/^#[a-zA-Z0-9_.-]{1,32}$/.test(location.hash)?location.hash.slice(1):'';
function controls(){
 $('connect').disabled=!!port||!navigator.serial;
 $('end').disabled=!reader||busy;
 $('join').disabled=$('pass').disabled=!ready||busy;
 $('ssid').disabled=busy;
}
async function disconnect(){
 clearTimeout(timer);clearInterval(check);clearInterval(probe);
 const r=reader,p=port;
 reader=null;ready=false;busy=false;$('pass').value='';controls();
 try{await r?.cancel()}catch{}
 try{await p?.close()}catch{}
 port=null;controls();say('status','未接続');
}
async function send(cmd){
 const w=port.writable.getWriter(),data=new TextEncoder().encode('\n>'+cmd+'\n');
 try{await w.write(data)}finally{data.fill(0);w.releaseLock()}
}
const errors={BUSY:'基板が使用中です。少し待ってください。',MISSING:'ネットワークが見つかりません。',PASSWORD:'パスワードを確認してください。',FAILED:'接続できません。保存していません。',SETUP:'Museの初期設定が必要です。',DHCP:'IPアドレスを取得できません。',SECURITY:'認証方式を確認してください。',FULL:'保存できるネットワーク数の上限です。',STORAGE:'設定の保存を確認できません。',INVALID:'入力を確認してください。',PREF:"接続先を保存しましたが優先設定に失敗しました。",ONLINE:"接続済みのネットワークを優先に設定しました。パスワードは変更していません。"};
function line(s){
 s=s.replace(/\x1b\[[0-9;]*m/g,'').trim();
 if(!ready&&s.startsWith('@version ')){
  clearInterval(probe);
  ready=/^@version 1\.4\.3(?:\+|$)/.test(s);clearTimeout(timer);
  say('status',ready?'USB接続済み · v1.4.3':'この設定にはv1.4.3が必要です。');controls();
  if(ready&&!port.writable.locked)send('curtain.url').catch(disconnect);
 }
 if(/^@URL http:\/\/(?:\d{1,3}\.){3}\d{1,3}\/$/.test(s)){
  clearInterval(check);$('url').href=s.slice(5);$('url').hidden=false;
 }
 if(busy&&s.startsWith('@WIFI ')){
  clearTimeout(timer);busy=false;controls();
  const code=s.slice(6);
  say('result',code==='SAVED'?'接続・保存しました。':errors[code]||'結果を確認できません。');
  if(['SAVED','ONLINE'].includes(code)){
   let tries=0;
   check=setInterval(()=>{if(++tries>12)clearInterval(check);else send('curtain.url').catch(disconnect)},1500);
  }
 }
}
async function read(r){
 let tail='';const decoder=new TextDecoder();
 try{while(reader===r){
  const {done,value}=await r.read();if(done||r!==reader)break;
  received+=value.length;
  const parts=(tail+decoder.decode(value,{stream:true})).split('\n');
  tail=parts.pop().slice(-256);for(const l of parts)line(l.trim());
 }}catch{}finally{r.releaseLock();if(reader===r)await disconnect()}
}
$('connect').onclick=async()=>{
 $('connect').disabled=true;
 try{
  port=await navigator.serial.requestPort({filters:[{usbVendorId:6790,usbProductId:21971}]});
  await port.open({baudRate:115200,bufferSize:65536});
  await port.setSignals({dataTerminalReady:false,requestToSend:false});
  reader=port.readable.getReader();read(reader);controls();
  received=0;ready=false;$('url').hidden=true;say('result','');
  const session=reader;
  let attempts=0;
  async function ask(){
   if(reader!==session||ready||busy||port.writable.locked)return;
   say('status','基板を確認中（'+(++attempts)+'回目） · 受信 '+received+' B');
   try{await send('version')}catch{if(reader===session)await disconnect()}
  }
  probe=setInterval(ask,1200);
  timer=setTimeout(()=>{
   clearInterval(probe);
   if(!ready&&reader===session)say('status',received?'受信 '+received+' B · バージョン未確認。切断してお知らせください。':'受信 0 B · 切断してお知らせください。');
  },18000);
  await ask();
 }catch{await disconnect();say('status','USBを開けませんでした。')}
};
$('end').onclick=disconnect;
const hex=a=>Array.from(a,b=>b.toString(16).padStart(2,'0')).join('');
$('join').onclick=async()=>{
 if(!ready||busy)return;
 const enc=new TextEncoder(),ssid=enc.encode($('ssid').value),pw=enc.encode($('pass').value);
 $('pass').value='';
 try{
  if(!ssid.length||ssid.length>32||pw.length<8||pw.length>63||[...ssid,...pw].some(v=>v<32||v===127))return say('result','SSIDは1〜32バイト、パスワードは8〜63バイトで入力してください。');
  if(!confirm('接続中のWi-Fiがあれば一時的に切断し、選んだネットワークへの接続を試しますか？'))return;
  clearInterval(check);$('url').hidden=true;busy=true;controls();say('result','接続確認中です。USBを抜かずにお待ちください。');
  timer=setTimeout(()=>{busy=false;controls();say('result','応答を確認できません。再接続して確認してください。')},55000);
  await send('curtain.wifi '+hex(ssid)+':'+hex(pw));
 }catch{await disconnect();say('result','USB送信を確認できません。')}
 finally{pw.fill(0)}
};
controls();if(!navigator.serial)say('status','MacのChromeで開いてください。');
