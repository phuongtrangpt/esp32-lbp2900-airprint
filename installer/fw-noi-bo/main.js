import { Transport, ESPLoader } from 'esptool-js';
import { flash } from '../flash.js';
import './style.css';

const button = document.querySelector('#flash');
const status = document.querySelector('#status');
const manifestURL = new URL('./firmware/web-manifest.json', location.href);
let manifest;

async function loadManifest() {
  if (!navigator.serial) {
    status.textContent = 'Dùng Chrome hoặc Edge trên máy tính để nạp qua USB.';
    return;
  }
  try {
    const response = await fetch(manifestURL, { cache: 'no-store' });
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    manifest = await response.json();
    if (!manifest.builds?.some(build => build.chipFamily === 'ESP32-S3')) {
      throw new Error('Gói firmware không đúng chip.');
    }
    status.textContent = `Phiên bản ${manifest.version}`;
    button.disabled = false;
  } catch (error) {
    status.textContent = `Không đọc được gói firmware. ${error.message}`;
  }
}

button.addEventListener('click', async () => {
  button.disabled = true;
  try {
    const port = await navigator.serial.requestPort();
    await flash(event => { status.textContent = event.message; }, port, manifestURL, manifest, false, {
      Transport,
      ESPLoader,
      // The server protects the manifest and every USB part with HTTP Basic auth.
      authorize: async () => {
        const response = await fetch(manifestURL, { cache: 'no-store' });
        if (!response.ok) throw new Error(`Không có quyền tải firmware (HTTP ${response.status}).`);
      },
    });
  } catch (error) {
    status.textContent = error.name === 'NotFoundError' ? 'Chưa chọn cổng nạp.' : error.message;
  } finally {
    button.disabled = false;
  }
});

loadManifest();
