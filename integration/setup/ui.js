'use strict';
const $=id=>document.getElementById(id),say=(id,t)=>$(id).textContent=t;
let port,reader,tick,timeout,busy='',state='',writing=false,last=0;
const pick=$('pick');
function controls(){
 const free=reader&&!writing&&!busy;
 $('connect').disabled=!!port||!navigator.serial;
 $('end').disabled=!reader||writing;
 $('scan').disabled=!free||state!=='UNBOUND';
 pick.disabled=$('scan').disabled||pick.length<2;
 $('bind').disabled=pick.disabled||!pick.value;
 $('url').disabled=!free||state!=='BOUND';
 $('forget').disabled=!free||state!=='BOUND';
}
function reset(){pick.length=1;pick.value=''}
function complete(msg){clearTimeout(timeout);busy='';say('note',msg);controls()}
async function end(){
 const r=reader,p=port;
 say('address','');reader=null;state='';say('diag','');say('next','');clearInterval(tick);reset();complete('');
 try{await r?.cancel()}catch{}
 try{await p?.close()}catch{}
 port=null;controls();say('status','未接続');
}
async function send(cmd,action=''){
 if(!reader||busy||writing)return;
 writing=true;busy=action;controls();
 if(action)timeout=setTimeout(()=>{reset();state='';complete('応答を確認できません。再接続してください。')},16000);
 try{
  const w=port.writable.getWriter();
  try{await w.write(new TextEncoder().encode('>'+cmd+'\n'))}finally{w.releaseLock()}
 }catch{await end()}finally{writing=false;controls()}
}
$('url').onclick=()=>send('curtain.url');
function line(t){
 if(/^@URL http:\/\/(?:\d{1,3}\.){3}\d{1,3}\/$/.test(t)){say('address',t.slice(5));return;}
 if(t==='@WAIT'){say('address','Wi-Fi 接続待ち');return;}
 const hb=t.match(/hb t=\d+s setup=([a-z_]+) wifi=(up|down) ws=(up|down) raw=(?:up|down) ble=([a-z_]+)/);
 if(hb){
  const [,stage,wifi,ws,ble]=hb;
  const stages={idle:'待機',advertising:'追加待ち',confirm:'本体確認待ち',confirmed:'確認済み',auth:'認証中',wifi:'Wi-Fi設定中',vm:'Muse接続中',done:'完了',failed:'失敗',reset:'リセット中'};
  say('diag','初期設定 '+(stages[stage]||'処理中')+' ／ Wi-Fi '+(wifi==='up'?'接続済み':'未接続')+' ／ Muse '+(ws==='up'?'接続済み':'未接続'));
  let next='';
  if(state==='WAIT'){
   if(stage==='confirm')next='Museアプリで確認を求められたらBOOTを短く押してください。';
   else if(stage==='advertising'||ble==='advertising'&&stage!=='done')next='iPhoneのMuseアプリでガジェットを追加してください。';
   else if(stage==='failed')next='Museアプリでエラー内容を確認してください。';
   else if(stage!=='done')next='Museアプリのセットアップを最後まで進めてください。';
   else if(wifi==='down')next='基板のWi-Fi接続を確認してください。';
   else next='Wi-Fi接続済みです。検索が有効にならない場合はこの表示をお知らせください。';
  }
  say('next',next);return;
 }
 let m=t.match(/^@CURTAIN (WAIT|BOUND|UNBOUND) ([A-Z_]+) (WAIT|HTTPS)$/);
 if(m){
  state=m[1];last=Date.now();
  if(state!=='UNBOUND')reset();if(state!=='WAIT')say('next','');
  say('status',state==='WAIT'?'USB接続済み。カーテン検索の準備待ちです。':state==='UNBOUND'?'登録できます。':'登録済み　'+(m[3]==='HTTPS'?'HTTPS 起動済み':'HTTPS 待機中')+'　前回のBLE応答 '+m[2]);
  controls();return;
 }
 if(!busy)return;
 if(t==='@INVALID'||t==='@BUSY'||t==='@SCANFAIL'){reset();complete('処理できません。少し待って再検索してください。');return}
 if(busy==='scan'){
  m=t.match(/^@FOUND ([0-9]|1[01]) ([A-F0-9]{6}) (-?\d+) [01]$/);
  if(m)pick.add(new Option(m[2]+'　'+m[3]+' dBm',m[1]+' '+m[2]));
  if(t==='@DONE')complete(pick.length>1?'末尾6桁が一致する機器を選んでください。':'検出なし。基板を近づけて再検索してください。');
 }else if(t==='@BOUND'&&busy==='bind'){state='BOUND';reset();complete('登録を保存しました。');send('curtain.status')}
 else if(t==='@FORGOTTEN'&&busy==='forget'){state='';reset();complete('解除しました。基板の再起動を待っています。')}
}
async function read(r){
 let text='';const decoder=new TextDecoder();
 try{
  while(r===reader){
   const {value,done}=await r.read();if(done||r!==reader)break;
   const lines=(text+decoder.decode(value,{stream:true})).split('\n');
   text=lines.pop().slice(-256);
   for(const t of lines)line(t.trim());
  }
 }catch{}finally{r.releaseLock();if(r===reader)await end()}
}
$('connect').onclick=async()=>{
 $('connect').disabled=true;
 try{
  port=await navigator.serial.requestPort({filters:[{usbVendorId:6790,usbProductId:21971}]});
  await port.open({baudRate:115200,bufferSize:65536});
  try{await port.setSignals({dataTerminalReady:false,requestToSend:false})}catch{}
  reader=port.readable.getReader();read(reader);controls();
  say('status','統合版の応答を確認中…');last=Date.now();
  tick=setInterval(()=>{
   if(!busy&&Date.now()-last>10000){state='';reset();controls();say('status','統合版の応答を待っています。')}
   send('curtain.status');
  },2500);
  send('curtain.status');
 }catch{await end();say('status','接続できません。USBの使用状況を確認してください。')}
};
$('scan').onclick=()=>{reset();say('note','検索中…');send('curtain.scan','scan')};
pick.onchange=controls;
$('bind').onclick=()=>{if(pick.value&&confirm('末尾 '+pick.value.split(' ')[1]+' のカーテンを操作対象として保存しますか？'))send('curtain.bind '+pick.value,'bind')};
$('forget').onclick=()=>{if(confirm('操作対象を解除し、基板を再起動しますか？'))send('curtain.forget','forget')};
$('end').onclick=end;
if(!navigator.serial)say('status','MacのChromeを使用してください。');
controls();
