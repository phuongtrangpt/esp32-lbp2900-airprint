import 'esp-web-tools/dist/install-button.js';

const flash = document.querySelector('#flash');
flash.manifest = new URL('./firmware/lbp2900-service-alpha/web-manifest.json', document.baseURI).href;
