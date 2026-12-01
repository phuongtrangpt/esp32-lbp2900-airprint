import { defineConfig } from 'vite';
import { existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
export default defineConfig({
  define: {
    __COFFEE_QR_AVAILABLE__: JSON.stringify(existsSync(new URL('./public/brand/coffee-qr.jpg', import.meta.url))),
  },
  plugins:[{
    name:'recoverable-esp-flash',
    enforce:'pre',
    transform(code,id){
      if(id.replaceAll('\\','/').endsWith('/esp-web-tools/dist/install-dialog.js')){
        const marker='        ${content}';
        const removed='        this.parentNode.removeChild(this);';
        if(!code.includes(marker)||!code.includes(removed))throw new Error('ESP dialog layout changed: installer integrations need review');
        return code.replace(marker,marker+'<vp-flash-progress slot="content" hidden></vp-flash-progress>')
          .replace(removed,removed+"\n        window.dispatchEvent(new Event('installer-closed'));");
      }
    },
    resolveId(source,importer){
      if(source==='./flash' && importer?.replaceAll('\\','/').endsWith('/esp-web-tools/dist/install-dialog.js'))
        return fileURLToPath(new URL('./flash.js',import.meta.url));
    },
  }],
  build:{license:true,rollupOptions:{input:{main:fileURLToPath(new URL('./index.html',import.meta.url)),guide:fileURLToPath(new URL('./huongdan/index.html',import.meta.url)),internal:fileURLToPath(new URL('./fw-noi-bo/index.html',import.meta.url))}}},
});
