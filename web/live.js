'use strict';
async function setupPush() {
  const enable=document.getElementById('drawing-alerts'), disable=document.getElementById('disable-alerts');
  const status=document.getElementById('drawing-status');
  if(!('serviceWorker' in navigator) || !('PushManager' in window) || !('Notification' in window)){
    status.textContent='On iPhone, open this dashboard from your Home Screen to enable alerts.';
    return;
  }
  try {
    await navigator.serviceWorker.register('/sw.js');
    const {pushManager}=await navigator.serviceWorker.ready;
    const response=await fetch('/api/push');
    if(!response.ok) throw Error();
    const {key}=await response.json();
    let sub=await pushManager.getSubscription();
    let registered=!!sub && localStorage.getItem('push-confirmed')===sub.endpoint;
    function render(){
      enable.hidden=false;
      enable.textContent=registered?'Send test alert':'Enable notifications';
      disable.hidden=!sub;
      status.textContent=registered?'Alerts for opens, likes and drawings on this device.':'Get alerts for opens, likes and drawings even when Clawdy’s dashboard is closed.';
    }
    render();
    async function change(remove){
      enable.disabled=disable.disabled=true;
      try{
        if(!sub && !remove){
          if(await Notification.requestPermission()!=='granted'){
            status.textContent='Notifications are off. Allow them in Settings and try again.';
            return;
          }
          sub=await pushManager.subscribe({userVisibleOnly:true,applicationServerKey:key});
        }
        const r=await fetch('/api/push',{method:'PUT',headers:remove?{'X-Remove':'1'}:{},body:JSON.stringify(sub)});
        if(!r.ok) throw Error();
        registered=!remove;
        if(remove){await sub.unsubscribe();sub=null}
        localStorage.setItem('push-confirmed',sub?.endpoint || '');
        render();
        if(!remove) status.textContent='Test sent. Alerts enabled for opens, likes and drawings.';
      }catch{
        status.textContent='Could not update alerts. Check notification settings and try again.';
      }finally{enable.disabled=disable.disabled=false}
    }
    enable.onclick=()=>change(false);
    disable.onclick=()=>change(true);
  }catch{status.textContent='Alerts unavailable. Reopen from the Home Screen to retry.'}
}

const updateSupport=(()=>{
  const panel=document.getElementById('support'), btn=document.getElementById('watch');
  const canvas=document.getElementById('mirror'), info=document.getElementById('screen-info');
  const ctx=canvas.getContext('2d');
  let image=ctx.createImageData(320,240);
  let active, timer, lastState='';
  const controls=document.getElementById('remote-panel'), control=document.getElementById('control');
  const note=document.getElementById('control-note'), wake=document.getElementById('wake-board');
  const instructions=note.textContent;
  let view='', lastFrame=0, pending=null, start=null, off=false;
  function syncControls(){
    const enabled=control.checked && !!view && !pending;
    canvas.classList.toggle('interactive',enabled);
    wake.hidden=!off || !control.checked;
    wake.disabled=!enabled;
  }
  control.onchange=()=>{start=null; if(!pending)note.textContent=instructions;syncControls()};
  function point(e){
    const r=canvas.getBoundingClientRect();
    return [Math.max(0,Math.min(319,Math.floor((e.clientX-r.left)*320/r.width))),
            Math.max(0,Math.min(239,Math.floor((e.clientY-r.top)*240/r.height)))];
  }
  async function sendGesture([x,y],[toX,toY]){
    if(!active || !view || !control.checked || pending || Date.now()-lastFrame>10000)return;
    const session=active;
    const job=pending={id:'',until:Date.now()+17000};
    note.textContent='Sending to Clawdy…';
    syncControls();
    try{
      const r=await fetch('/api/gesture',{method:'PUT',headers:{'X-Share':session.id,'Content-Type':'application/json'},
        body:JSON.stringify({x,y,toX,toY,view}),signal:AbortSignal.timeout(6000)});
      if(!r.ok)throw Error();
      job.id=(await r.json()).id;
      if(job===pending)note.textContent='Waiting for Clawdy’s next screen…';
    }catch{
      if(job!==pending)return;
      pending=null;
      note.textContent='Could not confirm that gesture. Check the next screen before retrying.';
      syncControls();
    }
  }
  canvas.onpointerdown=e=>{
    if(!canvas.classList.contains('interactive') || !e.isPrimary || e.button!==0)return;
    canvas.setPointerCapture(e.pointerId);
    start={pos:point(e),view,id:e.pointerId};
    e.preventDefault();
  };
  canvas.onpointercancel=()=>{start=null};
  canvas.onpointerup=e=>{
    if(start && start.id===e.pointerId && start.view===view)void sendGesture(start.pos,point(e));
    start=null;
  };
  wake.onclick=()=>sendGesture([160,120],[160,120]);
  function updateView(r,time,state){
    view=r.headers.get('X-View') || '';
    lastFrame=time;
    off=state==='off';
    controls.hidden=!view;
    if(pending?.id && pending.id===r.headers.get('X-Ack')){
      note.textContent=r.headers.get('X-Result')==='applied'?'Gesture received. Tap or swipe again.':'Clawdy kept this action local.';
      pending=null;
    } else if(pending && Date.now()>pending.until){
      pending=null;
      note.textContent='Gesture expired or the view changed. Check the screen before retrying.';
    }
    syncControls();
  }
  const clear=()=>{canvas.hidden=true;ctx.clearRect(0,0,canvas.width,canvas.height)};
  function finish(text){
    clearTimeout(timer);
    clear();
    active=null;
    control.checked=false;
    controls.hidden=true;
    view='';
    pending=start=null;
    note.textContent=instructions;
    syncControls();
    btn.textContent='View live screen';
    info.textContent=text;
  }
  async function poll(session){
    if(active!==session) return;
    if(Date.now()>=Number(session.until)) return finish('Sharing expired.');
    try{
      const r=await fetch('/api/view',{headers:{'X-Share':session.id},signal:AbortSignal.timeout(5000)});
      if(active!==session) return;
      if(r.status===409) return finish('Sharing ended.');
      if(!r.ok) throw Error();
      const state=r.headers.get('X-Screen'), time=Number(r.headers.get('X-Time'));
      if(state==='waiting' || !time || Date.now()-time>10000){view='';syncControls()}
      if(state==='waiting'){
        info.textContent='Connecting to Clawdy… The screen will appear automatically when the updated board checks in.';
      }else if(!time || Date.now()-time>10000){
        clear();
        info.textContent='No fresh image. Sharing may be paused or Clawdy may be offline.';
      }else if(state==='off'){
        clear();
        updateView(r,time,state);
        info.textContent='Clawdy’s screen is off.';
      }else{
        const pixels=new Uint8Array(await r.arrayBuffer());
        if(active!==session) return;
        const native=pixels.length===320*240*2;
        if(!native && pixels.length!==160*120) throw Error();
        const width=native?320:160;
        if(canvas.width!==width){
          canvas.width=width;
          canvas.height=width*3/4;
          image=ctx.createImageData(width,canvas.height);
        }
        const rgba=image.data;
        for(let i=0,j=0;i<pixels.length;j+=4){
          if(native){
            const v=pixels[i] | (pixels[i+1]<<8);
            i+=2;
            rgba[j]=(v>>11)*255/31;
            rgba[j+1]=((v>>5)&63)*255/63;
            rgba[j+2]=(v&31)*255/31;
          }else{
            const v=pixels[i++];
            rgba[j]=(v>>5)*255/7;
            rgba[j+1]=((v>>2)&7)*255/7;
            rgba[j+2]=(v&3)*85;
          }
          rgba[j+3]=255;
        }
        ctx.putImageData(image,0,0);
        canvas.hidden=false;
        updateView(r,time,state);
        info.textContent=canvas.width+' × '+canvas.height+' · '+state+' · '+new Date(time).toLocaleTimeString();
      }
    }catch{
      if(active!==session)return;
      clear();
      view='';syncControls();
      info.textContent='Connection interrupted. Retrying…';
    }
    timer=setTimeout(()=>poll(session),1500);
  }
  async function stop(){
    const session=active;
    if(!session)return;
    finish('View closed.');
    try{
      const r=await fetch('/api/view',{method:'PUT',headers:{'X-Share':session.id},keepalive:true});
      if(!r.ok && r.status!==409) throw Error();
    }catch{if(!active) info.textContent='View closed. Board sharing expires automatically within five minutes.'}
  }
  btn.onclick=async()=>{
    if(active)return stop();
    btn.disabled=true;
    try{
      const r=await fetch('/api/view',{method:'PUT',signal:AbortSignal.timeout(10000)});
      if(!r.ok) throw Error();
      active=await r.json();
      btn.textContent='End sharing';
      if(document.hidden) return stop();
      void poll(active);
    }catch{finish('Request failed. Try again.')}
    finally{btn.disabled=false}
  };
  document.addEventListener('visibilitychange',()=>{if(document.hidden)void stop()});
  return device=>{
    panel.hidden=false;
    const state=device?.version+'-'+(Date.now()-Date.parse(device?.lastSeen)<180000);
    if(!active && state!==lastState){
      lastState=state;
      info.textContent=(state.endsWith('false')?'No recent board check-in. ':'')+
        'Start a five-minute live view. Clawdy shows “En vivo” while connected. Wi-Fi details and draft drawings stay private.';
    }
  };
})();
