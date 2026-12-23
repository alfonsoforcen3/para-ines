'use strict';

function decodeDrawing(bytes, frame) {
  if (bytes.length !== 7680) throw Error('Incomplete drawing');
  for (let i = 0; i < 320 * 192; i++) {
    const ink = bytes[i >> 3] & (128 >> (i & 7));
    frame.data.set(ink ? [33, 32, 33, 255] : [255, 255, 255, 255], i * 4);
  }
  return frame;
}

const drawingInbox = (() => {
  const el = id => document.getElementById(id);
  const panel=el('drawing-panel'), paper=el('drawing-paper'), latest=el('drawing-latest');
  const older=el('drawing-older'), newer=el('newer'), save=el('save-ink');
  const params=new URLSearchParams(location.search);
  let head,seq=0,first=true,previous,current,events='',history=[];
  let seen='';
  try { seen=localStorage.getItem('drawing-read'); } catch {}
  function unread() {
    const fresh=head && seen!==head;
    latest.hidden=!head;
    latest.textContent=fresh?'Open new drawing':'Latest drawing';
    latest.classList.toggle('unread',Boolean(fresh));
    document.title=fresh?'New reply · Para Inés':'Para Inés';
    if(!head) el('reply-summary').textContent='Handwritten replies will appear here.';
    else if(!current) el('reply-summary').textContent=fresh?'You have a new handwritten reply.':'Your saved drawings are here.';
    else el('reply-summary').textContent=current===head?'Latest handwritten reply':'Older handwritten reply';
  }
  async function view(id,stack=[]) {
    if(!id) return;
    const request=++seq;
    try {
      const r=await fetch('/api/drawings?id='+encodeURIComponent(id),{signal:AbortSignal.timeout(15000)});
      if(!r.ok) throw Error();
      const bytes=new Uint8Array(await r.arrayBuffer());
      if(request!==seq) return;
      const ctx=paper.getContext('2d');
      ctx.putImageData(decodeDrawing(bytes,ctx.createImageData(320,192)),0,0);
      history=stack;
      current=id;
      previous=r.headers.get('X-Previous');
      el('drawing-when').textContent=new Date(r.headers.get('X-Drawn-At')).toLocaleString();
      paper.hidden=el('drawing-when').hidden=save.hidden=false;
      save.href=paper.toDataURL();
      save.download='Ines-'+id+'.png';
      older.hidden=!previous;
      newer.hidden=!history.length;
      if(id===head) {
        seen=id;
        try {localStorage.setItem('drawing-read',id)} catch {}
      }
      unread();
    } catch {if(request===seq) el('reply-summary').textContent='Drawing unavailable. Try again.'}
  }
  older.onclick=()=>view(previous,[...history,current]);
  newer.onclick=()=>view(history.at(-1),history.slice(0,-1));
  latest.onclick=()=>view(head);
  async function activity(){
    const list=el('activity');
    try {
      const r=await fetch('/api/activity');
      if(!r.ok) throw Error();
      const rows=await r.json();
      if(events===JSON.stringify(rows)) return;
      events=JSON.stringify(rows);
      list.textContent=rows.length?'':'New opens, likes and drawings will appear here.';
      for(const row of rows){
        const li=document.createElement('li');
        li.textContent=new Date(row.time).toLocaleString()+' · ';
        if(row.kind==='drawing'){
          const button=document.createElement('button');
          button.textContent='View drawing';
          button.onclick=()=>view(row.id);
          li.append(button);
        } else li.append(row.kind==='heart'?'Liked':'Opened');
        list.append(li);
      }
    } catch {events='';list.textContent='Activity unavailable.'}
  }
  return status=>{
    panel.hidden=false;
    if(head!==status.drawing){head=status.drawing;unread()}
    if(first){
      first=false;
      setupPush();
      if(params.has('inbox') || params.has('drawing')){
        panel.scrollIntoView();
        if(params.has('drawing')) void view(params.get('drawing'));
        else panel.querySelector('details').open=true;
      }
    }
    void activity();
    const count=status.messageCount || 0;
    el('inbox-count').textContent=count>1 ? count+' messages in Mensajes · Use the side arrows' : '';
    updateSupport(status.device);
  };
})();
