'use strict';
const $=id=>document.getElementById(id);
const put=(id,text)=>$(id).textContent=text;
const fields=['wifi','ip','dns','muse','binding','version','uptime'];
let active;
function eventLine(text){
 const list=$('events'),item=document.createElement('li');
 item.textContent=new Date().toTimeString().slice(0,8)+'　'+text;
 list.prepend(item);
 if(list.children.length>40)list.lastChild.remove();
}
function banner(title,hint,warn=false){
 put('status',title);put('hint',hint);$('status').dataset.warn=warn;
}
function address(s,ip){
 if(s.ip!==ip)eventLine(ip?'IP を取得 '+ip:'IP なし');
 s.ip=ip;
 put('ip',ip||'未取得');
 $('direct').hidden=!ip;
 if(ip)$('direct').href='http://'+ip+'/';
 else $('direct').removeAttribute('href');
}
function localIP(ip){
 if(!/^\d{1,3}(\.\d{1,3}){3}$/.test(ip))return false;
 const a=ip.split('.').map(Number);
 return a.join('.')===ip && a.every(v=>v<=255) &&
  (a[0]===10 || (a[0]===192&&a[1]===168) || (a[0]===172&&a[1]>=16&&a[1]<=31));
}
function assess(s){
 if(s!==active||s.closing)return;
 if(Date.now()-(s.last||s.start)>12000){
  if(!s.stale){s.stale=true;address(s,'');for(const id of fields)put(id,'—');s.dns=null;s.wifi=null;s.httpFailed=false;eventLine('USB 応答待ち')}
  return banner('USB の応答がありません','下側の端子、ケーブル、ほかのタブの接続を確認し、切断後に再接続してください。',true);
 }
 if(!s.last)return;
 if(s.httpFailed)return banner('HTTP サーバーの起動に失敗','基板のログに HTTP_FAILED が出ました。履歴をコピーしてから基板を再起動してください。',true);
 if(s.wifi==='down'&&!s.ip)return banner('Wi-Fi 未接続',s.reason||'基板の 2.4 GHz Wi-Fi とルーターの接続状況を確認してください。',true);
 if(!s.ip&&s.unbound)return banner('カーテン未登録','Wi-Fi 接続後に USB 設定ページでカーテンを登録してください。',true);
 if(!s.ip)return banner('操作画面の IP を待っています','基板からの応答を確認しました。IP が付くまでしばらくお待ちください。');
 if(s.dns&&!s.dns.includes(s.ip))return banner(s.dns.length?'名前と IP が不一致':'Mac で名前を解決できません','「IP で開く」を試してください。開ければ、名前解決の問題が考えられます。',true);
 banner(s.dns?'名前と IP が一致':'基板に IP があります','「IP で開く」で Web 画面を確認してください。HTTP の応答は未確認です。');
}
async function resolveName(s){
 if(location.protocol==='file:'){put('dns','ローカルサーバー版で利用可');return}
 if(s.resolving||s.closing)return;
 s.resolving=true;
 try{
  const res=await fetch('/resolve',{cache:'no-store',signal:AbortSignal.timeout(4500)});
  if(!res.ok)throw Error();
  const ips=await res.json();
  if(s!==active||s.closing||s.stale)return;
  if(!Array.isArray(ips)||!ips.every(localIP))throw Error();
  const text=ips.join(', ')||'解決できません';
  if($('dns').textContent!==text)eventLine('名前解決 '+text);
  s.dns=ips;put('dns',text);
 }catch{
  if(s===active&&!s.closing){s.dns=null;put('dns','確認できません')}
 }finally{s.resolving=false;assess(s)}
}
function receive(s,line){
 if(active!==s||s.closing)return;
 const t=line.replace(/\x1b\[[0-9;]*m/g,'').trim();
 let m;
 if((m=t.match(/^@version (\d+\.\d+\.\d+)(?:\+[^ ]+)?$/))){
  put('version',m[1]);
 }else if((m=t.match(/^@CURTAIN (WAIT|BOUND|UNBOUND) [A-Z_]+ (HTTPS|WAIT)$/))){
  s.unbound=m[1]==='UNBOUND';put('binding',({WAIT:'準備中',BOUND:'登録済み',UNBOUND:'未登録'})[m[1]]);
 }else if((m=t.match(/^@URL http:\/\/([0-9.]+)\/$/))){
  if(!localIP(m[1]))return;
  if(s.wifi==='down'){s.wifi=null;put('wifi','再確認中')}
  s.reason='';address(s,m[1]);
 }else if(t==='@WAIT'){address(s,'')}
 else if((m=t.match(/hb t=(\d+)s setup=[a-z_]+ wifi=(up|down) ws=(up|down) /))){
  const seconds=Number(m[1]);
  if(seconds<s.seconds){s.httpFailed=false;s.reason='';address(s,'');eventLine('基板が再起動')}
  s.seconds=seconds;
  put('uptime',Math.floor(seconds/3600)+' 時間 '+Math.floor(seconds%3600/60)+' 分 '+seconds%60+' 秒');
  if(s.wifi!==m[2])eventLine(m[2]==='up'?'Wi-Fi 接続':'Wi-Fi 未接続');
  s.wifi=m[2];
  if(s.wifi==='down')address(s,'');else s.reason='';
  put('wifi',s.wifi==='up'?'接続済み':'未接続');put('muse',m[3]==='up'?'接続済み':'未接続');
 }else if((m=t.match(/station disconnected reason=(\d{1,3}) rssi=(-?\d{1,3})/))){
  const reason=({201:'アクセスポイントが見つかりません',202:'認証失敗',203:'接続の確立に失敗',204:'鍵交換のタイムアウト',200:'ビーコンのタイムアウト'})[m[1]]||'Wi-Fi 切断';
  s.reason=reason+'（理由 '+m[1]+'）';s.wifi='down';address(s,'');
  put('wifi','未接続');put('muse','—');eventLine(s.reason+(+m[2]<0?' '+m[2]+' dBm':''));
 }else if((m=t.match(/join failed: (not_found|unsupported_security|wrong_password|no_ip)\b/))){
  s.reason=({not_found:'アクセスポイントが見つかりません',unsupported_security:'認証方式を確認してください',wrong_password:'基板がパスワードの不一致を報告しました',no_ip:'IP を取得できません。DHCP を確認してください'})[m[1]];
  s.wifi='down';address(s,'');put('wifi','未接続');put('muse','—');eventLine(s.reason);
 }else if(t==='@NET HTTP_FAILED'){s.httpFailed=true;eventLine('HTTP 起動失敗')}
 else return;
 s.last=Date.now();s.stale=false;assess(s);
}
async function poll(s){
 if(s!==active||s.closing||s.sending)return;
 const writer=s.port.writable?.getWriter();
 if(!writer)return;
 s.sending=(async()=>{
  try{await writer.write(new TextEncoder().encode('\n>version\n>curtain.status\n>curtain.url\n'))}
  catch{void end(s,'USB 送信エラー')}
  finally{writer.releaseLock()}
 })();
 await s.sending;s.sending=null;
}
async function listen(s){
 const decoder=new TextDecoder();
 let buffer='';
 try{
  while(!s.closing){
   const {value,done}=await s.reader.read();
   if(done)break;
   buffer+=decoder.decode(value,{stream:true});
   const lines=buffer.split('\n');buffer=lines.pop().slice(-2048);
   for(const line of lines)receive(s,line);
  }
 }catch{}finally{
  s.reader.releaseLock();
  if(!s.closing)void end(s,'USB 接続が切れました');
 }
}
async function end(s,title){
 if(!s||s!==active||s.closing)return;
 s.closing=true;clearInterval(s.timer);$('stop').disabled=$('refresh').disabled=true;
 try{await s.reader?.cancel()}catch{}
 await s.reading;await s.sending;
 try{await s.port?.close()}catch{}
 active=null;$('connect').disabled=false;$('direct').hidden=true;
 banner(title,'表示は最後に取得した情報です。再接続すると履歴をリセットします。',true);
}
$('connect').onclick=async()=>{
 if(active)return;
 const s=active={};
 $('connect').disabled=true;
 try{
  s.port=await navigator.serial.requestPort({filters:[{usbVendorId:0x1a86,usbProductId:0x55d3}]});
  await s.port.open({baudRate:115200,bufferSize:65536});
  s.reader=s.port.readable.getReader();
 }catch(e){
  await end(s,e.name==='NotFoundError'?'接続をキャンセルしました':'USB を開けません。ほかの設定タブを切断してください。');return;
 }
 s.start=Date.now();s.ip='';
 $('events').replaceChildren();put('result','');
 for(const id of fields)put(id,'—');
 $('direct').hidden=true;
 $('stop').disabled=$('refresh').disabled=false;
 banner('USB 接続済み','基板の応答を待っています。');
 s.reading=listen(s);
 let count=0;
 s.timer=setInterval(()=>{
  assess(s);count++;
  if(count%5===0)void poll(s);
  if(count%15===0)void resolveName(s);
 },1000);
 void poll(s);void resolveName(s);
};
$('stop').onclick=()=>end(active,'切断しました');
$('refresh').onclick=()=>{if(active){void poll(active);void resolveName(active)}};
$('copy').onclick=async()=>{
 const rows=fields.map(id=>$(id).closest('dd').previousElementSibling.textContent+' '+$(id).textContent);
 try{
  await navigator.clipboard.writeText(['HW678 USB',$('status').textContent,...rows,...Array.from($('events').children,x=>x.textContent)].join('\n'));
  put('result','コピーしました（IP を含みます）');
 }catch{put('result','コピーできません。画面から選択してください。')}
};
if(!navigator.serial){
 $('connect').disabled=true;
 banner('Web Serial が使えません','Mac の Chrome でこのページを開いてください。',true);
}
