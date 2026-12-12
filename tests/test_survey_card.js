const fs=require('fs'),vm=require('vm'),assert=require('assert');
let Card;
const context=vm.createContext({HTMLElement:class{querySelector(id){this.mock=this.mock||{};return this.mock[id]||(this.mock[id]={});}},customElements:{get(){},define(name,cls){if(name==='lora-survey-card')Card=cls;}}});
vm.runInContext(fs.readFileSync(require('path').join(__dirname,'../frontend/lora-survey-card.js'),'utf8'),context);
const chunks=['1234:1:868250:50:3:c8c8c800c8c8c800c8c8c800',...Array(5).fill('1234:1:868400:50:0:')];
let x=context.decodeLoRaSurvey(chunks);assert(x.bins.length===3&&x.bins[0].mean===-100&&x.bins[2].f===868.35);
assert(!context.decodeLoRaSurvey([chunks[0],...Array(5).fill('1234:2:868400:50:0:')]));assert(!context.decodeLoRaSurvey(chunks.slice(0,5)));assert(!context.decodeLoRaSurvey([chunks[0],...Array(5).fill('5678:1:868400:50:0:')]));
assert(!context.decodeLoRaSurvey(['1234:1:868250:50:1:c8c8c8ff',...Array(5).fill('1234:1:868300:50:0:')]));
console.log('PASS: coherent chunk parsing, dBm conversion, rejects missing/mixed sweeps and invalid occupancy');

const config={entities:Array.from({length:6},(_,i)=>'sensor.chunk_'+i),status:'sensor.status',start:'button.start',single:'button.single',stop:'button.stop'};
const card=new Card();card.setConfig(config);let calls=[];
card.hass={states:{'sensor.status':{state:'Monitor - spectrum; 8/141 bins; 280 s remaining'}},callService(...args){calls.push(args);}};
assert(card.q('status').textContent.includes('8/141 bins')&&!card.q('single').hidden&&card.q('start').textContent==='Start monitor');
card.q('start').onclick();card.q('single').onclick();card.q('stop').onclick();
assert.deepStrictEqual(calls.map(x=>x[2].entity_id),['button.start','button.single','button.stop']);
const standalone=new Card();standalone.setConfig({...config,single:undefined});assert(standalone.q('single').hidden);
console.log('PASS: shared card optional single sweep button, service wiring, live status before first frame and standalone compatibility');
