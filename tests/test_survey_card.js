const fs=require('fs'),vm=require('vm'),assert=require('assert');
let Card;
const context=vm.createContext({HTMLElement:class{querySelector(id){this.mock=this.mock||{};return this.mock[id]||(this.mock[id]={});}},customElements:{get(){},define(name,cls){if(name==='lora-survey-card')Card=cls;}}});
vm.runInContext(fs.readFileSync(require('path').join(__dirname,'../frontend/lora-spectrum-card.js'),'utf8'),context);
const chunks=['1234:1:868250:50:3:c8c8c800c8c8c800c8c8c800',...Array(5).fill('1234:1:868400:50:0:')];
let x=context.decodeLoRaSurvey(chunks);assert(x.bins.length===3&&x.bins[0].mean===-100&&x.bins[2].f===868.35);
assert(!context.decodeLoRaSurvey([chunks[0],...Array(5).fill('1234:2:868400:50:0:')]));assert(!context.decodeLoRaSurvey(chunks.slice(0,5)));assert(!context.decodeLoRaSurvey([chunks[0],...Array(5).fill('5678:1:868400:50:0:')]));
assert(!context.decodeLoRaSurvey(['1234:1:868250:50:1:c8c8c8ff',...Array(5).fill('1234:1:868300:50:0:')]));
console.log('PASS: coherent chunk parsing, dBm conversion, rejects missing/mixed sweeps and invalid occupancy');

const hold=['1234:1:868250:50:3:c0bfc8','1234:1:868400:50:0:'];
assert.deepStrictEqual(Array.from(context.decodeLoRaHold(hold,x)),[-96,-95.5,-100]);
assert(!context.decodeLoRaHold([hold[0],hold[1].replace('1234:1:','1234:2:')],x));
assert(!context.decodeLoRaHold([hold[0].replace('c0bfc8','c0bfd0'),hold[1]],x));
console.log('PASS: authoritative session Max Hold decoding, frame coherence and peak validation');

const report='Meshtastic Medium Fast candidate | 869525 kHz / SF9 / BW 250000 Hz / CR4/5 | observed 15 s | RX 5 | preamble 11 | header 5 | errors 1 | peak -93.0 dBm';
const result=context.decodeSiteResult(report,3);
assert(result.khz===869525&&result.seconds===15&&result.rx===5&&result.peak===-93&&result.errors===1);
assert(!context.decodeSiteResult(report,2));
assert(!context.decodeSiteResult('Not measured',3));
assert(!context.decodeSiteResult(report.replace('869525','999999'),3));
assert(!context.decodeSiteResult(report.replace('-93.0','-130.0'),3));
assert(context.decodeSiteResult(report.replace('-93.0 dBm','n/a'),3).peak===null);
assert(context.siteVisit('Monitor - site survey 2/2; Meshtastic Medium Fast candidate').completed===8);
assert(context.siteVisit('Monitor - site survey 2/2; MeshCore Narrow candidate').completed===9);
assert(!context.siteVisit('Monitor - site survey waiting for radio'));
assert(!context.siteVisit('Monitor - site survey 3/2; Proxy PHY'));
assert(context.siteBars(null)===0&&context.siteBars(-93)===2&&context.siteBars(-65)===4);
console.log('PASS: Site Survey result validation, missing RSSI, actual visit index and relative display levels');

const extended=report+' | slot 4 | Meshtastic 3 / other 1 / unread 1';
assert(context.decodeSiteResult(extended,3).matched===3);
assert(!context.decodeSiteResult(extended,2));
assert(!context.decodeSiteResult(extended.replace('other 1','other 2'),3));
assert(context.decodeSiteResult(extended.replace('Meshtastic Medium Fast candidate','Custom Fast'),3).name==='Custom Fast');
assert(context.siteVisit('Monitor - site survey 2/2; Custom Fast; slot 4').completed===8);
assert(!context.siteVisit('Monitor - site survey 2/2; Custom Fast; slot 6'));
console.log('PASS: alpha2 structural evidence, legacy reports, custom names, slot progress, inconsistent counts rejected');
