import test from 'node:test';import assert from 'node:assert/strict';
import {lookupModel,profiles,p100xModels} from '../compatibility-data.js';
test('customer model lookup resolves groups, rejects unsupported and unknown near names',()=>{
 for(const [model,profile] of [['P1002','hp_p100x'],['P1005','hp_p100x'],['P1006','hp'],['P1007','hp_p100x'],['P1008','hp_p1008'],['P1009','hp_p100x'],['Canon LBP2900','canon'],['LBP6000','lbp6000'],['LBP6018','lbp6000'],['LBP6200','lbp6200'],['LBP6200d','lbp6200'],['LBP3010','lbp3010'],['LBP3018','lbp3010'],['LBP3050','lbp3010'],['LBP3100','lbp3010'],['LBP3108','lbp3010'],['LBP3150','lbp3010'],['LBP3300','lbp3300'],['LBP6300dn','lbp6300'],['LBP6030','lbp6030'],['LBP6030B','lbp6030'],['LBP6030w','lbp6030'],['MP280','pixma'],['Canon MG2500 series','pixma'],['P2015','standard']])assert.equal(lookupModel(model).profile,profile);
 for(const m of ['LBP6230dn','LBP151dw'])assert.equal(lookupModel(m).unsupported,true);
 for(const m of ['P1008w','LBP3310','LBP6040','LBP2900B','MP288','Canon G2010'])assert.equal(lookupModel(m).unknown,true);
 for(const m of ['HL-1201','1020','P1003','P1004']){const found=lookupModel(m);assert.equal(found.research,true);assert.equal(found.profile,undefined);}
 assert.equal(profiles.pixma.models.length,23);
 assert.equal(lookupModel('P1001').unknown,true);
 assert.deepEqual(profiles.hp_p100x.models,['P1002','P1005','P1006','P1007','P1008','P1009'].map(m=>'HP LaserJet '+m));
});
test('HP P100x catalog distinguishes known USB ids, conditional matches and pending models',()=>{
 assert.deepEqual(p100xModels.map(({model,usb,checkUsb})=>[model,usb??null,Boolean(checkUsb)]),[
  ['P1002','03F0:3D17',true], ['P1003',null,false], ['P1004',null,false],
  ['P1005','03F0:3D17',false], ['P1006','03F0:3E17',false], ['P1007','03F0:4817',false],
  ['P1008','03F0:4917',false], ['P1009','03F0:3E17',true],
 ]);
});
test('public PIXMA model list matches actual compiled driver families',async()=>{
 const {readFile}=await import('node:fs/promises');const code=await readFile(new URL('../../components/printers/canon_pixma.c',import.meta.url),'utf8');
 const actual=[...code.matchAll(/CANON_PIXMA\(canon_\w+, "[^"]+", "([^"]+)"/g)].map(m=>'Canon '+m[1]);
 assert.deepEqual(profiles.pixma.models,actual);
});

test('public installer offers online flashing without ZIP or offline download links',async()=>{
 const {readFile}=await import('node:fs/promises');
 const html=await readFile(new URL('../index.html',import.meta.url),'utf8');
 assert.doesNotMatch(html,/href=["'][^"']*(?:\.zip|downloads\/)/i);
 assert.doesNotMatch(html,/Tải bộ nạp offline/);
 assert.match(html,/option value="hp_p100x"/);
 assert.match(html,/data-feedback-profile="hp_p100x"/);
 assert.match(profiles.hp_p100x.note,/cần xác nhận/);
 for(const profile of ['lbp6000','lbp6200','lbp3010','lbp3300','lbp6300']) {
  assert.match(html,new RegExp('option value="'+profile+'"'));
  assert.match(html,new RegExp('data-feedback-profile="'+profile+'"'));
  assert.match(profiles[profile].note,/chưa (?:thử|xác nhận)/);
 }
});
