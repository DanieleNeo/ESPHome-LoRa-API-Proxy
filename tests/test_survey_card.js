const fs=require('fs'),vm=require('vm'),assert=require('assert');
const context=vm.createContext({HTMLElement:class{},customElements:{get(){},define(){}}});
vm.runInContext(fs.readFileSync(require('path').join(__dirname,'../frontend/lora-survey-card.js'),'utf8'),context);
const chunks=['1234:1:868250:50:3:c8c8c800c8c8c800c8c8c800',...Array(5).fill('1234:1:868400:50:0:')];
let x=context.decodeLoRaSurvey(chunks);assert(x.bins.length===3&&x.bins[0].mean===-100&&x.bins[2].f===868.35);
assert(!context.decodeLoRaSurvey([chunks[0],...Array(5).fill('1234:2:868400:50:0:')]));assert(!context.decodeLoRaSurvey(chunks.slice(0,5)));assert(!context.decodeLoRaSurvey([chunks[0],...Array(5).fill('5678:1:868400:50:0:')]));
assert(!context.decodeLoRaSurvey(['1234:1:868250:50:1:c8c8c8ff',...Array(5).fill('1234:1:868300:50:0:')]));
console.log('PASS: coherent chunk parsing, dBm conversion, rejects missing/mixed sweeps and invalid occupancy');
