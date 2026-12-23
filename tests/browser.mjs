import {webkit} from 'playwright';
import {createServer} from 'node:http';
import assert from 'node:assert/strict';
import {fixture} from './fixture.mjs';
import bundle from '../sites/dist/server/index.js';
const {board,call,store}=fixture();
const server=createServer(async(req,res)=>{
  try {
    const path=req.url;
    const bytes=[];
    for await(const chunk of req)bytes.push(chunk);
    const response=path.startsWith('/api/')?
      await call(path.slice(5),req.method,bytes.length?Buffer.concat(bytes):undefined,req.headers):
      await bundle.fetch(new Request('http://localhost'+path),{});
    if(response.status>=400)console.log(path,response.status);res.writeHead(response.status,Object.fromEntries(response.headers));
    res.end(Buffer.from(await response.arrayBuffer()));
  } catch(e){console.error(e);res.writeHead(500);res.end()}
});
await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));
const browser=await webkit.launch({executablePath:process.env.WEBKIT});
try{
 for(const n of [1,2])await board('drawing','POST',Buffer.alloc(7688,n));
 const page=await browser.newPage({viewport:{width:390,height:844},isMobile:true,hasTouch:true});
 page.setDefaultTimeout(6000);
 const errors=[];
 page.on('pageerror',e=>{errors.push(e.message);console.log(e.message)});
 await page.goto('http://127.0.0.1:'+server.address().port);
 await page.waitForSelector('#drawing-latest');
 assert.ok(await page.isChecked('#surprise'));
 assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
 await page.click('#drawing-latest');
 await page.waitForSelector('#drawing-paper');
 assert.match(await page.getAttribute('#save-ink','download'),/020202/);
 await page.click('#drawing-older');
 await page.waitForSelector('#newer');
 assert.match(await page.getAttribute('#save-ink','download'),/010101/);
 await page.click('#newer');
 await page.waitForSelector('#newer',{state:'hidden'});
 await page.click('#drawing-panel summary');
 await page.waitForSelector('#activity button');
 console.log('Mobile inbox, history, download and activity passed');
 assert.equal(await page.textContent('#watch'),'View live screen');
 await page.click('#watch');
 await page.waitForFunction(()=>document.querySelector('#screen-info').textContent.includes('Connecting to Clawdy'));
 const id=(await board('frame')).headers.get('X-Share');
 assert.ok(id);
 await board('screen','POST',Buffer.alloc(19200,224),{'X-Screen':'home','X-Share':id});
 await page.waitForSelector('#mirror');
 assert.deepEqual(await page.evaluate(()=>[...document.querySelector('#mirror').getContext('2d').getImageData(0,0,1,1).data]),[255,0,0,255]);
 // Thin strokes on odd rows and columns used to disappear entirely.
 const panel=Buffer.alloc(320*240*2);
 for(let x=0;x<320;x++)panel.writeUInt16LE(0x07e0,2*(320*17+x));
 for(let y=0;y<240;y++)panel.writeUInt16LE(0x001f,2*(320*y+31));
 panel.writeUInt16LE(0xf800,panel.length-2);
 await board('screen','POST',panel,{'X-Screen':'envelope','X-Share':id,'X-View':'13'});
 await page.waitForFunction(()=>document.querySelector('#screen-info').textContent.includes('320 × 240'));
 assert.ok(await page.evaluate(()=>{
   const rgba=document.querySelector('#mirror').getContext('2d').getImageData(0,0,320,240).data;
   for(let y=0;y<240;y++)for(let x=0;x<320;x++){
     const i=4*(320*y+x);
     if(rgba[i]!==((x===319 && y===239)?255:0) ||
        rgba[i+1]!==((y===17 && x!==31)?255:0) ||
        rgba[i+2]!==((x===31)?255:0) || rgba[i+3]!==255)return false;
   }
   return true;
 }));
 await page.check('#control');
 await page.locator('#mirror').scrollIntoViewIfNeeded();
 const rect=await page.locator('#mirror').boundingBox();
 const gesture=page.waitForResponse(r=>r.url().endsWith('/api/gesture'));
 await page.mouse.move(rect.x+rect.width*.82,rect.y+rect.height/2);
 await page.mouse.down();
 await page.mouse.move(rect.x+rect.width*.25,rect.y+rect.height/2);
 await page.mouse.up();
 assert.equal((await gesture).status(),202);
 const packet=await board('screen','POST',panel,{'X-Screen':'envelope','X-Share':id,'X-View':'13'});
 const [ack,x,y,u,v]=packet.headers.get('X-Gesture').split(',');
 assert.ok(Math.abs(x-262)<=2 && Math.abs(y-120)<=2 && Math.abs(u-80)<=2 && Math.abs(v-120)<=2);
 await board('screen','POST',panel,{'X-Screen':'message','X-Share':id,'X-View':'14','X-Ack':ack,'X-Result':'applied'});
 await page.waitForFunction(()=>document.querySelector('#control-note').textContent.includes('Gesture received'));
 await page.click('#watch');
 await page.waitForSelector('#mirror',{state:'hidden'});
 console.log('Share, render real pixel format and close passed');
 await page.fill('#note','Buenos días Inés 😋☀️');
 await page.fill('#envelope-title','Para Inés');
 await page.check('#important');
 await page.check('#chime');
 await page.click('#send');
 await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('Message sent'));
 const frame=store.get('current.bin').body;
 assert.equal(frame[0],1);
 assert.equal(frame[153601]&25,25);
 await page.selectOption('#light-mode','green');
 await page.click('#save-light');
 await page.waitForFunction(()=>document.querySelector('#save-light').disabled);
 assert.equal((await board('frame')).headers.get('X-Light-Mode'),'green');
 console.log('Note, title, priority, chime and LED passed');
 const pictures=['web/stickers/1f496.png','web/stickers/1f33b.png'];
 await page.setInputFiles('#sticker-file',pictures[0]);
 await page.waitForSelector('#sticker-selection');
 await page.setInputFiles('#photo',pictures);
 await page.waitForSelector('#next-photo');
 await page.click('#next-photo');
 await page.fill('#captions input >> nth=1','Mi sol');
 const submit=async()=>{
   const response=page.waitForResponse(r=>r.url().endsWith('/api/frame') && r.request().method()==='PUT');
   await page.click('#send');
   assert.equal((await response).status(),201);
   return store.get('current.bin').body;
 };
 assert.ok((await submit()).length>250000);
 await page.click('#remove');
 await page.click('#remove-sticker');
 const gif=await page.evaluate(()=>{
   const b=new Uint8Array(1024);
   const writer=new GifCodec.GifWriter(b,2,2,{palette:[0,0xffffff]});
   for(const n of [0,1,0,1])writer.addFrame(0,0,2,2,[n,n,n,n],{delay:50});
   return Array.from(b.slice(0,writer.end()));
 });
 await page.setInputFiles('#photo',{name:'hello.gif',mimeType:'image/gif',buffer:Buffer.from(gif)});
 await page.waitForSelector('#remove');
 assert.ok((await submit())[153601]&4);
 console.log('Custom sticker, photo captions, slideshow and GIF passed');
 const gallery=Buffer.alloc(24);
 gallery.writeUInt32LE(0x50494731);gallery.writeUInt16LE(1,6);
 await call('gallery','PUT',gallery,{'X-Gallery-Base':'new'});
 await page.click('#gallery summary');
 await page.waitForSelector('#gallery-files:enabled');
 await page.setInputFiles('#gallery-files',pictures);
 await page.waitForSelector('#gallery-save:enabled');
 const saved=page.waitForResponse(r=>r.url().endsWith('/api/gallery'));
 await page.click('#gallery-save');
 assert.equal((await saved).status(),201);
 assert.equal((await (await call('status')).json()).gallery.count,2);
 console.log('Permanent gallery import and sync passed');
 await page.setViewportSize({width:1280,height:900});
 assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
 assert.deepEqual(errors,[]);
}finally{await browser.close();server.close()}
