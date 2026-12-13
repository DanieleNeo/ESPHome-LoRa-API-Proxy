/* Lovelace card for standalone and shared passive RSSI surveys. No external dependencies. */
function decodeLoRaSurvey(states) {
  if (!Array.isArray(states) || states.length !== 6) return null;
  let boot, seq, step, first, bins = [];
  for (const state of states) {
    const m = /^(\d+):(\d+):(\d+):(\d+):(\d+):([0-9a-f]*)$/.exec(state || '');
    if (!m) return null;
    const [btag,s,f,delta,n] = m.slice(1,6).map(Number), hex=m[6];
    if (!Number.isSafeInteger(btag)||btag<1||btag>0xffffffff||!Number.isSafeInteger(s) || s < 1 || s > 0xffffffff || n > 24 || delta < 25 || delta > 500 || hex.length !== n*8) return null;
    if (seq === undefined) { boot=btag;seq=s;step=delta;first=f; }
    if (btag!==boot || s !== seq || delta !== step || f !== first+bins.length*step || (n && bins.length % 24)) return null;
    for (let i=0;i<n;i++) {
      const a=Array.from({length:4},(_,j)=>parseInt(hex.slice(i*8+j*2,i*8+j*2+2),16));
      if (a[3]>100 || a[1]>a[0]) return null;
      bins.push({f:(f+i*step)/1000,mean:-a[0]/2,peak:-a[1]/2,floor:-a[2]/2,occupancy:a[3]});
    }
  }
  if (!bins.length || first<863000 || first+(bins.length-1)*step>870000) return null;
  return {boot,seq,first,step,bins};
}
// Max Hold is accumulated by the gateway across unpublished sweeps. Both
// chunks must match the complete measurement frame before being accepted.
function decodeLoRaHold(states, frame) {
  if (!frame || !Array.isArray(states) || states.length !== 2) return null;
  const hold=[];
  for (const state of states) {
    const m=/^(\d+):(\d+):(\d+):(\d+):(\d+):([0-9a-f]*)$/.exec(state||'');
    if (!m) return null;
    const [boot,seq,first,step,n]=m.slice(1,6).map(Number);
    if (boot!==frame.boot||seq!==frame.seq||first!==frame.first+hold.length*frame.step||step!==frame.step||n>72||m[6].length!==n*2||n&&hold.length%72) return null;
    for(let i=0;i<n;i++)hold.push(-parseInt(m[6].slice(i*2,i*2+2),16)/2);
  }
  if(hold.length!==frame.bins.length||hold.some((v,i)=>v<frame.bins[i].peak))return null;
  return hold;
}
class LoRaSurveyCard extends HTMLElement {
  setConfig(config) {
    if (!Array.isArray(config.entities) || config.entities.length!==6) throw new Error('Provide exactly six ordered survey chunk entities');
    this.config=config;this.history=[];this.hold=[];this.lastKey='';this.mode='mean';this.zoom='all';this.frameTimes=[];this.lastHoldKey='';this.frame=null;
    this.innerHTML=`<ha-card><div style="padding:16px;display:grid;gap:12px">
      <div style="font-size:18px;font-weight:600">LoRa Spectrum Survey</div>
      <div id="status" style="font-size:13px;color:var(--secondary-text-color)">Waiting for complete sweep</div>
      <div style="display:flex;flex-wrap:wrap;gap:8px;align-items:center">
        <button id="start">Start</button><button id="single" hidden>Single sweep</button><button id="stop">Stop</button>
        <select id="mode" aria-label="Trace"><option value="mean">Average</option><option value="peak">Peak</option><option value="floor">Noise floor (P10)</option><option value="hold">Max Hold</option><option value="occupancy">Occupancy %</option></select>
        <select id="zoom" aria-label="Display frequency range"><option value="all">Full sweep</option><option value="868:870">868–870 MHz</option><option value="868:868.6">868–868.6 MHz</option><option value="869.4:869.65">869.4–869.65 MHz</option></select>
        <button id="clear">Clear history</button><button id="csv">CSV</button>
      </div>
      <canvas id="spectrum" width="900" height="320" style="width:100%;height:auto" aria-label="Spectrum"></canvas>
      <div style="font-size:13px;color:var(--secondary-text-color)">Waterfall · latest sweep at top · peak RSSI (−127.5 to −60 dBm)</div>
      <canvas id="waterfall" width="900" height="240" style="width:100%;height:auto" aria-label="Waterfall"></canvas>
      <div style="font-size:12px;color:var(--secondary-text-color)">Sequential RSSI sampling, not simultaneous IQ acquisition. Occupancy is the fraction of samples over the configured threshold.</div>
      </div></ha-card>`;
    const q=id=>this.querySelector('#'+id);this.q=q;
    q('start').onclick=()=>this.press(config.start);q('stop').onclick=()=>this.press(config.stop);
    q('single').hidden=!config.single;q('single').onclick=()=>this.press(config.single);
    if(config.single)q('start').textContent='Start monitor';
    q('start').disabled=!config.start;q('stop').disabled=!config.stop;
    q('mode').onchange=e=>{this.mode=e.target.value;this.draw();};
    q('zoom').onchange=e=>{this.zoom=e.target.value;this.draw();};
    if(config.hold_entities)q('clear').title='Clear browser waterfall only; gateway Max Hold resets at next Start';
    q('clear').onclick=()=>{this.history=[];if(!config.hold_entities)this.hold=this.frame?this.frame.bins.map(b=>b.peak):[];this.draw();};
    q('csv').onclick=()=>this.exportCsv();
  }
  getCardSize(){return 6;}
  press(entity){if(entity&&this._hass)this._hass.callService('button','press',{entity_id:entity});}
  set hass(hass) {
    this._hass=hass;if(!this.config||!this.q)return;
    const raw=this.config.entities.map(id=>hass.states[id]?.state||'');
    const key=raw.join('|'), frame=key===this.lastKey?this.frame:decodeLoRaSurvey(raw);
    const stat=this.config.status?hass.states[this.config.status]?.state:'';
    if(!frame){this.q('status').textContent=`${stat||'Waiting'} · Waiting for coherent sweep (missing, unavailable or mixed chunks)`;return;}
    if(key!==this.lastKey){
      if(!this.frame||this.frame.boot!==frame.boot||this.frame.first!==frame.first||this.frame.step!==frame.step||this.frame.bins.length!==frame.bins.length||frame.seq<this.frame.seq){this.history=[];this.hold=[];this.frameTimes=[];}
      this.frame=frame;this.lastKey=key;this.history.unshift(frame);this.history.length=Math.min(60,this.history.length);
      this.hold=frame.bins.map((b,i)=>Math.max(b.peak,this.config.hold_entities?-127.5:(this.hold[i]??-127.5)));
      const now=Date.now();if(this.frameTimes.length&&now-this.frameTimes[this.frameTimes.length-1]>5000)this.frameTimes=[];this.frameTimes.push(now);if(this.frameTimes.length>12)this.frameTimes.shift();this.draw();
    }
    if(this.config.hold_entities){
      const states=this.config.hold_entities.map(id=>hass.states[id]?.state||''), holdKey=states.join('|');
      if(holdKey!==this.lastHoldKey){const hold=decodeLoRaHold(states,frame);if(hold){this.hold=hold;this.lastHoldKey=holdKey;this.draw();}}
    }
    const t=this.frameTimes, rate=t.length>1&&t[t.length-1]>t[0]&&Date.now()-t[t.length-1]<5000?((t.length-1)*1000/(t[t.length-1]-t[0])).toFixed(2):'—';
    const perf=this.config.performance?hass.states[this.config.performance]?.state:'';
    this.q('status').textContent=`${stat||'Last complete sweep'} · #${frame.seq} · ${frame.bins.length} bins · ${frame.step} kHz step · ${rate} received FPS${perf?' · '+perf:''}`;
  }
  draw(){
    if(!this.q)return;
    const cv=this.q('spectrum'), c=cv.getContext('2d'), w=cv.width,h=cv.height;
    const wf=this.q('waterfall'), t=wf.getContext('2d');c.clearRect(0,0,w,h);t.clearRect(0,0,wf.width,wf.height);if(!this.frame)return;
    const style=getComputedStyle(this), fg=style.getPropertyValue('--primary-text-color').trim()||'#888', axis=style.getPropertyValue('--divider-color').trim()||'#8885';
    const all=this.frame.bins, range=this.zoom==='all'?null:this.zoom.split(':').map(Number);
    const indices=all.map((b,i)=>i).filter(i=>!range||(all[i].f>=range[0]&&all[i].f<=range[1]));
    if(!indices.length){c.fillStyle=fg;c.fillText('No acquired bins in selected range',20,30);return;}
    const bins=indices.map(i=>all[i]), l=62,r=18,top=15,bot=35,W=w-l-r,H=h-top-bot,occ=this.mode==='occupancy';
    const low=occ?0:-130, high=occ?100:Math.min(0,Math.max(-60,10*Math.ceil(Math.max(...bins.map((b,i)=>this.mode==='hold'?this.hold[indices[i]]:b[this.mode]))/10)+10));
    const x=i=>l+(bins.length===1?W/2:i*W/(bins.length-1)), y=v=>top+H*(1-Math.max(0,Math.min(1,(v-low)/(high-low))));
    c.font='14px sans-serif';c.fillStyle=fg;c.strokeStyle=axis;c.textAlign='right';
    for(let v=occ?0:-130;v<=high;v+=occ?20:10){c.beginPath();c.moveTo(l,y(v));c.lineTo(w-r,y(v));c.stroke();c.fillText(String(v),l-8,y(v)+5);}
    c.textAlign='center';const ticks=Math.min(7,Math.max(1,bins.length-1));for(let j=0;j<=ticks;j++){const i=Math.round(j*(bins.length-1)/ticks);c.fillText(bins[i].f.toFixed(3),x(i),h-15);if(bins.length===1)break;}
    c.strokeStyle='#35a2da';c.lineWidth=2;c.beginPath();bins.forEach((b,i)=>{const v=this.mode==='hold'?this.hold[indices[i]]:b[this.mode];if(i)c.lineTo(x(i),y(v));else c.moveTo(x(i),y(v));});c.stroke();
    c.fillStyle=fg;c.textAlign='left';c.fillText(occ?'%':'dBm',4,13);c.textAlign='center';c.fillText('MHz',l+W/2,h-1);
    t.fillStyle='#101827';t.fillRect(0,0,wf.width,wf.height);const bw=(wf.width-l-r)/bins.length,bh=wf.height/60;
    this.history.forEach((frame,row)=>indices.forEach((index,i)=>{const b=frame.bins[index];const a=Math.max(0,Math.min(1,(b.peak+127.5)/67.5));t.fillStyle=`hsl(${240-240*a} 90% ${15+40*a}%)`;t.fillRect(l+i*bw,row*bh,bw+0.25,bh);}));
  }
  exportCsv(){if(!this.frame)return;const rows=['frequency_mhz,mean_dbm,peak_dbm,p10_dbm,occupancy_percent,max_hold_dbm',...this.frame.bins.map((b,i)=>[b.f,b.mean,b.peak,b.floor,b.occupancy,this.hold[i]].join(','))];const url=URL.createObjectURL(new Blob([rows.join('\n')],{type:'text/csv'}));const a=document.createElement('a');a.href=url;a.download=`lora-survey-${this.frame.seq}.csv`;a.click();URL.revokeObjectURL(url);}
}
if(!customElements.get('lora-survey-card'))customElements.define('lora-survey-card',LoRaSurveyCard);
