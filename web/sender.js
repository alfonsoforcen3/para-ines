const form = document.querySelector('#sender');
const canvas = document.querySelector('#preview');
const context = canvas.getContext('2d', { alpha: false, willReadFrequently: true });
const presetSelect = document.querySelector('#presets');
const savePreset = document.querySelector('#save-preset');
const envelopeTitle = document.querySelector('#envelope-title');
const stickerFile = document.querySelector('#sticker-file');
const removeSticker = document.querySelector('#remove-sticker');
const stickerSelection = document.querySelector('#sticker-selection');
const stickerThumbnail = document.querySelector('#sticker-thumbnail');
const stickerStatus = document.querySelector('#sticker-status');
const noteInput = document.querySelector('#note');
const photoInput = document.querySelector('#photo');
const remove = document.querySelector('#remove');
const carousel = document.querySelector('#slides');
const captions = document.querySelector('#captions');
const photoNumber = document.querySelector('#photo-number');
const countdown = document.querySelector('#countdown');
const surprise = document.querySelector('#surprise');
const bedtime = document.querySelector('#bedtime');
const openedStatus = document.querySelector('#opened');
const reaction = document.querySelector('#reaction');
const chime = document.querySelector('#chime');
const important = document.querySelector('#important');
const lightMode = document.querySelector('#light-mode');
const saveLight = document.querySelector('#save-light');
const lightStatus = document.querySelector('#light-status');
const reunionDate = document.querySelector('#reunion-date');
const saveReunion = document.querySelector('#save-reunion');
const clearReunion = document.querySelector('#clear-reunion');
const reunionStatus = document.querySelector('#reunion-status');
const firmwareFile = document.querySelector('#firmware-file');
const uploadFirmware = document.querySelector('#upload-firmware');
const firmwareStatus = document.querySelector('#firmware-status');
const firmwareMessage = document.querySelector('#firmware-message');
const timezoneMode = document.querySelector('#timezone-mode');
const timezoneStatus = document.querySelector('#timezone-status');
let savingTimezone = false;
const send = document.querySelector('#send');
const message = document.querySelector('#message');
const delivery = document.querySelector('#delivery');
const width = canvas.width;
const height = canvas.height;
const slideWidth = 280;
const slideHeight = 210;
const extraCanvas = document.createElement('canvas');
extraCanvas.width = slideWidth;
extraCanvas.height = slideHeight;
const extraContext = extraCanvas.getContext('2d', { alpha: false });
const starterPhrases = [
  'Buenos días, Pani ☀️',
  'Pani, hoy me acordé de ti.',
  'Tengo ganas de verte, Pani.',
  'Te mando un beso, Pani 😘',
  'Esto me hizo pensar en ti.',
  'Buenas noches, Pani 🤍',
];
let photos = [];
let gifFrames = [];
let gifFrame = 0;
let sticker = null;
let stickerId = null;
let stickerGeneration = 0;
let loadingSticker = false;
let presetsLoaded = false;
let selected = 0;
let loading = false;
let sending = false;
let bedtimeEdited = false;
let savedLightMode = null;
let savingLight = false;
let savedReunionDate = null;
let savingReunion = false;
let refreshGeneration = 0;
let photoGeneration = 0;
let fits = true;

function notify(text = '', error = false) {
  message.textContent = text;
  message.dataset.error = error;
}

function linesFor(text, maxWidth) {
  const lines = [];
  for (const paragraph of text.split('\n')) {
    let line = '';
    for (const word of paragraph.trim().split(/\s+/)) {
      const joined = line ? `${line} ${word}` : word;
      if (context.measureText(joined).width <= maxWidth) {
        line = joined;
        continue;
      }
      if (line) lines.push(line);
      line = '';
      for (const character of word) {
        if (line && context.measureText(line + character).width > maxWidth) {
          lines.push(line);
          line = '';
        }
        line += character;
      }
    }
    lines.push(line);
  }
  return lines;
}

function fitText(text, maxSize, maxHeight) {
  for (let size = maxSize; size >= 11; size--) {
    context.font = `400 ${size}px Georgia, serif`;
    const lines = linesFor(text, width - 40);
    const lineHeight = Math.ceil(size * 1.23);
    if (lines.length * lineHeight <= maxHeight) return { lines, lineHeight };
  }
  return null;
}

function drawText(layout, centerY, color) {
  context.fillStyle = color;
  context.textAlign = 'center';
  context.textBaseline = 'middle';
  layout.lines.forEach((line, index) => {
    const offset = (index - (layout.lines.length - 1) / 2) * layout.lineHeight;
    context.fillText(line, width / 2, centerY + offset);
  });
}

// Downsample from a 2x working surface, then recover a little edge contrast
// at the LCD's actual pixel pitch before JPEG or RGB565 conversion.
function drawDisplayPhoto(ctx, image, x, y, w, h) {
  const stage = document.createElement('canvas');
  stage.width = 640;
  stage.height = 480;
  const work = stage.getContext('2d');
  work.imageSmoothingEnabled = true;
  work.imageSmoothingQuality = 'high';
  work.drawImage(image, 2*x, 2*y, 2*w, 2*h);
  ctx.imageSmoothingEnabled = true;
  ctx.imageSmoothingQuality = 'high';
  ctx.drawImage(stage, 0, 0, 320, 240);
  const frame = ctx.getImageData(0, 0, 320, 240);
  const dst = frame.data, src = dst.slice();
  for (let row = Math.ceil(y) + 1; row < Math.floor(y + h) - 1; row++) {
    for (let col = Math.ceil(x) + 1; col < Math.floor(x + w) - 1; col++) {
      const i = 4 * (row * 320 + col);
      for (let c = i; c < i + 3; c++) {
        const mean = (src[c-4] + src[c+4] + src[c-1280] + src[c+1280]) / 4;
        dst[c] += Math.max(-12, Math.min(12, (src[c] - mean) * .38));
      }
    }
  }
  ctx.putImageData(frame, 0, 0);
}

function drawCard(index) {
  const photo = gifFrames[index] || photos[index];
  const note = captions.querySelectorAll('input')[index]?.value.trim() || noteInput.value.trim();
  let fits = true;
  if (photo) {
    context.fillStyle = '#1b1619';
    context.fillRect(0, 0, width, height);
    const imageWidth = photo.naturalWidth || photo.width;
    const imageHeight = photo.naturalHeight || photo.height;
    const scale = Math.min(width / imageWidth, height / imageHeight);
    const targetWidth = imageWidth * scale;
    const targetHeight = imageHeight * scale;
    if (gifFrames.length) context.drawImage(photo, (width - targetWidth) / 2, (height - targetHeight) / 2, targetWidth, targetHeight);
    else drawDisplayPhoto(context, photo, (width - targetWidth) / 2, (height - targetHeight) / 2,
      targetWidth, targetHeight);
    if (note) {
      const captions = fitText(note, 24, 105);
      fits = Boolean(captions);
      if (captions) {
        const captionHeight = captions.lines.length * captions.lineHeight + 16;
        context.fillStyle = 'rgba(30, 14, 23, .8)';
        context.fillRect(0, height - captionHeight, width, captionHeight);
        drawText(captions, height - captionHeight / 2, '#fff7ef');
      }
    }
  } else {
    const background = context.createLinearGradient(0, 0, width, height);
    background.addColorStop(0, '#ffcee2');
    background.addColorStop(1, '#f281af');
    context.fillStyle = background;
    context.fillRect(0, 0, width, height);
    context.strokeStyle = '#fff1f6';
    context.strokeRect(9.5, 9.5, width - 19, height - 19);
    if (note) {
      context.font = '11px system-ui, sans-serif';
      drawText({ lines: ['PARA INÉS'], lineHeight: 14 }, 32, '#782046');
    }
    const layout = fitText(note || (sticker ? '' : countdown.value ? 'Cuenta atrás' : 'Para Inés'), note ? 36 : 44, note ? 165 : 180);
    fits = Boolean(layout);
    if (layout) drawText(layout, note ? 129 : 120, '#50152f');
  }
  if (sticker) drawSticker(!photo && !note && !countdown.value);
  return fits;
}

function drawSticker(centered) {
  const size = centered ? 128 : 64;
  const x = centered ? width / 2 : 43;
  const y = centered ? height / 2 : 77;
  const scale = size / Math.max(sticker.width, sticker.height);
  const w = sticker.width * scale;
  const h = sticker.height * scale;
  context.drawImage(sticker, x - w / 2, y - h / 2, w, h);
}

function render() {
  fits = drawCard(gifFrames.length ? gifFrame : selected);
  carousel.hidden = photos.length < 2;
  photoNumber.textContent = (selected + 1) + ' / ' + photos.length;
  envelopeTitle.disabled = !surprise.checked;
  stickerSelection.hidden = !sticker && !loadingSticker;
  stickerThumbnail.hidden = !sticker;
  removeSticker.hidden = !sticker && !loadingSticker;
  const selectionText = loadingSticker ? 'Loading sticker…' : sticker ? 'Sticker added' : '';
  if (stickerStatus.textContent !== selectionText) stickerStatus.textContent = selectionText;
  savePreset.disabled = !noteInput.value.trim();
  send.disabled = form.hidden || sending || loading || loadingSticker || !fits ||
    (!noteInput.value.trim() && !photos.length && !gifFrames.length && !sticker && !countdown.value);
  return fits;
}

function appendPixels(frame, start, pixels) {
  let position = start;
  for (let index = 0; index < pixels.length; index += 4) {
    const value = ((pixels[index] & 0xf8) << 8) | ((pixels[index + 1] & 0xfc) << 3)
      | (pixels[index + 2] >> 3);
    frame[position++] = value >> 8;
    frame[position++] = value & 0xff;
  }
}

function encodeFrame() {
  const baseSize = 1 + width * height * 2;
  const animated = gifFrames.length > 1;
  const title = surprise.checked ? envelopeTitle.value.trim() : '';
  const titleBytes = title ? 300 * 44 * 2 : 0;
  const extraWidth = animated ? 160 : slideWidth;
  const extraHeight = animated ? 120 : slideHeight;
  const extras = Math.max(0, (animated ? gifFrames.length : photos.length) - 1);
  const options = Number(surprise.checked) | (Number(bedtime.checked) << 1)
    | (Number(animated) << 2) | (Number(Boolean(title)) << 3) | (Number(important.checked) << 4);
  const day = countdown.value ? countdown.valueAsNumber / 86400000 : 0;
  const extraBytes = extraWidth * extraHeight * 2;
  const frame = new Uint8Array(baseSize + (options || day || extras ? 5 + titleBytes + extras * extraBytes : 0));
  frame[0] = Number(chime.checked);
  if (!drawCard(0)) return null;
  appendPixels(frame, 1, context.getImageData(0, 0, width, height).data);
  if (frame.length > baseSize) {
    frame[baseSize] = options;
    new DataView(frame.buffer).setUint32(baseSize + 1, day);
  }
  if (title) {
    extraCanvas.width = 300;
    extraCanvas.height = 44;
    extraContext.fillStyle = '#101010';
    extraContext.fillRect(0, 0, 300, 44);
    extraContext.font = '30px Georgia, serif';
    extraContext.textAlign = 'center';
    extraContext.textBaseline = 'middle';
    extraContext.fillStyle = '#ffebad';
    extraContext.fillText(title, 150, 23, 285);
    appendPixels(frame, baseSize + 5, extraContext.getImageData(0, 0, 300, 44).data);
  }
  extraCanvas.width = extraWidth;
  extraCanvas.height = extraHeight;
  for (let index = 1; index <= extras; index++) {
    if (!drawCard(index)) return null;
    extraContext.drawImage(canvas, 0, 0, extraWidth, extraHeight);
    appendPixels(frame, baseSize + 5 + titleBytes + (index - 1) * extraBytes,
      extraContext.getImageData(0, 0, extraWidth, extraHeight).data);
  }
  return frame;
}

function showStatus({ latest, displayed, opened, hearted, surprise }) {
  openedStatus.hidden = !latest || !surprise;
  openedStatus.textContent = opened ? 'Opened by Inés' : 'Waiting for Inés to open it';
  reaction.hidden = !latest;
  reaction.textContent = hearted ? 'Liked by Inés ♥' : 'No like yet';
  if (!latest) {
    delivery.textContent = 'Ready for the first note or photo.';
  } else if (latest === displayed) {
    delivery.textContent = surprise ? 'Envelope delivered to Inés’s screen.'
      : 'Latest message displayed on Inés’s screen.';
  } else {
    delivery.textContent = 'Latest send is waiting for Inés’s screen.';
  }
}

async function refreshStatus() {
  const generation = ++refreshGeneration;
  try {
    const response = await fetch('/api/status', {
      signal: AbortSignal.timeout(10000),
    });
    if (generation !== refreshGeneration) return;
    if (response.ok) {
      const status = await response.json();
      if (generation !== refreshGeneration) return;
      if (!bedtimeEdited) bedtime.checked = Boolean(status.bedtime);
      if (!savingLight) {
        if (savedLightMode === null || lightMode.value === savedLightMode) {
          lightMode.value = status.lightMode ?? 'auto';
        }
        savedLightMode = status.lightMode ?? 'auto';
        saveLight.disabled = lightMode.value === savedLightMode;
      }
      if (!savingReunion) {
        const nextReunion = status.reunionDate ?? '';
        if (savedReunionDate === null || reunionDate.value === savedReunionDate) {
          reunionDate.value = nextReunion;
        }
        savedReunionDate = nextReunion;
        saveReunion.disabled = !reunionDate.value || reunionDate.value === savedReunionDate;
        clearReunion.hidden = !savedReunionDate;
      }
      form.hidden = false;
      if (!presetsLoaded) {
        presetsLoaded = true;
        void loadPresets();
      }
      render();
      showStatus(status);
      galleryStatus(status.gallery);
      drawingInbox(status.drawing);
      const device = status.device;
      if (!savingTimezone) timezoneMode.value = status.timezoneMode ?? 'auto';
      if (!savingTimezone && device?.timezone) timezoneStatus.textContent = 'Display time zone · ' + device.timezone;
      if (!device) {
        firmwareStatus.textContent = 'Waiting for the device to report its software version.';
      } else {
        const age = Math.max(0, Math.floor((Date.now() - Date.parse(device.lastSeen)) / 60000));
        const seen = age < 1 ? 'just now' : age + ' min ago';
        firmwareStatus.textContent = device.version + ' · ' +
          (device.transport === 'wifi' ? 'Wi-Fi' : 'USB') + ' · seen ' + seen +
          (status.firmware && status.firmware.version !== device.version
            ? ' · Update queued for Wi-Fi' : '') +
          (device.error ? ' · ' + device.error : '');
      }
    } else if (response.status === 401) {
      form.hidden = true;
      openedStatus.hidden = true;
      reaction.hidden = true;
      delivery.textContent = 'Open your private bookmark to send a message.';
    } else {
      delivery.textContent = 'Delivery status is temporarily unavailable.';
    }
  } catch {
    if (generation === refreshGeneration) {
      delivery.textContent = 'Delivery status is temporarily unavailable.';
    }
  }
}

noteInput.addEventListener('input', () => {
  notify(render() ? '' : 'Shorten your note or use fewer line breaks.', !fits);
});

function resetPhotos() {
  photos = [];
  gifFrames = [];
  gifFrame = 0;
  selected = 0;
  captions.replaceChildren();
  captions.hidden = true;
}

async function decodePhoto(file) {
  const url = URL.createObjectURL(file);
  try {
    const picture = new Image();
    picture.src = url;
    await picture.decode();
    return picture;
  } catch {
    throw new Error('This browser could not open that image.');
  } finally {
    URL.revokeObjectURL(url);
  }
}

async function decodeGif(file) {
  try {
    if (file.size > 8 * 1024 * 1024) throw new Error('Choose a GIF under 8 MB.');
    const reader = new GifCodec.GifReader(new Uint8Array(await file.arrayBuffer()));
    if (reader.width > 1024 || reader.height > 1024 || !reader.width || !reader.height ||
        !reader.numFrames() || reader.numFrames() > 180) {
      throw new Error('Choose a GIF up to 1024 × 1024 pixels with at most 180 frames.');
    }
    const durations = Array.from({length: reader.numFrames()}, (_, index) =>
      Math.max(80, reader.frameInfo(index).delay * 10));
    const clip = Math.min(2700, durations.reduce((total, duration) => total + duration, 0));
    const samples = Math.min(6, Math.max(1, Math.ceil(clip / 180)));
    const source = document.createElement('canvas');
    source.width = reader.width;
    source.height = reader.height;
    const painter = source.getContext('2d');
    const pixels = painter.createImageData(reader.width, reader.height);
    const frames = [];
    let elapsed = 0;
    let previous;
    let saved;
    for (let i = 0; i < durations.length && frames.length < samples; i++) {
      if (previous?.disposal === 2) {
        for (let y = previous.y; y < previous.y + previous.height; y++) {
          const start = 4 * (y * reader.width + previous.x);
          pixels.data.fill(0, start, start + 4 * previous.width);
        }
      }
      if (previous?.disposal === 3 && saved) pixels.data.set(saved);
      const current = reader.frameInfo(i);
      saved = current.disposal === 3 ? pixels.data.slice() : null;
      reader.decodeAndBlitFrameRGBA(i, pixels.data);
      elapsed += durations[i];
      if (frames.length * clip / samples < elapsed) {
        painter.putImageData(pixels, 0, 0);
        const scale = Math.min(1, 320 / reader.width, 240 / reader.height);
        const frame = document.createElement('canvas');
        frame.width = Math.max(1, Math.round(reader.width * scale));
        frame.height = Math.max(1, Math.round(reader.height * scale));
        frame.getContext('2d').drawImage(source, 0, 0, frame.width, frame.height);
        while (frames.length < samples && frames.length * clip / samples < elapsed) frames.push(frame);
      }
      previous = current;
    }
    return frames;
  } catch (error) {
    if (error.message?.startsWith('Choose a GIF')) throw error;
    throw new Error('This browser could not open that GIF.');
  }
}

function showPresets(saved = []) {
  presetSelect.replaceChildren(new Option('Choose a phrase', ''));
  for (const phrase of new Set([...saved, ...starterPhrases])) {
    presetSelect.add(new Option(phrase, phrase));
  }
}

async function loadPresets() {
  try {
    const response = await fetch('/api/presets');
    if (response.ok) showPresets(await response.json());
    else presetsLoaded = false;
  } catch {
    presetsLoaded = false;
  }
}

presetSelect.addEventListener('change', () => {
  if (!presetSelect.value) return;
  noteInput.value = presetSelect.value;
  presetSelect.value = '';
  notify();
  render();
});

savePreset.addEventListener('click', async () => {
  const phrase = noteInput.value.trim();
  if (!phrase) return;
  try {
    const response = await fetch('/api/presets', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({phrase}),
    });
    if (!response.ok) throw new Error(response.status === 409 ? 'The saved phrase list is full.' : 'Could not save the phrase.');
    showPresets(await response.json());
    notify('Phrase saved.');
  } catch (error) {
    notify(error.message || 'Could not save the phrase.', true);
  }
});

function addSymbols(id, symbols, choose) {
  const container = document.querySelector(id);
  for (const symbol of symbols) {
    const item = document.createElement('button');
    item.type = 'button';
    item.textContent = symbol;
    item.addEventListener('click', () => choose(symbol));
    container.append(item);
  }
}

addSymbols('#emojis', ['❤️', '🤍', '😘', '🥰', '🫶', '✨', '☀️', '🌙', '😂', '🥹', '💌', '🫂'], symbol => {
  const start = noteInput.selectionStart;
  const end = noteInput.selectionEnd;
  if (noteInput.value.length - (end - start) + symbol.length > noteInput.maxLength) return;
  noteInput.setRangeText(symbol, start, end, 'end');
  noteInput.focus();
  render();
});

const stickerChoices = [
  ['1f48c', 'Love letter'], ['1f496', 'Sparkling heart'], ['1f48b', 'Kiss'],
  ['1f9f8', 'Teddy bear'], ['1f33b', 'Sunflower'], ['2728', 'Sparkles'],
];
const stickerPalette = document.querySelector('#stickers');

for (const [id, label] of stickerChoices) {
  const button = document.createElement('button');
  button.type = 'button';
  button.className = 'sticker-choice';
  button.dataset.sticker = id;
  button.setAttribute('aria-label', label);
  button.setAttribute('aria-pressed', 'false');
  const image = document.createElement('img');
  image.src = '/stickers/' + id + '.png';
  image.alt = '';
  button.append(image);
  button.addEventListener('click', () => {
    stickerFile.value = '';
    void selectSticker(image.src, id);
  });
  stickerPalette.append(button);
}

function markStickerSelection() {
  for (const button of stickerPalette.querySelectorAll('button')) {
    button.setAttribute('aria-pressed', String(button.dataset.sticker === stickerId));
  }
}

async function selectSticker(url, id = null) {
  const generation = ++stickerGeneration;
  loadingSticker = true;
  notify();
  render();
  try {
    const picture = new Image();
    picture.src = url;
    await picture.decode();
    if (generation !== stickerGeneration) return;
    const decoded = document.createElement('canvas');
    const scale = 128 / Math.max(picture.naturalWidth, picture.naturalHeight);
    decoded.width = Math.max(1, Math.round(picture.naturalWidth * scale));
    decoded.height = Math.max(1, Math.round(picture.naturalHeight * scale));
    const pixels = decoded.getContext('2d', {willReadFrequently: true});
    pixels.drawImage(picture, 0, 0, decoded.width, decoded.height);
    const data = pixels.getImageData(0, 0, decoded.width, decoded.height).data;
    if (!data.some((value, index) => index % 4 === 3 && value > 0)) {
      notify('This sticker has no visible pixels. Try another image.', true);
      return;
    }
    sticker = decoded;
    stickerId = id;
    stickerThumbnail.src = decoded.toDataURL();
    markStickerSelection();
  } catch {
    if (generation === stickerGeneration) {
      notify('Could not open this sticker. Try again with a PNG or WebP image.', true);
    }
  } finally {
    if (generation === stickerGeneration) {
      loadingSticker = false;
      render();
    }
  }
}

stickerFile.addEventListener('change', async () => {
  const file = stickerFile.files[0];
  if (!file) return;
  stickerFile.value = '';
  if (file.size > 8 * 1024 * 1024) {
    notify('Choose a sticker under 8 MB.', true);
    return;
  }
  const url = URL.createObjectURL(file);
  try {
    await selectSticker(url);
  } finally {
    URL.revokeObjectURL(url);
  }
});

removeSticker.addEventListener('click', () => {
  stickerGeneration++;
  loadingSticker = false;
  stickerFile.value = '';
  sticker = null;
  stickerId = null;
  stickerThumbnail.removeAttribute('src');
  markStickerSelection();
  notify();
  render();
});

envelopeTitle.addEventListener('input', render);
surprise.addEventListener('change', render);
showPresets();
setInterval(() => {
  if (!document.hidden && gifFrames.length > 1) {
    gifFrame = (gifFrame + 1) % gifFrames.length;
    drawCard(gifFrame);
  }
}, 450);

photoInput.addEventListener('change', async () => {
  const generation = ++photoGeneration;
  resetPhotos();
  const files = [...photoInput.files];
  remove.hidden = !files.length;
  notify();
  loading = Boolean(files.length);
  render();
  try {
    if (files.length > 3) throw new Error('Choose up to three photos.');
    const gif = files.some(file => file.type === 'image/gif' || /\.gif$/i.test(file.name));
    if (gif && files.length !== 1) throw new Error('Choose one GIF or up to three photos.');
    const pictures = gif ? await decodeGif(files[0]) : await Promise.all(files.map(decodePhoto));
    if (generation !== photoGeneration) return;
    if (gif) gifFrames = pictures;
    else photos = pictures;
    if (photos.length > 1) {
      pictures.forEach((_, index) => {
        const label = document.createElement('label');
        label.textContent = 'Caption for photo ' + (index + 1);
        const field = document.createElement('input');
        field.maxLength = 180;
        label.append(field);
        captions.append(label);
      });
      captions.hidden = false;
    }
  } catch (error) {
    if (generation === photoGeneration) {
      photoInput.value = '';
      remove.hidden = true;
      notify(error instanceof Error ? error.message : 'This browser could not open that file.', true);
    }
  } finally {
    if (generation === photoGeneration) {
      loading = false;
      render();
    }
  }
});

remove.addEventListener('click', () => {
  photoGeneration++;
  photoInput.value = '';
  resetPhotos();
  loading = false;
  remove.hidden = true;
  notify();
  render();
});

function moveSlide(direction) {
  if (photos.length < 2) return;
  selected = (selected + direction + photos.length) % photos.length;
  render();
}

document.querySelector('#previous-photo').addEventListener('click', () => moveSlide(-1));
document.querySelector('#next-photo').addEventListener('click', () => moveSlide(1));
countdown.addEventListener('input', render);
bedtime.addEventListener('change', () => { bedtimeEdited = true; });
lightMode.addEventListener('change', () => {
  saveLight.disabled = savingLight || lightMode.value === savedLightMode;
  lightStatus.textContent = '';
});
reunionDate.addEventListener('input', () => {
  saveReunion.disabled = savingReunion || !reunionDate.value || reunionDate.value === savedReunionDate;
  reunionStatus.textContent = '';
});
async function persistReunionDate(value) {
  savingReunion = saveReunion.disabled = clearReunion.disabled = reunionDate.disabled = true;
  reunionStatus.textContent = value ? 'Saving…' : 'Clearing…';
  try {
    const epoch = value ? Math.floor(new Date(value).getTime() / 1000) : 0;
    const response = await fetch('/api/reunion', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ date: value, epoch }),
      signal: AbortSignal.timeout(10000),
    });
    if (!response.ok || (await response.json()).date !== value) throw new Error('Reunion date unconfirmed');
    savedReunionDate = value;
    reunionDate.value = value;
    reunionStatus.textContent = value
      ? 'Countdown saved. It will appear on the lock screen.'
      : 'Lock screen countdown cleared.';
  } catch {
    reunionStatus.textContent = 'Could not save the countdown date. Try again.';
  } finally {
    savingReunion = reunionDate.disabled = clearReunion.disabled = false;
    saveReunion.disabled = !reunionDate.value || reunionDate.value === savedReunionDate;
    clearReunion.hidden = !savedReunionDate;
    void refreshStatus();
  }
}
saveReunion.addEventListener('click', () => {
  if (reunionDate.value) void persistReunionDate(reunionDate.value);
});
clearReunion.addEventListener('click', () => {
  void persistReunionDate('');
});
timezoneMode.addEventListener('change', async () => {
  const mode = timezoneMode.value;
  savingTimezone = timezoneMode.disabled = true;
  timezoneStatus.textContent = 'Saving…';
  try {
    const response = await fetch('/api/timezone', {
      method:'PUT', headers:{'Content-Type':'text/plain'}, body:mode,
      signal:AbortSignal.timeout(10000),
    });
    if (!response.ok) throw new Error('Cannot save the time zone.');
    timezoneStatus.textContent = 'Time zone saved. Waiting for the display to sync.';
  } catch (error) {
    timezoneStatus.textContent = error.message;
  } finally {
    savingTimezone = timezoneMode.disabled = false;
    void refreshStatus();
  }
});
firmwareFile.addEventListener('change', () => {
  uploadFirmware.disabled = !firmwareFile.files.length;
  firmwareMessage.textContent = '';
});
uploadFirmware.addEventListener('click', async () => {
  const file = firmwareFile.files[0];
  if (!file) return;
  if (file.size < 65536 || file.size > 0x180000) {
    firmwareMessage.textContent = 'Choose a Para Inés firmware .bin file under 1.5 MB.';
    return;
  }
  uploadFirmware.disabled = firmwareFile.disabled = true;
  firmwareMessage.textContent = 'Uploading update…';
  try {
    const response = await fetch('/api/firmware', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/octet-stream' },
      body: file,
      signal: AbortSignal.timeout(60000),
    });
    const result = await response.json();
    if (!response.ok) throw new Error(result.error || 'The update could not be uploaded.');
    firmwareMessage.textContent = result.version +
      ' queued. The device will install it when connected to Wi-Fi, then restart.';
    firmwareFile.value = '';
    void refreshStatus();
  } catch (error) {
    firmwareMessage.textContent = error.message;
  } finally {
    firmwareFile.disabled = false;
    uploadFirmware.disabled = !firmwareFile.files.length;
  }
});
saveLight.addEventListener('click', async () => {
  const mode = lightMode.value;
  savingLight = saveLight.disabled = lightMode.disabled = true;
  lightStatus.textContent = 'Saving…';
  try {
    const response = await fetch('/api/light', {
      method: 'PUT',
      headers: { 'Content-Type': 'text/plain' },
      body: mode,
      signal: AbortSignal.timeout(10000),
    });
    if (!response.ok || (await response.json()).mode !== mode) throw new Error('Light setting unconfirmed');
    savedLightMode = mode;
    lightStatus.textContent = 'Light setting saved.';
  } catch {
    lightStatus.textContent = 'Could not confirm the light setting. Try again.';
  } finally {
    savingLight = lightMode.disabled = false;
    saveLight.disabled = lightMode.value === savedLightMode;
    void refreshStatus();
  }
});
captions.addEventListener('input', event => {
  selected = [...captions.querySelectorAll('input')].indexOf(event.target);
  notify(render() ? '' : 'Shorten the photo caption.', !fits);
});

form.addEventListener('submit', async event => {
  event.preventDefault();
  if (send.disabled) return;
  const frame = encodeFrame();
  render();
  if (!frame) {
    notify('Shorten the note or a photo caption.', true);
    return;
  }
  const sound = chime.checked;
  const priority = important.checked;
  sending = true;
  render();
  notify('Sending…');
  try {
    const response = await fetch('/api/frame', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/octet-stream' },
      body: frame,
      signal: AbortSignal.timeout(15000),
    });
    if (response.status === 401) {
      notify('Open your private bookmark and try again.', true);
    } else if (!response.ok) {
      notify('The message could not be sent. Try again.', true);
    } else {
      const { etag } = await response.json();
      if (!etag || etag !== response.headers.get('ETag')) {
        throw new Error('The relay returned an unconfirmed version.');
      }
      if (sound === chime.checked) chime.checked = false;
      if (priority === important.checked) important.checked = false;
      surprise.checked = true;
      notify('Message sent.');
      void refreshStatus();
    }
  } catch {
    notify('Could not confirm the send. Check delivery before retrying.', true);
    void refreshStatus();
  } finally {
    sending = false;
    render();
  }
});

async function openSender() {
  const bookmark = location.hash.slice(1);
  if (bookmark) {
    history.replaceState(null, '', location.pathname + location.search);
    if (/^[a-f0-9]{64}$/.test(bookmark)) {
      try {
        const response = await fetch('/api/session', {
          method: 'POST',
          headers: { Authorization: `Bearer ${bookmark}` },
          signal: AbortSignal.timeout(10000),
        });
        if (!response.ok) throw new Error('Bookmark unavailable');
      } catch {
        delivery.textContent = 'Could not open the sender. Reopen your private bookmark to try again.';
        return;
      }
    }
  }
  await refreshStatus();
}

render();
window.addEventListener('hashchange', openSender);
void openSender();
setInterval(() => {
  if (!form.hidden) void refreshStatus();
}, 5000);
