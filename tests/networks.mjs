import assert from 'node:assert/strict';
import { timingSafeEqual } from 'node:crypto';
import worker from '../relay/worker.mjs';
crypto.subtle.timingSafeEqual = timingSafeEqual;
const objects = new Map();
const env = {DEVICE_TOKEN:'device', SENDER_TOKEN:'sender', FRAMES:{
  get: k => objects.get(k),
  delete: k => objects.delete(k),
  put(k, bytes, opts = {}) {
    if (opts.onlyIf && objects.has(k)) return null;
    const value = {customMetadata:opts.customMetadata, arrayBuffer:()=>bytes.buffer};
    objects.set(k, value);
    return value;
  }
}};
const send = (payload, cookie = 'sender') => worker.fetch(new Request('https://localhost/api/networks', {
  method:'PUT', body:payload, headers:{Cookie:'__Host-para-ines=' + cookie, 'Content-Type':'application/octet-stream'}
}), env);
const report = (rev, token = 'device') => worker.fetch(new Request('https://localhost/api/device', {
  method:'POST', body:JSON.stringify({version:'para-ines/2026-12-22.5', transport:'wifi', error:''}),
  headers:{Authorization:'Bearer ' + token, 'Content-Type':'application/json', ...(rev ? {'X-Network-Revision':rev} : {})}
}), env);
const pair = 'example-1\nexample-2\ntest-password';
assert.equal((await send(pair, 'wrong')).status, 401);
assert.equal((await send('bad')).status, 400);
const {revision} = await (await send(pair)).json();
assert.match(revision, /^[a-f0-9]{32}$/);
assert.equal((await send(pair)).status, 409);
assert.equal(Buffer.from(objects.get('network/pending').arrayBuffer()).includes('test-password'), false);
assert.equal((await report('none','wrong')).status, 401);
assert.equal((await report()).status, 204);
for (let i=0; i<2; i++) {
  const r = await report('none');
  assert.equal(Number(r.headers.get('Content-Length')), 33 + pair.length);
  assert.equal(await r.text(), revision + '\n' + pair);
}
assert.equal((await report(revision)).status, 204);
assert.equal(objects.has('network/pending'), false);
assert.equal((await report('none')).status, 204);
await send(pair);
objects.get('network/pending').customMetadata.expires = '0';
assert.equal((await report('none')).status, 204);
assert.equal(objects.has('network/pending'), false);
console.log('Network delivery, retry, receipt, access, encryption and expiry passed');
