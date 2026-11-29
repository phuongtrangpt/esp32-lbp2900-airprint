import {readFileSync} from 'node:fs';
import vm from 'node:vm';
import assert from 'node:assert/strict';
function page(file,fetch,{clipboard,legacyCopy}={}){
 const source=readFileSync(file,'utf8').replaceAll('VP_FACEBOOK','"https://www.facebook.com/leviethoaiphuong"');
 const c=source.match(/static const char page\[\]\s*=\s*([\s\S]*?);\n\s*static /)[1];
 const html=[...c.matchAll(/"(?:\\.|[^"\\])*"/g)].map(x=>JSON.parse(x[0])).join('');
 const js=html.split('<script>')[1].split('</script>')[0];
 function element(){return {
  value:'',textContent:'',children:[],
  append(x){this.children.push(x)},
  replaceChildren(...items){this.children=items},
  setAttribute(){},focus(){},select(){this.selected=true},setSelectionRange(){}
 }}
 const nodes=new Map();
 function node(id){
  if(!nodes.has(id))nodes.set(id,{...element(),value:id==='mode'?'dhcp':''});
  return nodes.get(id)
 }
 const alerts=[];const context=vm.createContext({document:{getElementById:node,createElement:element,execCommand:legacyCopy},navigator:{clipboard},fetch,setInterval(){},confirm:()=>true,alert:x=>alerts.push(x)});vm.runInContext(js,context);return {context,node,alerts,html};
}
const tick=()=>new Promise(setImmediate);
let current={ap_name:'vietphuong esp-A123',ap:false,error:0,connected:false,pending:false,ip:''};
const sent=[];
let scans=0, closeCalls=0, rejectFinish=true, statusFails=false;
const copied=[];
const s=page('src/setup_portal.c',async(url,options)=>{
 if(url.endsWith('/status')){
   if(statusFails)throw Error('Wi-Fi channel switch');
   return {json:async()=>current};
 }
 if(url.endsWith('/finish')){
   closeCalls++;
   assert.equal(options.method,'POST');
   assert.deepEqual(JSON.parse(options.body),{finish:true});
   return {ok:!rejectFinish,json:async()=>({message:rejectFinish?'ESP chưa sẵn sàng':'Đã hoàn tất'})};
 }
 if(url.endsWith('/scan')){
   scans++;
   return {ok:true,json:async()=>({networks:[{ssid:'Weak',rssi:-81,channel:1},{ssid:'<img src=x onerror=alert(1)>',rssi:-42,channel:6},{ssid:'Weak',rssi:-50,channel:11},{ssid:'5 GHz',rssi:-25,channel:36}]})};
 }
 sent.push(JSON.parse(options.body));
 return {ok:true,json:async()=>({message:'connecting'})};
},{clipboard:{writeText:async ip=>copied.push(ip)}});
await tick();
assert.equal(scans,0);
assert.equal(s.node('save').disabled,true);
assert.match(s.node('info').textContent,/Giữ BOOT 5 giây/);
current.ap=true;
await s.context.poll();
await tick();
assert.equal(scans,1);
assert.equal(s.node('networks').children.length,3);
assert.equal(s.node('networks').children[1].textContent,'<img src=x onerror=alert(1)> (-42 dBm) · Sóng mạnh');
assert.equal(s.node('save').disabled,false);
assert.equal(s.node('static-fields').hidden,true);
assert.equal(s.node('static-fields').disabled,true);
s.node('ssid').value='Home';
s.node('password').value='example123';
await s.node('form').onsubmit({preventDefault(){}});
assert.deepEqual(sent[0],{ssid:'Home',password:'example123',mode:'dhcp'});
statusFails=true;
await s.context.poll();
assert.match(s.node('status').textContent,/192\.168\.4\.1\/setup/);
statusFails=false;
current={...current,connected:true,pending:true,ip:'192.168.10.44'};
await s.context.poll();
assert.equal(s.node('result').children.length,0,'must wait for settings to be saved');
current={...current,pending:false,awaiting_finish:true,
 network:{ip:'192.168.10.44',mask:'255.255.255.0',gateway:'192.168.10.1',dns:'192.168.10.1'}};
await s.context.poll();
const [label,copy,,finish,print,fixed]=s.node('result').children;
assert.equal(label.children[0].value,'192.168.10.44');
assert.equal(label.children[0].readOnly,true);
assert.equal(print.href,'http://192.168.10.44/');
assert.equal(fixed.href,'http://192.168.10.44/network');
assert.equal(print.hidden,true);
assert.equal(s.node('password').value,'');
await copy.onclick();
assert.deepEqual(copied,['192.168.10.44']);
assert.equal(closeCalls,0,'copying does not close the hotspot');
await finish.onclick();
assert.match(s.node('status').textContent,/Chưa đóng/);
assert.equal(finish.disabled,false);
rejectFinish=false;
await finish.onclick();
assert.equal(closeCalls,2);
assert.equal(print.hidden,false);
assert.match(s.node('status').textContent,/Đã hoàn tất/);

const reopened=page('src/setup_portal.c',async(url)=>{
 assert.equal(url,'/api/setup/status');
 return {json:async()=>current};
});
await tick();
const [reopenedLabel,reopenedCopy,reopenedNote,reopenedFinish]=reopened.node('result').children;
assert.equal(reopenedLabel.children[0].value,'192.168.10.44','reopen on hotspot after losing the browser window');
assert.equal(reopenedFinish.hidden,false);
await reopenedCopy.onclick();
assert.equal(reopenedLabel.children[0].selected,true,'HTTP fallback selects the IP');
assert.match(reopenedNote.textContent,/Chạm giữ/);
reopened.node('mode').value='static';
reopened.node('mode').onchange();
assert.equal(reopened.node('ip').value,'192.168.10.44');
assert.equal(reopened.node('mask').value,'255.255.255.0');

let newStatus={ap:true,connected:false,pending:false};
const staticPosts=[];
const first=page('src/setup_portal.c',async(url,options)=>{
 if(url.endsWith('/status'))return {json:async()=>newStatus};
 if(url.endsWith('/scan'))return {ok:true,json:async()=>({networks:[]})};
 staticPosts.push(JSON.parse(options.body));
 return {ok:true,json:async()=>({message:'connecting'})};
});
await tick();
first.node('mode').value='static';
first.node('mode').onchange();
assert.equal(first.node('static-fields').hidden,false);
assert.equal(first.node('static-fields').disabled,false);
assert.equal(first.node('ip').value,'','new boards do not invent a LAN address');
first.node('ssid').value='Home';
for(const [key,value] of Object.entries({...current.network,ip:'192.168.10.55'}))first.node(key).value=value;
await first.node('form').onsubmit({preventDefault(){}});
assert.deepEqual(staticPosts,[{ssid:'Home',password:'',mode:'static',...current.network,ip:'192.168.10.55'}]);
newStatus={...newStatus,error:3};
await first.context.poll();
assert.match(first.node('status').textContent,/Chưa kết nối/);
assert.equal(first.node('save').disabled,false);
assert.equal(first.node('ip').value,'192.168.10.55');

// Existing customers must scan and change networks through the current LAN,
// with no setup hotspot or physical BOOT step.
let lanBusy=false, lanScans=0, failScan=false;
const lanPosts=[];
const lan=page('src/setup_portal.c',async(url,options)=>{
 if(url.endsWith('/status'))return {json:async()=>({ap:false,connected:true,pending:false,busy:lanBusy})};
 if(url.endsWith('/scan')){
  lanScans++;
  return {ok:!failScan,json:async()=>failScan?{message:'scan failed'}:{networks:[{ssid:'New Wi-Fi',rssi:-40,channel:6}]}};
 }
 lanPosts.push(JSON.parse(options.body));
 return {ok:true,json:async()=>({message:'connecting'})};
});
await tick();
assert.equal(lanScans,1,'LAN page must scan automatically');
assert.equal(lan.node('save').disabled,false);
await lan.context.poll();
await lan.context.poll();
assert.equal(lanScans,1,'status polling must not restart scans or clear connected state');
failScan=true;
await lan.node('scan').onclick();
assert.match(lan.node('status').textContent,/scan failed/);
assert.equal(lan.node('scan').disabled,false,'failed scans remain retryable');
failScan=false;
await lan.node('scan').onclick();
assert.equal(lan.node('networks').children[1].value,'New Wi-Fi');
lanBusy=true;
await lan.context.poll();
assert.equal(lan.node('scan').disabled,true);
assert.equal(lan.node('save').disabled,true);
const previous=lanScans;
await lan.node('scan').onclick();
assert.equal(lanScans,previous,'printing must block scan');
lanBusy=false;
await lan.context.poll();
lan.node('ssid').value='New Wi-Fi';
lan.node('password').value='newsecret123';
await lan.node('form').onsubmit({preventDefault(){}});
assert.deepEqual(lanPosts,[{ssid:'New Wi-Fi',password:'newsecret123',mode:'dhcp'}]);
assert.match(lan.node('status').textContent,/Wi-Fi cũ/);
assert.equal(lan.node('save').disabled,true,'prevent duplicate submissions during handover');

const networkCalls=[];
const network=page('src/network_settings.c',async(url,options)=>{
 assert.equal(url,'/api/network');
 if(options?.method==='POST'){
   networkCalls.push(JSON.parse(options.body));
   return {ok:true,json:async()=>({message:'saved',url:'http://192.168.10.55/'})};
 }
 return {ok:true,json:async()=>({mode:'dhcp',current:'192.168.10.44'})};
});
await tick();
assert.match(network.html,/Đổi Wi-Fi/);
assert.match(network.html,/<input id=ip/);
assert.equal(network.node('fixed-fields').hidden,true);
assert.match(network.node('current').textContent,/192\.168\.10\.44/);
network.node('mode').value='static';
network.node('mode').onchange();
assert.equal(network.node('fixed-fields').hidden,false);
assert.equal(network.node('ip').value,'192.168.10.44');
assert.equal(network.node('ip').disabled,false);
network.node('ip').value='';
network.node('ip').oninput();
assert.equal(network.node('save').disabled,true);
network.node('ip').value='192.168.10.55';
network.node('ip').oninput();
network.node('mode').value='dhcp';
network.node('mode').onchange();
network.node('mode').value='static';
network.node('mode').onchange();
assert.equal(network.node('ip').value,'192.168.10.55','mode toggle keeps the edited IP');
await network.node('form').onsubmit({preventDefault(){}});
assert.deepEqual(networkCalls,[{mode:'static',ip:'192.168.10.55'}]);
assert.equal(network.node('status').children[0].href,'http://192.168.10.55/');

const stored=page('src/network_settings.c',async()=>({ok:true,json:async()=>({
  mode:'static',ip:'192.168.10.55',current:'192.168.10.55'
})}));
await tick();
assert.equal(stored.node('ip').value,'192.168.10.55');
assert.equal(stored.node('ip').disabled,false);

const offline=page('src/network_settings.c',async()=>({ok:true,json:async()=>({mode:'dhcp',current:''})}));
await tick();
offline.node('mode').value='static';
offline.node('mode').onchange();
assert.equal(offline.node('save').disabled,true);

const calls=[];const u=page('src/cloud_update.c',async(url,options)=>{
 if(options?.method==='POST'){calls.push(JSON.parse(options.body));return {ok:false,json:async()=>({message:'BOOT 5 seconds required'})};}
 return {json:async()=>({current:'0.8.0',profile:'hp',latest:'0.9.0',available:true,busy:false,state:'checked',message:'new',progress:0})};
});
await tick();assert.equal(u.node('install').disabled,false);await u.node('install').onclick();await tick();assert.deepEqual(calls,[{action:'install'}]);assert.equal(u.alerts[0],'BOOT 5 seconds required');assert.match(s.html,/vietphuong esp/);assert.match(u.html,/leviethoaiphuong/);
console.log('Device pages: Wi-Fi discovery, credentials over DHCP, prefilled and editable static IP, and OTA confirmation passed');
