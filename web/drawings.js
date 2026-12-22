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
  const el = key => document.getElementById('drawing-' + key);
  const panel = el('panel'), latest = el('latest'), alertButton = el('alerts');
  const paper = el('paper'), older = el('older'), when = el('when');
  const title = document.title;
  let head, current, previous, seen, announced, request = 0;
  try {
    seen = localStorage.getItem('drawing-read');
    announced = localStorage.getItem('drawing-alert');
  } catch {}
  const remember = (key, value) => { try { localStorage.setItem(key, value); } catch {} };
  const supported = 'Notification' in window;
  function showState() {
    const unread = head && head !== seen;
    document.title = unread ? 'New drawing · ' + title : title;
    latest.hidden = !head;
    latest.textContent = unread ? 'New drawing from Inés · Open' : 'View latest drawing';
    latest.classList.toggle('unread', Boolean(unread));
    alertButton.hidden = !supported || Notification.permission !== 'default';
    el('status').textContent = !supported ? 'Browser alerts unavailable. Replies appear here.' :
      Notification.permission === 'granted' ? 'Alerts enabled while this page is open.' :
      Notification.permission === 'denied' ? 'Allow notifications in browser settings for alerts.' :
      'Keep this page open for alerts.';
  }
  async function view(id) {
    if (!id) return;
    const seq = ++request;
    try {
      const r = await fetch('/api/drawings?id=' + encodeURIComponent(id), {signal:AbortSignal.timeout(15000)});
      if (!r.ok) throw Error();
      const bytes = new Uint8Array(await r.arrayBuffer());
      if (seq !== request) return;
      const ctx = paper.getContext('2d');
      ctx.putImageData(decodeDrawing(bytes, ctx.createImageData(320,192)), 0, 0);
      current = id;
      previous = r.headers.get('X-Previous');
      when.textContent = new Date(r.headers.get('X-Drawn-At')).toLocaleString();
      paper.hidden = when.hidden = false;
      older.hidden = !previous;
      if (current === head) {
        seen = current;
        remember('drawing-read', seen);
      }
      showState();
    } catch { if (seq === request) el('status').textContent = 'Could not load this drawing. Try again.'; }
  }
  older.onclick = () => view(previous);
  latest.onclick = () => view(head);
  alertButton.onclick = async () => {
    try { await Notification.requestPermission(); } finally { showState(); }
  };
  return id => {
    panel.hidden = false;
    if (head === id) return;
    head = id;
    showState();
    if (!id || seen === id || announced === id || !supported || Notification.permission !== 'granted') return;
    try {
      const alert = new Notification('New drawing from Inés', {body:'Open your private sender to see it.', tag:'ines-' + id});
      alert.onclick = () => { window.focus(); void view(id); alert.close(); };
      announced = id;
      remember('drawing-alert', id);
    } catch { el('status').textContent = 'Browser alert unavailable. Open the new drawing here.'; }
  };
})();
