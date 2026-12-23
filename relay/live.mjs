import {pendingGesture} from './controls.mjs';
import {buildPushPayload} from '@block65/webcrypto-web-push';

const key = 'support/current';
const headers = {'Cache-Control':'private, no-store'};
const empty = status => new Response(null,{status,headers});
const json = value => Response.json(value,{headers});
const save = (bucket,old,data,customMetadata) => bucket.put(key,data,{
  customMetadata,onlyIf:old ? {etagMatches:old.etag} : {etagDoesNotMatch:'*'}
});
export async function offer(bucket) {
  const item = await bucket.head(key);
  const m = item?.customMetadata;
  if (!m?.id) return '';
  if (Number(m.until) > Date.now()) return m.id;
  await save(bucket,item,'',{});
  return '';
}
export async function screen(request,bucket,readBody) {
  const old = await (request.method === 'GET' ? bucket.get(key) : bucket.head(key));
  const m = old?.customMetadata;
  const id = request.headers.get('X-Share');
  if (request.method === 'PUT' && !id) {
    const session = {id:crypto.randomUUID(),until:String(Date.now()+300000),state:'waiting'};
    return await save(bucket,old,'',session) ? json(session) : empty(409);
  }
  if (!id || id !== m?.id || Number(m.until) <= Date.now()) return empty(409);
  if (request.method === 'GET') return new Response(old.body,{headers:{...headers,
    'Content-Type':'application/octet-stream','X-Screen':m.state,'X-Time':m.time || '0',
    'X-View':m.view || '', 'X-Ack':m.ack || '', 'X-Result':m.result || ''}});
  const state = request.method === 'PUT' ? 'stopped' : request.headers.get('X-Screen');
  if (state === 'stopped') return empty(await save(bucket,old,'',{}) ? 204 : 409);
  if (!['off','home','envelope','message','grid','photo','greeting'].includes(state)) return empty(400);
  // Legacy RGB332 and native little-endian RGB565. Only commit complete frames.
  const data = await readBody(request,320*240*2);
  if (state === 'off' ? data?.length !== 1 : ![19200,153600].includes(data?.length)) return empty(400);
  if (request.headers.has('Content-Length') && Number(request.headers.get('Content-Length')) !== data.length) return empty(400);
  const view=request.headers.get('X-View')||'';
  const ack=request.headers.get('X-Ack')||'';
  const result=request.headers.get('X-Result')||'';
  if((view && !/^[0-9]{1,10}$/.test(view)) || (ack && !/^[a-f0-9]{8}$/.test(ack)) ||
     !['','applied','local'].includes(result))return empty(400);
  const next={...m,time:String(Date.now()),state,view,ack,result};
  if(!await save(bucket,old,data,next)) return empty(409);
  return new Response(null,{status:204,headers:{...headers,...await pendingGesture(bucket,next)}});
}

const base64 = bytes => btoa(String.fromCharCode(...bytes)).replaceAll('+','-').replaceAll('/','_').replace(/=+$/,'');
async function keys(bucket) {
  const name = 'private/push-key';
  const old = await bucket.get(name);
  if (old) return old.json();
  const pair = await crypto.subtle.generateKey({name:'ECDSA',namedCurve:'P-256'},true,['sign','verify']);
  const value = {publicKey:base64(new Uint8Array(await crypto.subtle.exportKey('raw',pair.publicKey))),
    privateKey:(await crypto.subtle.exportKey('jwk',pair.privateKey)).d};
  if (await bucket.put(name,JSON.stringify(value),{onlyIf:{etagDoesNotMatch:'*'}})) return value;
  return (await bucket.get(name)).json();
}
async function send(bucket,sub,subject,event) {
  const payload = await buildPushPayload({data:JSON.stringify(event),options:{ttl:3600}},sub,
    {...await keys(bucket),subject});
  return (await fetch(sub.endpoint,{...payload,redirect:'error'})).status;
}
async function modify(bucket,name,change) {
  for(let i=0;i<4;i++) {
    const obj=await bucket.get(name);
    const items=change(obj ? await obj.json() : []);
    if(await bucket.put(name,JSON.stringify(items),{onlyIf:obj ? {etagMatches:obj.etag} : {etagDoesNotMatch:'*'}})) return true;
  }
  return false;
}
const subscriptions='private/subscriptions';
export async function push(request,bucket,readBody) {
  if(request.method==='GET') return json({key:(await keys(bucket)).publicKey});
  const data=await readBody(request,4096);
  let sub,url;
  try {
    sub=JSON.parse(new TextDecoder().decode(data));
    url=new URL(sub.endpoint);
  } catch {return empty(400)}
  if(url.protocol!=='https:' || url.port || url.username || url.password ||
     !/^(?:[a-z0-9-]+\.)*push\.apple\.com$|^(?:fcm\.googleapis\.com|updates\.push\.services\.mozilla\.com)$/.test(url.hostname)
     || !/^[\w-]{87}$/.test(sub.keys?.p256dh) || !/^[\w-]{22}$/.test(sub.keys?.auth)) return empty(400);
  const remove=request.headers.has('X-Remove');
  if(!remove) {
    try {
      const status=await send(bucket,sub,new URL(request.url).origin,{kind:'test'});
      if(status<200 || status>=300) return empty(502);
    } catch {return empty(502)}
  }
  return empty(await modify(bucket,subscriptions,items=>{
    const rest=items.filter(s=>s.endpoint!==sub.endpoint);
    return remove ? rest : [sub,...rest].slice(0,10);
  }) ? 204 : 503);
}
export async function activity(bucket) {
  return json(await (await bucket.get('activity'))?.json() || []);
}
export async function notify(bucket,subject,kind,id) {
  const event={kind,id,time:Date.now()};
  await modify(bucket,'activity',items=>[event,...items].slice(0,60));
  const subs=await (await bucket.get(subscriptions))?.json() || [];
  await Promise.allSettled(subs.map(async sub=>{
    const status=await send(bucket,sub,subject,event);
    if(status===410 || status===404) await modify(bucket,subscriptions,items=>items.filter(s=>s.endpoint!==sub.endpoint));
  }));
}
