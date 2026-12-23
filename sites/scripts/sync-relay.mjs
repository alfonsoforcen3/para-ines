import { readFile, writeFile, readdir, mkdir } from 'node:fs/promises';
import { resolve, relative, extname } from 'node:path';
import { fileURLToPath } from 'node:url';
const site = fileURLToPath(new URL('..', import.meta.url));
const original = resolve(site, '..');
const web = resolve(original, 'web');
const mime = {
  '.webmanifest':'application/manifest+json', '.html':'text/html; charset=utf-8', '.js':'text/javascript; charset=utf-8',
  '.css':'text/css; charset=utf-8', '.woff2':'font/woff2', '.png':'image/png',
  '.svg':'image/svg+xml', '.webp':'image/webp', '.jpg':'image/jpeg', '.txt':'text/plain',
};
const assets = {};
async function collect(dir) {
  for (const entry of await readdir(dir, {withFileTypes:true})) {
    const path=resolve(dir,entry.name);
    if (entry.isDirectory()) await collect(path);
    else assets['/'+relative(web,path)] = {
      type:mime[extname(path)] || 'application/octet-stream',
      data:(await readFile(path)).toString('base64'),
    };
  }
}
await collect(web);
import {build} from 'esbuild';
let source = (await build({entryPoints:[resolve(original,'relay/worker.mjs')],bundle:true,write:false,format:'esm',platform:'browser'})).outputFiles[0].text;
source = source.replace(/export\s*\{\s*(\w+) as default\s*\};/, 'const relay = $1;');
const wrapper = `
const embeddedAssets = ${JSON.stringify(assets)};
async function assetResponse(request) {
  let path = new URL(request.url).pathname;
  if (path === '/') path = '/index.html';
  const asset = embeddedAssets[path];
  if (!asset) return new Response('Not found', {status:404});
  return new Response(Uint8Array.from(atob(asset.data), value=>value.charCodeAt(0)), {
    headers:{'Content-Type':asset.type,'Cache-Control':'private, no-store'},
  });
}
export default {
  async fetch(request, env, ctx) {
    // Sites admits only the owner; signed-in browser requests can use the sender directly.
    if (request.headers.get('oai-authenticated-user-id')) {
      const headers = new Headers(request.headers);
      const cookie = headers.get('Cookie');
      headers.set('Cookie', (cookie ? cookie + '; ' : '') + '__Host-para-ines=' + env.SENDER_TOKEN);
      request = new Request(request, {headers});
    }
    return relay.fetch(request, {...env, ASSETS:{fetch:assetResponse}},ctx);
  },
};
`;
await mkdir(resolve(site, 'worker'), { recursive: true });
await writeFile(resolve(site, 'worker/index.js'), source + wrapper);
console.log('Prepared permanent relay and embedded sender assets.');
