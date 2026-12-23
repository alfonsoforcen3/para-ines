import {timingSafeEqual,createHash} from 'node:crypto';
import worker from '../relay/worker.mjs';
crypto.subtle.timingSafeEqual ||= timingSafeEqual;
export function fixture(){
 const store=new Map(), tasks=[];
 const bucket={
   async put(k,data,{customMetadata={},onlyIf}={}){
     const old=store.get(k);
     if((old && onlyIf?.etagDoesNotMatch==='*') || (onlyIf?.etagMatches && old?.etag!==onlyIf.etagMatches)) return null;
     const body=Buffer.from(data);
     const item={body,customMetadata,etag:createHash('md5').update(body).digest('hex'),size:body.length,
       json:async()=>JSON.parse(body),arrayBuffer:async()=>Uint8Array.from(body).buffer};
     store.set(k,item);
     return item;
   },
   async head(k){return store.get(k)},async get(k){return store.get(k)},async delete(k){store.delete(k)}
 };
 async function call(path,method='GET',body,headers={},role='sender'){
   const auth=role==='sender'?{Cookie:'__Host-para-ines=owner'}:role==='board'?{Authorization:'Bearer device'}:{};
   const type=typeof body==='string'?'text/plain':'application/octet-stream';
   const r=await worker.fetch(new Request('https://example.org/api/'+path,{method,body,headers:{'content-type':type,...auth,...Object.fromEntries(new Headers(headers))}}),
     {SENDER_TOKEN:'owner',DEVICE_TOKEN:'device',FRAMES:bucket},{waitUntil:t=>tasks.push(t)});
   await Promise.all(tasks.splice(0));
   return r;
 }
 const board=(path,method,body,h)=>call(path,method,body,h,'board');
 return {call,board,store};
}
