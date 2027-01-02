import {readGadgetVersion} from './version-read.js';
import {isSdkToken,sendSdkToken} from './sdk-token.js';
const el=id=>document.getElementById(id);
const secret=el('secret'),check=el('check'),send=el('send');
const say=(id,t)=>el(id).textContent=t;
const version='1.4.4+ge09d853c.dirty';
let selected;
function reset(){
 selected=null;secret.value='';secret.disabled=send.disabled=true;
}
window.addEventListener('pagehide',reset);
if(!navigator.serial){
 check.disabled=true;say('status','MacのChromeを使用してください。');
}else navigator.serial.addEventListener('disconnect',e=>{
 if(e.target===selected){reset();say('status','USBが切断されました。再確認してください。')}
});
check.onclick=async()=>{
 reset();check.disabled=true;say('result','');
 try{
  const p=await navigator.serial.requestPort({filters:[{usbVendorId:6790,usbProductId:21971}]});
  const info=p.getInfo();
  if(info.usbVendorId!==6790||info.usbProductId!==21971)throw Error();
  say('status','統合版を確認中…');
  const found=await readGadgetVersion(p);
  if(found?.version!==version){say('status','統合版1.4.4を確認できませんでした。トークンは送信できません。');return}
  selected=p;secret.disabled=false;say('status','HW678　'+version+'　確認済み');
 }catch{say('status','USBを使用できません。ほかのタブで切断してからお試しください。')}
 finally{check.disabled=false}
};
secret.oninput=()=>{send.disabled=!selected||!isSdkToken(secret.value.trim())};
send.onclick=async()=>{
 if(!selected||!isSdkToken(secret.value.trim()))return;
 const p=selected;
 let value=secret.value.trim();reset();check.disabled=true;
 say('result','確認した基板に送信中…');
 try{
  await sendSdkToken(p,value);
  say('result','保存できました。再起動後にMuseアプリでペアリングしてください。');
 }catch{say('result','保存成功を確認できませんでした。USB接続とトークンを確認してください。')}
 finally{value='';check.disabled=false}
};
