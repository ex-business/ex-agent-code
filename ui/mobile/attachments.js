'use strict';
import {t} from './appearance.js';
let activeDownloads=0;
// 附件只下载为文件，不在共享页面执行HTML、SVG、脚本或PDF。
export function attachmentDownload(article,message,attachment,api){
 const card=document.createElement('figure');card.className='shared-image';
 const label=document.createElement('figcaption');label.textContent=attachment.name||t('文件附件');
 const button=document.createElement('button');button.className='quiet';button.textContent=t('下载附件');
 const hint=document.createElement('small');card.append(label,button,hint);article.append(card);
 button.onclick=async()=>{
  if(activeDownloads>=2){hint.textContent=t('同时最多下载两个附件，请稍后重试');return;}
  activeDownloads++;button.disabled=true;const revision=article.dataset.revision;
  try{
   let offset=0,version='',total=-1;const chunks=[],deadline=Date.now()+60000;
   while(total<0||offset<total){
    if(Date.now()>deadline)throw new Error(t('附件读取超时，请重试'));
    const r=(await api('attachment',{message:message.id,revision:message.revision,index:attachment.index,offset,...(version?{version}:{})})).result;
    if(!article.isConnected||article.dataset.revision!==revision)return;
    if(r.state===0){await new Promise(resolve=>setTimeout(resolve,100));continue;}
    if(r.state!==1||r.message!==message.id||r.index!==attachment.index||r.offset!==offset||!Number.isInteger(r.total)||r.total<0||r.total>20*1024*1024||typeof r.version!=='string'||(version&&r.version!==version)||(total>=0&&total!==r.total)||typeof r.data!=='string'||r.data.length>175000)throw new Error(t('附件分段校验失败'));
    const bytes=Uint8Array.from(atob(r.data),c=>c.charCodeAt(0));total=r.total;version=r.version;
    if((!bytes.length&&total>offset)||offset+bytes.length>total||(r.next!==null&&r.next!==offset+bytes.length)||(r.next===null&&offset+bytes.length!==total))throw new Error(t('附件分段校验失败'));
    chunks.push(bytes);offset+=bytes.length;hint.textContent=offset+' / '+total;
   }
   const blob=new Blob(chunks,{type:'application/octet-stream'});
   const digest=Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',await blob.arrayBuffer())),x=>x.toString(16).padStart(2,'0')).join('');
   if(digest!==version)throw new Error(t('附件完整性校验失败'));
   if(!article.isConnected||article.dataset.revision!==revision)return;
   const url=URL.createObjectURL(blob),a=document.createElement('a');a.href=url;a.download=attachment.name||'attachment';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
  }catch(e){hint.textContent=e.message;}finally{activeDownloads--;button.disabled=false;}
 };
}
export function setupUpload(api,canUpload,device,status,refresh){
 const input=document.getElementById('attachment-file'),button=document.getElementById('attachment-upload');let busy=false;
 button.onclick=()=>{if(canUpload()&&!busy)input.click();};
 input.onchange=async()=>{
  const file=input.files[0];if(!file||busy||!canUpload())return;
  busy=true;button.disabled=true;const owner=device(),storageKey='exSharedUpload:'+owner;
  const checkOwner=()=>{if(owner!==device()||!canUpload())throw new Error(t('上传权限已变化'));};
  try{
   if(file.size>20*1024*1024)throw new Error(t('每个附件最多20MiB'));
   const digest=Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',await file.arrayBuffer())),x=>x.toString(16).padStart(2,'0')).join('');
   checkOwner();
   let saved;try{saved=JSON.parse(localStorage.getItem(storageKey));}catch{}
   const meta=saved&&saved.digest===digest&&saved.name===file.name&&saved.size===file.size?saved:{id:crypto.randomUUID(),name:file.name,size:file.size,digest};
   localStorage.setItem(storageKey,JSON.stringify(meta));
   let r=(await api('upload/begin',meta)).result,offset=r.offset;
   if(!Number.isInteger(offset)||offset<0||offset>file.size)throw new Error(t('上传位置无效'));
   while(offset<file.size){
    if(owner!==device()||!canUpload())throw new Error(t('上传权限已变化'));
    const bytes=new Uint8Array(await file.slice(offset,offset+32768).arrayBuffer());
    checkOwner();
    const data=btoa(String.fromCharCode(...bytes));
    r=(await api('upload/chunk',{id:meta.id,offset,data})).result;
    if(r.offset!==offset+bytes.length)throw new Error(t('上传位置无效'));
    offset=r.offset;status(t('正在上传附件')+' '+Math.round(offset/Math.max(1,file.size)*100)+'%');
   }
   const deadline=Date.now()+60000;
   do{
    if(owner!==device()||!canUpload())throw new Error(t('上传权限已变化'));
    r=(await api('upload/finish',{id:meta.id})).result;
    if(r.state===2)break;
    if(r.state!==1||Date.now()>deadline)throw new Error(t('附件发布未完成，请重新选择同一文件重试'));
    await new Promise(resolve=>setTimeout(resolve,150));
   }while(true);
   localStorage.removeItem(storageKey);status(t('附件已共享，未启动模型'));await refresh();
  }catch(e){status(e.message);}finally{busy=false;input.value='';button.disabled=!canUpload();}
 };
 return ()=>{button.disabled=busy||!canUpload();};
}
