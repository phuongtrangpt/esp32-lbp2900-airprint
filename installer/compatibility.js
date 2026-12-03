import {selectProfile} from './workspace.js';
import {profiles,excluded,underResearch,lookupModel,p100xModels} from './compatibility-data.js';
const select=document.querySelector('#printer-model');
const note=document.querySelector('#compatibility-note');
const feedback=document.querySelectorAll('[data-feedback-profile]');
function update(){
 note.textContent=profiles[select.value]?.note||'';
 for(const panel of feedback)panel.hidden=panel.dataset.feedbackProfile!==select.value;
}
select.addEventListener('change',update);queueMicrotask(update);
const list=document.querySelector('#known-models');
for(const model of new Set([...Object.values(profiles).flatMap(p=>p.models),...excluded,...underResearch])){const option=document.createElement('option');option.value=model;list.append(option);}
const input=document.querySelector('#model-search'),result=document.querySelector('#model-result'),choose=document.querySelector('#choose-profile');
let found;
input.addEventListener('input',()=>{
 found=lookupModel(input.value);choose.hidden=true;
 if(!found){result.textContent='Nhập model trên vỏ máy, ví dụ: LBP2900, P1006, MP280, P2015.';return;}
 if(found.unsupported){result.textContent=`${found.model}: chưa hỗ trợ trong các bản hiện tại. Không chọn bản LBP2900 thay thế. Máy UFR II/UFR II LT hoặc chỉ PCL6 cần giải pháp driver khác.`;return;}
 if(found.research){
  result.textContent=/P100[34]$/.test(found.model)
    ? `${found.model}: đang thu thập mã USB. Vui lòng gửi Hardware Ids (VID/PID) để kiểm tra.`
    : `${found.model}: đang nghiên cứu driver, chưa có firmware để tải.`;
  return;
 }
 if(found.unknown){result.textContent='Chưa có tên này trong danh sách. Không tự chọn bản gần giống. Kiểm tra đúng model hoặc liên hệ hỗ trợ trước khi mua mạch.';return;}
 const usbMatch=p100xModels.find(({model,checkUsb})=>checkUsb && found.model===`HP LaserJet ${model}`);
 result.textContent=`${found.model} → ${found.info.label}. ${usbMatch ? `Điều kiện thử: mã USB ${usbMatch.usb}. ` : ''}${found.info.note}`;
 choose.textContent=`Chọn bản ${found.info.label}`;choose.hidden=false;
});
choose.addEventListener('click',()=>{if(found?.profile)selectProfile(found.profile);});
function p100xTable(){
 const table=document.createElement('table');
 table.className='p100x-table';
 table.setAttribute('aria-label','Danh sách thử nghiệm HP LaserJet P1000');
 const headers=table.createTHead().insertRow();
 for(const label of ['Model','Mã USB','Trạng thái']){
  const cell=document.createElement('th');
  cell.scope='col';
  cell.textContent=label;
  headers.append(cell);
 }
 const body=table.createTBody();
 for(const {model,usb,checkUsb} of p100xModels){
  const row=body.insertRow();
  const name=document.createElement('th');
  name.scope='row';
  name.textContent=model;
  row.append(name);
  row.insertCell().textContent=usb || '—';
  const status=row.insertCell();
  status.textContent=checkUsb?'Thử nếu đúng mã':usb?'Có bản thử':'Chờ mã USB';
 }
 return table;
}

const groups=document.querySelector('#support-groups');
const brands=[['HP',['hp','hp_p1008','hp_p100x','standard']],['Canon',['canon','lbp6000','lbp6200','lbp3010','lbp3300','lbp6300','lbp6030','pixma']]];
for(const [brand,keys] of brands){
 const branch=document.createElement('details'),title=document.createElement('summary'),tree=document.createElement('ul');
 title.textContent=brand;tree.className='model-tree';branch.className='brand-branch';branch.open=true;
 for(const key of keys){
  const info=profiles[key],item=document.createElement('li'),row=document.createElement('details'),name=document.createElement('summary'),names=document.createElement('p'),note=document.createElement('p'),actions=document.createElement('div');
  name.textContent=key==='hp'?'LaserJet P1006 · Bản ổn định':info.label.replace(/^Canon |^HP /,'');names.textContent=info.models.join(' · ');note.textContent=info.note;actions.className='tree-actions';
  const add=(profile,text)=>{const button=document.createElement('button');button.type='button';button.className='outline-button';button.textContent=text;button.addEventListener('click',()=>selectProfile(profile));actions.append(button);};
  add(key,key==='hp'?'In trực tiếp · Chọn firmware':'Chọn firmware này');
  if(key==='hp'){const pc=document.createElement('p');pc.textContent='Print Connect: Windows xử lý tài liệu; cần cài phần mềm hỗ trợ riêng.';row.append(name,names,note,pc);add('hp_pc','Print Connect · Chọn firmware');}else if(key==='hp_p100x'){
   row.open=true;
   row.append(name,note,p100xTable());
  }else row.append(name,names,note);
  row.append(actions);item.append(row);tree.append(item);
 }
 branch.append(title,tree);
 groups.append(branch);
}
