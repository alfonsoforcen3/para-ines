import {test} from 'node:test';
import {readFileSync,writeFileSync,mkdtempSync,rmSync} from 'node:fs';
import {execFileSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
const source=readFileSync('firmware/ForInes/ForInes.ino','utf8');
function body(name){
 const start=source.indexOf((name==='applyRemote'?'bool ':'void ')+name+'(');
 if(start<0) throw Error('Missing '+name);
 return source.slice(start,source.indexOf('\n}',start)+2);
}
test('Firmware gestures, sleep, greetings, LEDs and sharing with stubbed hardware',()=>{
 const dir=mkdtempSync(join(tmpdir(),'clawdy-'));
 try{
 const src=readFileSync('tests/hardware.cpp','utf8').replace('// INSERT FIRMWARE',
 ['restoreLatest','markLightRead','updateTrafficLight','updateScreenTime','updateIdleHome','refreshSharingBanner','handleGesture','applyRemote','browseMessage'].map(body).join('\n'));
 writeFileSync(join(dir,'board.cpp'),src);
 execFileSync(process.env.CXX || 'c++',['-std=c++17','-Ifirmware/ForInes',join(dir,'board.cpp'),'-o',join(dir,'board')]);
 execFileSync(join(dir,'board'),[],{env:{...process.env,TZ:'UTC'}});
 }finally{rmSync(dir,{recursive:true,force:true})}
});

test('Actual strip uploader preserves every RGB565 pixel and aborts on touch or private content',()=>{
 const dir=mkdtempSync(join(tmpdir(),'clawdy-strips-'));
 try{
   const uploader=source.slice(source.indexOf('class ScreenUpload'),source.indexOf('void browseMessage()'));
   const src=readFileSync('tests/strips.cpp','utf8').replace('// INSERT UPLOADER',uploader);
   writeFileSync(join(dir,'strips.cpp'),src);
   execFileSync(process.env.CXX || 'c++',['-std=c++17',join(dir,'strips.cpp'),'-o',join(dir,'strips')]);
   execFileSync(join(dir,'strips'));
 }finally{rmSync(dir,{recursive:true,force:true})}
});

test('Mountain countdown switches to Turkey at 09:00 Madrid with no redraw or network required',()=>{
 const dir=mkdtempSync(join(tmpdir(),'clawdy-reunion-'));
 try{
   const src=readFileSync('tests/reunion.cpp','utf8').replace('// INSERT CLOCK',body('drawReunionTime'));
   writeFileSync(join(dir,'clock.cpp'),src);
   execFileSync(process.env.CXX || 'c++',['-std=c++17','-Ifirmware/ForInes',join(dir,'clock.cpp'),'-o',join(dir,'clock')]);
   execFileSync(join(dir,'clock'));
 }finally{rmSync(dir,{recursive:true,force:true})}
});

test('Reply pad undoes pen strokes and saves exactly the remaining pixels',()=>{
 const dir=mkdtempSync(join(tmpdir(),'clawdy-pad-'));
 try{
   const src=readFileSync('tests/pad.cpp','utf8').replace('// INSERT PAD',
     ['blankPad','openPad','undoPad','inkLine','padAction','readTouch'].map(body).join('\n'));
   writeFileSync(join(dir,'pad.cpp'),src);
   execFileSync(process.env.CXX || 'c++',['-std=c++17','-Ifirmware/ForInes',join(dir,'pad.cpp'),'-o',join(dir,'pad')]);
   execFileSync(join(dir,'pad'));
 }finally{rmSync(dir,{recursive:true,force:true})}
});
