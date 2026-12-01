import assert from 'node:assert/strict';
import test from 'node:test';
import worker from '../public/_worker.js';

const host = 'https://esp.vietphuong.io.vn';
const env = {
  FW_INTERNAL_PASSWORD: 'secret for local tests',
  ASSETS: { fetch: () => new Response('asset') },
};
const request = (path, credentials) => new Request(host + path, {
  headers: credentials ? { Authorization: 'Basic ' + Buffer.from(credentials).toString('base64') } : {},
});

test('internal page and USB parts require the server-side password', async () => {
  for (const path of ['/fw-noi-bo', '/fw-noi-bo/', '/fw-noi-bo/firmware/system.bin', '/%66w-noi-bo/firmware/system.bin', '//fw-noi-bo/firmware/system.bin']) {
    const response = await worker.fetch(request(path), env);
    assert.equal(response.status, 401, path);
    assert.match(response.headers.get('WWW-Authenticate'), /^Basic/);
    assert.equal((await worker.fetch(request(path, 'fw:bad password'), env)).status, 401);
    const authorized = await worker.fetch(request(path, 'fw:secret for local tests'), env);
    assert.equal(await authorized.text(), 'asset');
    assert.equal(authorized.headers.get('Cache-Control'), 'private, no-store');
    assert.equal((await worker.fetch(request(path), { ASSETS: env.ASSETS })).status, 503);
  }
});

test('the OTA manifest and OTA app remain reachable without browser credentials', async () => {
  for (const file of ['ota-manifest.json', 'firmware.bin']) {
    assert.equal((await worker.fetch(request('/firmware/hp_pc_lan/' + file), env)).status, 200);
  }
});
