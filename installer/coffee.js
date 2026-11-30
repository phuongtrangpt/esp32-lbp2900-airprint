const button = document.querySelector('#coffee-button');
const banner = document.querySelector('#coffee-banner');
const bannerButton = document.querySelector('#coffee-banner-button');
const dialog = document.querySelector('#coffee-dialog');
const success = document.querySelector('#coffee-success');
const qr = document.querySelector('#coffee-qr');
let pending = false;
let available = false;

function openCoffee(afterInstall) {
  if (!available || dialog.open) return;
  success.hidden = !afterInstall;
  dialog.showModal();
}

for (const trigger of [button, bannerButton]) {
  trigger.addEventListener('click', () => openCoffee(false));
}
window.addEventListener('installer-state', ({detail}) => {
  if (detail.state === 'finished') pending = true;
  if (detail.state === 'error' || detail.state === 'initializing') pending = false;
});
window.addEventListener('installer-closed', () => {
  if (!pending) return;
  pending = false;
  openCoffee(true);
});
qr.addEventListener('load', () => {
  available = true;
  button.hidden = false;
  banner.hidden = false;
});
if (__COFFEE_QR_AVAILABLE__) {
  qr.src = new URL('./brand/coffee-qr.jpg', document.baseURI).href;
}
