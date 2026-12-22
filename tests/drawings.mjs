import assert from 'node:assert/strict';
import { timingSafeEqual } from 'node:crypto';
import { readFileSync } from 'node:fs';
import worker from '../relay/worker.mjs';
crypto.subtle.timingSafeEqual = timingSafeEqual;
const objects = new Map();
const env = {DEVICE_TOKEN:'device', SENDER_TOKEN:'sender', FRAMES:{
  get:k=>objects.get(k), head:k=>objects.get(k),
  put(k,body,{onlyIf,customMetadata}={}) {
    if (onlyIf?.etagDoesNotMatch && objects.has(k)) return null;
    if (onlyIf?.etagMatches && onlyIf.etagMatches !== objects.get(k)?.etag) return null;
    const value = {body, customMetadata, etag:crypto.randomUUID(), arrayBuffer:async()=>body.slice().buffer};
    objects.set(k,value);
    return value;
  }
}};
const call = (path, method, body, sender, more={}) => worker.fetch(new Request('https://localhost/api/'+path,{
  method, body, headers:{'Content-Type':'application/octet-stream',
    ...(sender ? {Cookie:'__Host-para-ines=sender'} : {Authorization:'Bearer device'}), ...more}
}),env);
const status = async()=> (await call('status','GET',null,true)).json();
const frame = new Uint8Array(153606);
frame[153601]=1;
const first = (await (await call('frame','PUT',frame,true)).json()).etag;
const bytes = new Uint8Array(7688);
const post = data => call('drawing','POST',data,false);
assert.equal((await post(bytes)).status,400);
bytes[8]=128; bytes[7687]=1;
assert.equal((await post(bytes.slice(1))).status,400);
assert.equal((await call('drawing','POST',bytes,true)).status,401);
assert.equal((await post(bytes)).status,204);
assert.equal((await post(bytes)).status,204);
const a = (await status()).drawing;
assert.equal(objects.size,3);
bytes[0]=1;
assert.equal((await post(bytes)).status,204);
const b = (await status()).drawing;
assert.notEqual(a,b);
assert.equal((await call('drawings?id='+a,'GET',null,false)).status,401);
const read = id=>call('drawings?id='+id,'GET',null,true);
assert.equal((await read(b)).headers.get('X-Previous'),a);
const raw = new Uint8Array(await (await read(a)).arrayBuffer());
assert.deepEqual(raw,bytes.slice(8));
const script=readFileSync(new URL('../web/drawings.js',import.meta.url),'utf8');
const decode=Function(script.split('const drawingInbox')[0]+';return decodeDrawing;')();
const pixels=decode(raw,{data:new Uint8Array(320*192*4)}).data;
assert.equal(pixels[0],33);
assert.equal(pixels[4],255);
assert.equal(pixels.at(-4),33);
assert.equal((await status()).latest,first);
const renew=()=>call('renew','PUT','1',true,{'If-Match':first});
assert.equal((await renew()).status,201);
assert.equal((await renew()).status,409);
const fresh=await status();
assert.match(fresh.latest,/^"amber-/);
assert.equal(fresh.surprise,true);
assert.equal(fresh.opened,false);
assert.equal(fresh.hearted,false);
assert.equal(fresh.drawing,b);
assert.deepEqual(new Uint8Array(await (await call('frame','GET',null,false)).arrayBuffer()),frame);
console.log('Drawing validation, access, retries, history, rendering and byte-exact unread renewal passed');
