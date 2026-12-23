import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixture} from './fixture.mjs';
import {readFileSync} from 'node:fs';
const json={'Content-Type':'application/json'};
const code=async (result,n=204)=>assert.equal((await result).status,n);
for(const path of ['activity','view','status','drawings','push','gallery-editor','presets'])test('Only sender reads '+path,async()=>{
 const {board,call}=fixture();
 await code(board(path),401); await code(call(path,'GET',undefined,{},''),401);
});
for(const path of ['screen','drawing','opened','heart','displayed','device'])test('Only board posts '+path,async()=>code(fixture().call(path,'POST'),401));
for(const mode of ['amber','red','green','blink','auto','off','invalid'])test('Lamp '+mode,async()=>{
 const {call,board}=fixture();
 await code(call('light','PUT',mode),mode==='invalid'?400:200);
 assert.equal((await board('frame')).headers.get('X-Light-Mode'),mode==='invalid'?'auto':mode);
});
for(const zone of ['auto','Europe/Madrid','Asia/Dubai','Atlantic/Canary'])test('Clock '+zone,async()=>{
 const {call,board}=fixture();
 await code(call('timezone','PUT',zone),200);
 const r=await board('frame','GET',undefined,{'X-Device-Timezone':'Europe/Madrid'});
 assert.equal(r.headers.get('X-Timezone'),zone==='auto'?'Europe/Madrid':zone);
 assert.ok(r.headers.has('X-Timezone-Rule'));
});
for(const [name,flag,extra,valid] of [['note',0,0,true],['sealed',1,0,true],['important bedtime',19,0,true],['title',9,26400,true],['slides',1,235200,true],['gif',5,38400,true],['invalid GIF',4,0,false],['title without envelope',8,26400,false],['truncated',0,-1,false],['unknown flag',64,0,false]]){
 test(name,async()=>{
 const {call,board}=fixture(),data=Buffer.alloc(153606+extra);
 data[153601]=flag;
 const r=await call('frame','PUT',data);
 await code(r,valid?201:400);
 if(!valid)return;
 const {etag}=await r.json();
 assert.deepEqual(Buffer.from(await (await board('frame')).arrayBuffer()),data);
 await code(board('frame','GET',undefined,{'If-None-Match':etag}),304);
 for(const key of ['displayed','opened','heart']){
   const receipt=()=>board(key,'POST',JSON.stringify({etag}),json);
   const status=key==='opened' && !(flag&1)?409:204;
   await code(receipt(),status); await code(receipt(),status);
 }
 const status=await (await call('status')).json();
 assert.equal(status.displayed,etag);assert.equal(status.hearted,true);assert.equal(status.opened,!!(flag&1));
 assert.equal((await (await call('activity')).json()).length,flag&1?2:1);
 await code(call('frame','PUT',data),201);
 await code(board('heart','POST',JSON.stringify({etag}),json),409);
 assert.equal((await (await call('status')).json()).hearted,false);
 });
}
test('Sketch history, retry, previous link and empty drawing',async()=>{
 const {call,board}=fixture();
 const post=n=>board('drawing','POST',Buffer.alloc(7688,n));
 await code(post(0),400);
 for(const n of [1,2,2,1])await code(post(n));
 const id=(await (await call('status')).json()).drawing;
 assert.equal(id,'02'.repeat(8));
 const latest=await call('drawings?id='+id);
 assert.equal(latest.headers.get('X-Previous'),'01'.repeat(8));
 assert.equal((await latest.arrayBuffer()).byteLength,7680);
 assert.equal((await (await call('activity')).json()).length,2);
 await code(call('drawings?id=bad'),400);
});
test('Sharing request, stale id, size, screen off, end and late upload',async()=>{
 const {call,board}=fixture();
 const {id}=await (await call('view','PUT')).json();
 const headers={'X-Share':id,'X-Screen':'home'};
 const upload=data=>board('screen','POST',data,headers);
 assert.equal((await board('frame')).headers.get('X-Share'),id);
 await code(call('view'),409);
 await code(upload(Buffer.alloc(20)),400);
 for(const state of ['drawing','wifi','home','photo','message','envelope','grid','greeting','off']){
   headers['X-Screen']=state;
   const bytes=Buffer.alloc(state==='off'?1:19200,123);
   if(['drawing','wifi'].includes(state)){await code(upload(bytes),400);continue}
   await code(upload(bytes));
   const r=await call('view','GET',undefined,headers);
   assert.equal(r.headers.get('X-Screen'),state);
   assert.deepEqual(Buffer.from(await r.arrayBuffer()),bytes);
 }
 await code(call('view','PUT',undefined,headers));
 await code(upload(Buffer.alloc(1)),409);
});
test('Board cancel and timeout',async()=>{
 const {call,board,store}=fixture();
 const start=async()=>({'X-Share':(await (await call('view','PUT')).json()).id});
 const h=await start();
 await code(board('screen','POST','0',{...h,'X-Screen':'stopped'}));
 await code(call('view','GET',undefined,h),409);
 const next=await start();
 store.get('support/current').customMetadata.until='1';
 await code(call('view','GET',undefined,next),409);
 assert.equal((await board('frame')).headers.get('X-Share'),'');
});
test('Presets preserve accents, deduplicate and reject blanks',async()=>{
 const {call}=fixture();
 for(const phrase of ['Inés 😋','Inés 😋',' ']) await code(call('presets','POST',JSON.stringify({phrase}),json),phrase.trim()?200:400);
 assert.deepEqual(await (await call('presets')).json(),['Inés 😋']);
});
test('Reunion set and clear',async()=>{
 const {call,board}=fixture();
 for(const value of [{date:'2027-01-27T12:00',epoch:1801047600},{date:'',epoch:0}]){
 await code(call('reunion','PUT',JSON.stringify(value),json),200);
 assert.equal((await board('frame')).headers.get('X-Reunion-At'),String(value.epoch));
 }
});
test('Encrypted profile queue acknowledges once',async()=>{
 const {call,board,store}=fixture();
 const data='first\nsecond\nabcdefgh';
 const r=await call('networks','PUT',Buffer.from(data));
 const {revision}=await r.json();
 assert.ok(!store.get('network/pending').body.includes(data));
 const report=rev=>board('device','POST',JSON.stringify({transport:'wifi',version:'para-ines/2026-12-22.8',error:''}),{...json,'X-Network-Revision':rev});
 assert.equal(await (await report('none')).text(),revision+'\n'+data);
 await code(report(revision));await code(report('none'));
});
test('Gallery rejects damaged uploads, supports empty gallery',async()=>{
 const {call}=fixture();
 await code(call('gallery','PUT',Buffer.alloc(30)),400);
 const body=Buffer.alloc(24);
 body.writeUInt32LE(0x50494731);body.writeUInt16LE(1,6);
 await code(call('gallery','PUT',body,{'X-Gallery-Base':'new'}),201);
});
test('Push subscription, encrypted test alert, real event and unsubscribe',async t=>{
 const {call,board}=fixture();
 const key=await (await call('push')).json();
 assert.deepEqual(Object.keys(key),['key']);
 assert.equal(key.key.length,87);
 const pair=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},true,['deriveBits']);
 const p256dh=Buffer.from(await crypto.subtle.exportKey('raw',pair.publicKey)).toString('base64url');
 const sub={endpoint:'https://web.push.apple.com/test',keys:{auth:Buffer.alloc(16,1).toString('base64url'),p256dh}};
 const mock=t.mock.method(globalThis,'fetch',async()=>new Response(null,{status:201}));
 await code(call('push','PUT',JSON.stringify({...sub,endpoint:'https://example.org/'})),400);
 await code(call('push','PUT',JSON.stringify(sub)));
 await code(board('drawing','POST',Buffer.alloc(7688,1)));
 assert.equal(mock.mock.callCount(),2);
 assert.equal(mock.mock.calls[0].arguments[1].body.byteLength,4096);
 await code(call('push','PUT',JSON.stringify(sub),{'X-Remove':'1'}));
 await code(board('drawing','POST',Buffer.alloc(7688,2)));
 assert.equal(mock.mock.callCount(),2);
});
test('OTA rejects malformed binary',async()=>code(fixture().call('firmware','PUT',Buffer.alloc(65536)),400));
if(process.env.IMAGE)test('Release image accepted, download intact, conditional check and corruption rejected',async()=>{
 const {call,board}=fixture();
 const data=readFileSync(process.env.IMAGE);
 await code(call('firmware','PUT',data),201);
 const r=await board('firmware');
 assert.deepEqual(Buffer.from(await r.arrayBuffer()),data);
 await code(board('firmware','GET',undefined,{'If-None-Match':r.headers.get('ETag')}),304);
 data[500]^=1;
 await code(call('firmware','PUT',data),400);
});

test('Native panel bytes survive relay and a partial upload cannot replace them',async()=>{
 const {call,board}=fixture();
 const {id}=await (await call('view','PUT')).json();
 const headers={'X-Share':id,'X-Screen':'envelope'};
 const panel=Buffer.alloc(153600,0x5a);
 await code(board('screen','POST',panel,headers));
 for(const n of [1,153599,153601,19200]){
   await code(board('screen','POST',Buffer.alloc(n),{...headers,'Content-Length':'153600'}),400);
 }
 const r=await call('view','GET',undefined,headers);
 assert.deepEqual(Buffer.from(await r.arrayBuffer()),panel);
});
test('History holds newest 25, includes existing frame, and never overwrites latest or receipts',async()=>{
 const {call,board,store}=fixture();
 const data=Buffer.alloc(153606);
 data[153601]=1;
 let etag;
 for(let i=1;i<=27;i++){
   data[1]=i;
   etag=(await (await call('frame','PUT',data)).json()).etag;
 }
 assert.equal([...store.keys()].filter(k=>k.startsWith('messages/')).length,24);
 const get=i=>board('history','GET',undefined,{'If-Match':etag,'X-Message':String(i)});
 await code(call('history'),401);
 await code(board('history','GET',undefined,{'If-Match':'old','X-Message':'1'}),409);
 await code(get(25),404);
 for(const i of [1,2,24,1]){
   const r=await get(i);
   assert.equal((await r.bytes())[1],27-i);
 }
 const r=await board('frame','GET',undefined,{'If-None-Match':etag});
 assert.equal(r.status,304);assert.equal(r.headers.get('X-History'),'24');
 const status=await (await call('status')).json();
 assert.equal(status.messageCount,25);assert.equal(status.latest,etag);
 assert.equal(status.opened,false);assert.equal(status.hearted,false);
});
test('Historical albums survive full download and fit first photo on low flash',async()=>{
 const {call,board}=fixture();
 const album=Buffer.alloc(153606+117600);album[150]=100;
 await code(call('frame','PUT',album),201);
 const {etag}=await (await call('frame','PUT',Buffer.alloc(153601))).json();
 const load=space=>board('history','GET',undefined,{'X-Space':String(space),'X-Message':'1','If-Match':etag});
 assert.deepEqual(Buffer.from(await (await load(400000)).arrayBuffer()),album);
 assert.deepEqual(Buffer.from(await (await load(160000)).arrayBuffer()),album.subarray(0,153601));
 await code(load(1024),413);
});
test('Remote control is sender-only, session- and view-bound, and acknowledged once',async()=>{
 const {call,board,store}=fixture();
 const {id}=await(await call('view','PUT')).json();
 const h={'X-Share':id};
 const post=(view,extra={})=>board('screen','POST',Buffer.alloc(153600),{...h,'X-View':view,'X-Screen':'home',...extra});
 const tap=(view,x=180)=>call('gesture','PUT',JSON.stringify({x,y:100,toX:20,toY:105,view}),h);
 await code(board('gesture','PUT','{}',h),401);
 await code(tap('1'),409);
 await code(post('1'));
 await code(tap('0'),409);await code(tap('1',320),400);
 await code(tap('1'),202);await code(tap('1'),409);
 assert.equal((await post('2')).headers.get('X-Gesture'),null);
 store.get('support/gesture').customMetadata.until='1';
 const {id:ack}=await (await tap('2')).json();
 assert.equal((await post('2')).headers.get('X-Gesture'),ack+',180,100,20,105');
 const result=await post('3',{'X-Ack':ack,'X-Result':'applied'});
 assert.equal(result.headers.get('X-Gesture'),null);
 const read=await call('view','GET',undefined,h);
 assert.equal(read.headers.get('X-Ack'),ack);
 await code(call('view','PUT',undefined,h));
 await code(tap('3'),409);
});
