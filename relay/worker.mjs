const frameBytes = 1 + 320 * 240 * 2;
const slideBytes = 280 * 210 * 2;
const optionsBytes = 5;
const titleBytes = 300 * 44 * 2;
const gifFrameBytes = 160 * 120 * 2;
const maxFrameBytes = frameBytes + optionsBytes + titleBytes + 2 * slideBytes;
const frameKey = 'current.bin';
const receiptKey = 'receipt';
const openedKey = 'opened';
const heartKey = 'heart';
const presetsKey = 'saved-presets.json';
const lightKey = 'light-mode';
const timezoneKey = 'timezone-mode';
const reunionKey = 'reunion-day';
const timezoneModes = ['auto', 'Asia/Dubai', 'Europe/Madrid', 'Atlantic/Canary'];
const firmwareKey = 'firmware-release';
const deviceKey = 'device-status';
const maxFirmwareBytes = 0x180000;
const lightModes = ['auto', 'off', 'amber', 'green', 'red', 'blink'];
const noStore = { 'Cache-Control': 'private, no-store, no-transform' };
const encoder = new TextEncoder();
const senderCookie = '__Host-para-ines';

function reply(status, headers = {}) {
  return new Response(null, { status, headers: { ...noStore, ...headers } });
}

function json(body, status = 200, headers = {}) {
  return Response.json(body, { status, headers: { ...noStore, ...headers } });
}

function matches(supplied, expected) {
  if (!supplied || !expected) return false;
  if (supplied.length !== expected.length) return false;
  const actualBytes = encoder.encode(supplied);
  const expectedBytes = encoder.encode(expected);
  return actualBytes.byteLength === expectedBytes.byteLength
    && crypto.subtle.timingSafeEqual(actualBytes, expectedBytes);
}

function authorized(request, secret) {
  return Boolean(secret) && matches(request.headers.get('Authorization'), `Bearer ${secret}`);
}

function senderAuthorized(request, secret) {
  const cookie = request.headers.get('Cookie')?.split(';')
    .map(value => value.trim()).find(value => value.startsWith(senderCookie + '='));
  return matches(cookie?.slice(senderCookie.length + 1), secret);
}

function frameHeaders(object) {
  return { ETag: `"${object.customMetadata.revision}"` };
}

async function readBody(request, limit) {
  if (!request.body) return null;
  const reader = request.body.getReader();
  const bytes = new Uint8Array(limit);
  let offset = 0;
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) return bytes.subarray(0, offset);
      if (offset + value.length > limit) {
        await reader.cancel();
        return null;
      }
      bytes.set(value, offset);
      offset += value.length;
    }
  } finally {
    reader.releaseLock();
  }
}

async function putFrame(request, bucket) {
  if (request.headers.get('Content-Type') !== 'application/octet-stream') {
    return json({ error: 'Expected an RGB565 frame.' }, 415);
  }
  const frame = await readBody(request, maxFrameBytes);
  const extra = (frame?.byteLength ?? 0) - frameBytes;
  const flags = frame?.[frameBytes] ?? 0;
  const animated = Boolean(flags & 4);
  const title = Boolean(flags & 8);
  const slideData = extra - optionsBytes - (title ? titleBytes : 0);
  const slideLength = animated ? gifFrameBytes : slideBytes;
  if (!frame || frame[0] > 1 || extra < 0 || (extra !== 0 &&
      (flags > 31 || (title && !(flags & 1)) || slideData < 0 ||
       slideData % slideLength !== 0 || slideData / slideLength > (animated ? 5 : 2) ||
       (animated && slideData === 0) ||
       new DataView(frame.buffer).getUint32(frameBytes + 1) > 47846))) {
    return json({ error: 'Invalid display frame.' }, 400);
  }
  const revision = crypto.randomUUID();
  const surprise = extra > 0 && Boolean(frame[frameBytes] & 1);
  const bedtime = extra > 0 && Boolean(frame[frameBytes] & 2);
  const object = await bucket.put(frameKey, frame, {
    customMetadata: { revision, surprise: String(surprise), bedtime: String(bedtime) },
  });
  const headers = frameHeaders(object);
  return json({ etag: headers.ETag }, 201, headers);
}

async function presets(request, bucket) {
  if (request.method === 'GET') {
    const saved = await bucket.get(presetsKey);
    return json(saved ? await saved.json() : []);
  }
  if (request.headers.get('Content-Type') !== 'application/json') return reply(400);
  const body = await readBody(request, 1024);
  let phrase;
  try {
    phrase = JSON.parse(new TextDecoder().decode(body)).phrase.trim();
  } catch {
    return reply(400);
  }
  if (!phrase.length || phrase.length > 180) return reply(400);
  for (let attempt = 0; attempt < 3; attempt++) {
    const saved = await bucket.get(presetsKey);
    const phrases = saved ? await saved.json() : [];
    if (phrases.includes(phrase)) return json(phrases);
    if (phrases.length >= 40) return json({ error: 'The saved phrase list is full.' }, 409);
    phrases.unshift(phrase);
    const onlyIf = saved ? { etagMatches: saved.etag } : { etagDoesNotMatch: '*' };
    if (await bucket.put(presetsKey, JSON.stringify(phrases), { onlyIf })) return json(phrases);
  }
  return reply(503);
}

async function getLightMode(bucket) {
  const mode = (await bucket.head(lightKey))?.customMetadata.mode ?? 'auto';
  return mode;
}

async function getReunion(bucket) {
  const meta = (await bucket.head(reunionKey))?.customMetadata;
  const date = meta?.date ?? '';
  const epoch = Number.parseInt(meta?.epoch ?? '0', 10) || 0;
  return { date, epoch };
}

async function putReunion(request, bucket) {
  if (request.headers.get('Content-Type') !== 'application/json') return reply(415);
  const bytes = await readBody(request, 256);
  let body;
  try {
    body = JSON.parse(new TextDecoder().decode(bytes));
  } catch {
    return reply(400);
  }
  const date = typeof body?.date === 'string' ? body.date.trim() : '';
  const epoch = Number(body?.epoch ?? 0);
  if (!date || !epoch) {
    await bucket.put(reunionKey, '', { customMetadata: { date: '', epoch: '0' } });
    return json({ date: '', epoch: 0 });
  }
  if (!/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}$/.test(date) ||
      !Number.isInteger(epoch) || epoch < 1700000000 || epoch > 4133980800) {
    return reply(400);
  }
  await bucket.put(reunionKey, date, { customMetadata: { date, epoch: String(epoch) } });
  return json({ date, epoch });
}

async function timezoneHeaders(request, bucket) {
  const mode = (await bucket.head(timezoneKey))?.customMetadata.mode ?? 'auto';
  let zone = mode === 'auto' ? (request.headers.get('X-Device-Timezone') || request.cf?.timezone) : mode;
  let source = mode !== 'auto' ? 'manual' : zone ? 'location' : 'fallback';
  if (!zone) zone = request.cf?.country === 'ES' ? 'Europe/Madrid' : 'Asia/Dubai';
  const rules = {
    'Asia/Dubai': 'GST-4',
    'Europe/Madrid': 'CET-1CEST,M3.5.0,M10.5.0/3',
    'Atlantic/Canary': 'WET0WEST,M3.5.0/1,M10.5.0/2',
  };
  let rule = rules[zone];
  if (!rule) {
    try {
      const label = new Intl.DateTimeFormat('en', {timeZone:zone, timeZoneName:'shortOffset'})
        .formatToParts(new Date()).find(part => part.type === 'timeZoneName').value;
      const offset = /^GMT([+-])(\d{1,2})(?::(\d{2}))?$/.exec(label);
      rule = offset ? 'UTC' + (offset[1] === '+' ? '-' : '+') +
        offset[2] + (offset[3] ? ':' + offset[3] : '') : 'UTC0';
    } catch {
      zone = 'Asia/Dubai';
      rule = rules[zone];
      source = 'fallback';
    }
  }
  return { 'X-Timezone':zone, 'X-Timezone-Rule':rule, 'X-Timezone-Source':source };
}

async function putTimezone(request, bucket) {
  if (request.headers.get('Content-Type') !== 'text/plain') return reply(415);
  const bytes = await readBody(request, 32);
  const mode = bytes && new TextDecoder().decode(bytes);
  if (!timezoneModes.includes(mode)) return reply(400);
  await bucket.put(timezoneKey, mode, {customMetadata:{mode}});
  return json({mode});
}

async function putFirmware(request, bucket) {
  if (request.headers.get('Content-Type') !== 'application/octet-stream') return reply(415);
  const bytes = await readBody(request, maxFirmwareBytes);
  if (!bytes || bytes.length < 65536 || bytes[0] !== 0xe9 ||
      bytes[12] !== 0 || bytes[13] !== 0 ||
      new DataView(bytes.buffer).getUint32(32, true) !== 0xabcd5432) {
    return json({ error: 'Choose a Para Inés ESP32 firmware .bin file.' }, 400);
  }
  const text = new TextDecoder('latin1').decode(bytes);
  if (!text.includes('para-ines-ota-v1')) {
    return json({ error: 'This build does not support wireless updates.' }, 400);
  }
  if (bytes[23] !== 1) return json({ error: 'The firmware image needs its SHA-256 footer.' }, 400);
  const imageDigest = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes.subarray(0, -32)));
  if (!imageDigest.every((value, index) => value === bytes[bytes.length - 32 + index])) {
    return json({ error: 'The firmware file is damaged. Build it again.' }, 400);
  }
  const versions = [...new Set(text.match(/para-ines\/[0-9]{4}-[0-9]{2}-[0-9]{2}\.[0-9]+/g))];
  if (versions.length !== 1) return json({ error: 'The firmware version is missing or ambiguous.' }, 400);
  const version = versions[0];
  const digest = await crypto.subtle.digest('SHA-256', bytes);
  const sha256 = [...new Uint8Array(digest)].map(value => value.toString(16).padStart(2, '0')).join('');
  const objectKey = 'firmware/' + version + '-' + sha256 + '.bin';
  const versionKey = 'firmware-versions/' + version;
  const existing = await bucket.head(versionKey);
  if (existing?.customMetadata.version === version &&
      existing.customMetadata.sha256 !== sha256) {
    return json({ error: 'Use a new firmware version for each build.' }, 409);
  }
  const metadata = { version, sha256, objectKey, size: String(bytes.length) };
  await bucket.put(objectKey, bytes, { customMetadata: metadata });
  if (!existing) {
    const recorded = await bucket.put(versionKey, '', {
      onlyIf: { etagDoesNotMatch: '*' }, customMetadata: metadata,
    });
    if (!recorded) {
      const competing = await bucket.head(versionKey);
      if (competing?.customMetadata.sha256 !== sha256) {
        return json({ error: 'Use a new firmware version for each build.' }, 409);
      }
    }
  }
  await bucket.put(firmwareKey, '', { customMetadata: metadata });
  return json(metadata, 201);
}

async function getFirmware(request, bucket) {
  const release = await bucket.head(firmwareKey);
  if (!release) return reply(204);
  const { version, sha256, objectKey } = release.customMetadata;
  const headers = {
    ETag: '"' + version + '"',
    'X-Firmware-Version': version,
    'X-Firmware-SHA256': sha256,
  };
  if (request.headers.get('If-None-Match') === headers.ETag) return reply(304, headers);
  const binary = await bucket.get(objectKey);
  if (!binary) return reply(503);
  return new Response(binary.body, { headers: {
    ...noStore, ...headers, 'Content-Type': 'application/octet-stream',
    'Content-Length': String(binary.size),
  } });
}

async function deviceStatus(request, bucket) {
  if (request.headers.get('Content-Type') !== 'application/json') return reply(415);
  const bytes = await readBody(request, 256);
  let body;
  try {
    body = JSON.parse(new TextDecoder().decode(bytes));
  } catch {
    return reply(400);
  }
  if (!/^para-ines\/[0-9]{4}-[0-9]{2}-[0-9]{2}\.[0-9]+$/.test(body?.version) ||
      !['wifi', 'usb'].includes(body.transport) ||
      typeof body.error !== 'string' || body.error.length > 80) return reply(400);
  if (body.timezone != null &&
      (typeof body.timezone !== 'string' || !/^[A-Za-z0-9/_+-]{1,64}$/.test(body.timezone))) return reply(400);
  await bucket.put(deviceKey, JSON.stringify({
    version: body.version, transport: body.transport, error: body.error,
    lastSeen: new Date().toISOString(),
    timezone: body.timezone ?? null,
  }));
  return reply(204);
}

async function putLightMode(request, bucket) {
  if (request.headers.get('Content-Type') !== 'text/plain') return reply(415);
  const body = await readBody(request, 8);
  const mode = body && new TextDecoder().decode(body);
  if (!lightModes.includes(mode)) return reply(400);
  await bucket.put(lightKey, mode, { customMetadata: { mode } });
  return json({ mode });
}

async function getFrame(request, bucket) {
  const [lightMode, clockHeaders, reunion] = await Promise.all([
    getLightMode(bucket), timezoneHeaders(request, bucket), getReunion(bucket),
  ]);
  const lightHeaders = {
    'X-Light-Mode': lightMode,
    'X-Reunion-At': String(reunion.epoch),
    ...clockHeaders,
  };
  const previousTag = request.headers.get('If-None-Match');
  if (previousTag) {
    const current = await bucket.head(frameKey);
    if (current && previousTag === frameHeaders(current).ETag) {
      return reply(304, { ...frameHeaders(current), ...lightHeaders });
    }
  }
  const object = await bucket.get(frameKey);
  if (!object) return reply(204, lightHeaders);
  return new Response(object.body, {
    headers: {
      ...noStore,
      ...frameHeaders(object),
      ...lightHeaders,
      'Content-Type': 'application/octet-stream',
      'Content-Length': String(object.size),
    },
  });
}

async function acknowledge(request, bucket, key) {
  if (request.headers.get('Content-Type') !== 'application/json') return reply(400);
  const body = await readBody(request, 100);
  if (!body) return reply(400);
  let etag;
  try {
    etag = JSON.parse(new TextDecoder().decode(body))?.etag;
  } catch {
    return reply(400);
  }
  if (typeof etag !== 'string') return reply(400);
  const previous = await bucket.head(key);
  const current = await bucket.head(frameKey);
  if (!current || etag !== frameHeaders(current).ETag) {
    return reply(409);
  }
  if (key === openedKey && current.customMetadata.surprise !== 'true') return reply(409);
  const { revision } = current.customMetadata;
  if (previous?.customMetadata.revision === revision) return reply(204);
  // A delayed receipt cannot overwrite one the display has already sent for a newer frame.
  const onlyIf = previous ? { etagMatches: previous.etag } : { etagDoesNotMatch: '*' };
  const receipt = await bucket.put(key, revision, { onlyIf, customMetadata: { revision } });
  return reply(receipt ? 204 : 503);
}

async function status(bucket) {
  const [frame, receipt, opened, heart, lightMode, firmware, device, timezone, reunion] = await Promise.all([
    bucket.head(frameKey), bucket.head(receiptKey), bucket.head(openedKey), bucket.head(heartKey),
    getLightMode(bucket),
    bucket.head(firmwareKey), bucket.get(deviceKey),
    bucket.head(timezoneKey),
    getReunion(bucket),
  ]);
  return json({
    latest: frame ? frameHeaders(frame).ETag : null,
    displayed: receipt ? frameHeaders(receipt).ETag : null,
    opened: Boolean(frame && opened?.customMetadata.revision === frame.customMetadata.revision),
    hearted: Boolean(frame && heart?.customMetadata.revision === frame.customMetadata.revision),
    surprise: frame?.customMetadata.surprise === 'true',
    bedtime: frame?.customMetadata.bedtime === 'true',
    lightMode,
    reunionDate: reunion.date,
    firmware: firmware ? { version: firmware.customMetadata.version } : null,
    device: device ? await device.json() : null,
    timezoneMode: timezone?.customMetadata.mode ?? 'auto',
  });
}

export default {
  async fetch(request, env) {
    const { pathname } = new URL(request.url);
    if (!pathname.startsWith('/api/')) {
      const asset = await env.ASSETS.fetch(request);
      const response = new Response(asset.body, asset);
      response.headers.set('Content-Security-Policy', "default-src 'self'; img-src 'self' blob: data:; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
      response.headers.set('X-Content-Type-Options', 'nosniff');
      response.headers.set('Referrer-Policy', 'no-referrer');
      response.headers.set('X-Frame-Options', 'DENY');
      return response;
    }
    const { method } = request;
    if (pathname === '/api/session' && method === 'POST') {
      if (!authorized(request, env.SENDER_TOKEN)) return reply(401);
      return reply(204, {
        'Set-Cookie': `${senderCookie}=${env.SENDER_TOKEN}; Path=/; Secure; HttpOnly; SameSite=Strict; Max-Age=2592000`,
      });
    }
    const sender = pathname === '/api/status' || pathname === '/api/presets' || method === 'PUT';
    const access = sender
      ? senderAuthorized(request, env.SENDER_TOKEN)
      : authorized(request, env.DEVICE_TOKEN);
    if (!access) {
      return reply(401, { 'WWW-Authenticate': 'Bearer' });
    }
    if (pathname === '/api/frame' && method === 'PUT') return putFrame(request, env.FRAMES);
    if (pathname === '/api/frame' && method === 'GET') return getFrame(request, env.FRAMES);
    if (pathname === '/api/status' && method === 'GET') return status(env.FRAMES);
    if (pathname === '/api/light' && method === 'PUT') return putLightMode(request, env.FRAMES);
    if (pathname === '/api/reunion' && method === 'PUT') return putReunion(request, env.FRAMES);
    if (pathname === '/api/timezone' && method === 'PUT') return putTimezone(request, env.FRAMES);
    if (pathname === '/api/firmware' && method === 'PUT') return putFirmware(request, env.FRAMES);
    if (pathname === '/api/firmware' && method === 'GET') return getFirmware(request, env.FRAMES);
    if (pathname === '/api/device' && method === 'POST') return deviceStatus(request, env.FRAMES);
    if (pathname === '/api/presets' && (method === 'GET' || method === 'POST')) return presets(request, env.FRAMES);
    if (pathname === '/api/displayed' && method === 'POST') return acknowledge(request, env.FRAMES, receiptKey);
    if (pathname === '/api/opened' && method === 'POST') return acknowledge(request, env.FRAMES, openedKey);
    if (pathname === '/api/heart' && method === 'POST') return acknowledge(request, env.FRAMES, heartKey);
    return reply(404);
  },
};
