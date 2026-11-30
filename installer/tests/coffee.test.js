import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import { runInNewContext } from 'node:vm';

function useCoffee(hasQR) {
  const elements = Object.fromEntries(
    ['button', 'banner', 'banner-button', 'dialog', 'success', 'qr'].map(name => [name, new EventTarget()]),
  );
  elements.button.hidden = true;
  elements.banner.hidden = true;
  elements.dialog.open = false;
  elements.dialog.showModal = () => { elements.dialog.open = true; };
  const window = new EventTarget();
  const document = {
    baseURI: 'https://example.org/installer/',
    querySelector: selector => elements[selector.slice('#coffee-'.length)],
  };
  const source = readFileSync(new URL('../coffee.js', import.meta.url), 'utf8');
  runInNewContext(source, { document, window, URL, __COFFEE_QR_AVAILABLE__: hasQR });
  const install = state => window.dispatchEvent(new CustomEvent('installer-state', { detail: { state } }));
  const closeInstaller = () => window.dispatchEvent(new Event('installer-closed'));
  return { ...elements, install, closeInstaller };
}

test('a missing or failed QR keeps the optional invitation hidden', () => {
  const missing = useCoffee(false);
  assert.equal(missing.qr.src, undefined);
  const failed = useCoffee(true);
  failed.qr.dispatchEvent(new Event('error'));
  for (const coffee of [missing, failed]) {
    assert.equal(coffee.button.hidden, true);
    assert.equal(coffee.banner.hidden, true);
    coffee.install('finished');
    coffee.closeInstaller();
    assert.equal(coffee.dialog.open, false);
  }
});

test('manual invitation is always accessible once the QR loads', () => {
  const coffee = useCoffee(true);
  assert.equal(coffee.qr.src, 'https://example.org/installer/brand/coffee-qr.jpg');
  coffee.qr.dispatchEvent(new Event('load'));
  assert.equal(coffee.button.hidden, false);
  assert.equal(coffee.banner.hidden, false);
  for (const trigger of [coffee.button, coffee['banner-button']]) {
    coffee.dialog.open = false;
    trigger.dispatchEvent(new Event('click'));
    assert.equal(coffee.dialog.open, true);
    assert.equal(coffee.success.hidden, true);
  }
});

test('open once after verified success and only after the installer closes', () => {
  const coffee = useCoffee(true);
  coffee.qr.dispatchEvent(new Event('load'));
  coffee.install('writing');
  coffee.closeInstaller();
  coffee.install('error');
  coffee.closeInstaller();
  assert.equal(coffee.dialog.open, false);

  coffee.install('finished');
  assert.equal(coffee.dialog.open, false);
  coffee.closeInstaller();
  assert.equal(coffee.dialog.open, true);
  assert.equal(coffee.success.hidden, false);
  coffee.dialog.open = false;
  coffee.closeInstaller();
  assert.equal(coffee.dialog.open, false);
});
