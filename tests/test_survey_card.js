const fs=require('fs'),vm=require('vm'),assert=require('assert');
let Card;
const context=vm.createContext({HTMLElement:class{querySelector(id){this.mock=this.mock||{};return this.mock[id]||(this.mock[id]={});}},customElements:{get(){},define(name,cls){if(name==='lora-survey-card')Card=cls;}}});
vm.runInContext(fs.readFileSync(require('path').join(__dirname,'../frontend/lora-survey-card.js'),'utf8'),context);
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
