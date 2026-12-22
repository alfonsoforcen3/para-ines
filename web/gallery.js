'use strict';

function packGallery(photos) {
  let offset = 24 + photos.length * 12;
  const bytes = new Uint8Array(offset + photos.reduce((n, p) => n + p.data.length, 0));
  const view = new DataView(bytes.buffer);
  view.setUint32(0, 0x50494731, true);
  view.setUint16(4, photos.length, true);
  view.setUint16(6, 1, true);
  crypto.getRandomValues(bytes.subarray(offset - 16, offset));
  photos.forEach(({id, data}, i) => {
    view.setUint32(8 + i * 8, offset, true);
    view.setUint32(12 + i * 8, data.length, true);
    view.setUint32(8 + photos.length * 8 + i * 4, id, true);
    bytes.set(data, offset);
    offset += data.length;
  });
  return bytes;
}

function unpackGallery(buffer) {
  const view = new DataView(buffer);
  const count = view.getUint16(4, true);
  if (view.getUint32(0, true) !== 0x50494731 || view.getUint16(6, true) !== 1 || count > 64)
    throw Error('Unknown gallery format.');
  return Array.from({length: count}, (_, i) => ({
    id: view.getUint32(8 + count * 8 + i * 4, true),
    data: new Uint8Array(buffer, view.getUint32(8 + i * 8, true), view.getUint32(12 + i * 8, true)),
  }));
}

async function galleryPhoto(file, budget) {
  const image = await decodePhoto(file);
  const canvas = document.createElement('canvas');
  canvas.width = 320;
  canvas.height = 240;
  const ctx = canvas.getContext('2d');
  ctx.fillStyle = '#101010';
  ctx.fillRect(0, 0, 320, 240);
  const scale = Math.min(320 / image.naturalWidth, 240 / image.naturalHeight);
  const w = image.naturalWidth * scale, h = image.naturalHeight * scale;
  drawDisplayPhoto(ctx, image, (320 - w) / 2, (240 - h) / 2, w, h);
  for (const quality of [.93, .9, .87, .84, .81, .78, .75, .72, .69, .66, .63, .6, .57, .54, .51, .48, .45, .42, .39, .36, .33, .3, .27, .24, .21, .18]) {
    const blob = await new Promise(resolve => canvas.toBlob(resolve, 'image/jpeg', quality));
    if (blob && blob.size <= budget) {
      const id = crypto.getRandomValues(new Uint32Array(1))[0] || 1;
      return {id, data: new Uint8Array(await blob.arrayBuffer())};
    }
  }
  throw Error('Not enough space for this photo. Remove a photo or add fewer at once.');
}

const galleryStatus = (() => {
  const el = key => document.getElementById('gallery-' + key);
  const box = document.getElementById('gallery');
  const grid = el('grid'), add = el('files'), save = el('save'), reset = el('reset');
  const message = text => { el('feedback').textContent = text; };
  let photos = [], urls = [], base = '', busy = false, dirty = false, latest;
  const size = () => photos.reduce((total, p) => total + 12 + p.data.length, 24);

  function controls() {
    add.disabled = !base || busy || photos.length >= 64;
    reset.disabled = busy;
    save.disabled = !base || busy || !dirty || size() > 320000;
    grid.querySelectorAll('button').forEach(button => { button.disabled = busy; });
    const left = 320000 - size();
    el('space').textContent = base ? photos.length + '/64 photos · ' +
      (left >= 0 ? Math.floor(left / 1000) + ' KB free' : 'Remove photos to free ' + Math.ceil(-left / 1000) + ' KB') : '';
    reset.textContent = dirty ? 'Discard edits' : 'Reload';
  }

  function renderGallery() {
    urls.forEach(url => URL.revokeObjectURL(url));
    urls = [];
    grid.replaceChildren();
    photos.forEach((photo, index) => {
      const tile = document.createElement('div'), img = new Image(), remove = document.createElement('button');
      img.alt = 'Gallery photo ' + (index + 1);
      img.src = URL.createObjectURL(new Blob([photo.data], {type:'image/jpeg'}));
      urls.push(img.src);
      remove.type = 'button';
      remove.textContent = 'Remove';
      remove.setAttribute('aria-label', 'Remove photo ' + (index + 1));
      remove.onclick = () => {
        photos.splice(index, 1);
        dirty = true;
        message('Unsaved changes. Save to apply or discard to undo.');
        renderGallery();
      };
      tile.append(img, remove);
      grid.append(tile);
    });
    controls();
  }

  async function load() {
    if (busy) return;
    busy = true;
    controls();
    message('Loading photos…');
    try {
      const response = await fetch('/api/gallery-editor', {signal: AbortSignal.timeout(30000)});
      if (response.status !== 200 || !response.headers.get('X-Gallery')) throw Error('Gallery unavailable. Reload after setup.');
      photos = unpackGallery(await response.arrayBuffer());
      base = response.headers.get('X-Gallery');
      dirty = false;
      message('');
      renderGallery();
    } catch (error) { message(error.message); }
    finally { busy = false; controls(); }
  }

  box.ontoggle = () => { if (box.open && !base) load(); };
  reset.onclick = load;
  add.onchange = async () => {
    const files = [...add.files];
    add.value = '';
    if (files.length + photos.length > 64) return message('Choose fewer photos. The limit is 64.');
    busy = true;
    controls();
    try {
      const batch = [];
      let remaining = 320000 - size() - 12 * files.length;
      for (const file of files) {
        const share = Math.floor(remaining / (files.length - batch.length));
        const reserve = 4500 * (64 - photos.length - files.length);
        const budget = Math.min(16000, Math.max(Math.min(share, 6000),
          Math.floor((remaining - reserve) / (files.length - batch.length))));
        const photo = await galleryPhoto(file, budget);
        remaining -= photo.data.length;
        batch.push(photo);
      }
      photos.push(...batch);
      dirty = true;
      message('Review your changes, then save to the display.');
      renderGallery();
    } catch (error) { message(error.message); }
    finally { busy = false; controls(); }
  };
  save.onclick = async () => {
    if (!photos.length && !confirm('Remove every gallery photo from the display?')) return;
    busy = true;
    controls();
    message('Uploading gallery…');
    try {
      const response = await fetch('/api/gallery', {method:'PUT', body:packGallery(photos),
        headers:{'Content-Type':'application/octet-stream','X-Gallery-Base':base}, signal:AbortSignal.timeout(60000)});
      if (response.status === 409) throw Error('The gallery changed elsewhere. Discard edits and reload before saving.');
      if (response.status !== 201) throw Error('Upload failed. Your edits are still here.');
      const result = await response.json();
      base = result.hash;
      dirty = false;
      message('');
      statusUpdate({...result, installed:false});
    } catch (error) { message(error.message); }
    finally { busy = false; controls(); }
  };

  function statusUpdate(status) {
    latest = status;
    el('count').textContent = latest ? ' · ' + latest.count : '';
    el('sync').textContent = !latest ? 'Waiting for initial gallery setup.' :
      latest.installed ? 'Saved on the display' : 'Queued · waiting for the display to confirm';
    if (latest && base && latest.hash !== base && !busy)
      el('sync').textContent += ' · Reload to see changes from another session.';
  }
  return statusUpdate;
})();
