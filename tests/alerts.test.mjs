import {test} from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFileSync} from 'node:fs';
for(const kind of ['test','opened','heart','drawing'])test('Service worker shows and opens '+kind,async()=>{
 const listeners={},id='1234567890abcdef';
 let message,target,closed=false;
 const self={
   addEventListener:(type,f)=>listeners[type]=f,
   registration:{showNotification:async(title,options)=>{assert.equal(title,'Para Inés');message=options}},
   clients:{openWindow:async path=>target=path}
 };
 vm.runInNewContext(readFileSync('web/sw.js','utf8'),{self});
 let pending;
 const waitUntil=p=>{pending=p};
 listeners.push({data:{json:()=>({kind,id})},waitUntil});await pending;
 assert.match(message.body,({test:/on/,opened:/opened/,heart:/liked/,drawing:/reply/})[kind]);
 listeners.notificationclick({notification:{...message,close:()=>closed=true},waitUntil});await pending;
 assert.ok(closed);
 assert.equal(target,kind==='drawing'?'/?drawing='+id:'/?inbox=1');
});
