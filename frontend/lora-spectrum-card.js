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
// Frontend revision 0.5.3-alpha2. Stable DOM; no external dependencies.
const SURVEY_SETTINGS = [
  ['profile','Acquisition profile','select'], ['bandwidth','RX bandwidth','select'],
  ['first','Start frequency (MHz)','number',863000,870000,1000],
  ['last','End frequency (MHz)','number',863000,870000,1000],
  ['step','Step (kHz)','number',25,500,1],
  ['fps','Publication limit (FPS)','number',1,5,1],
  ['threshold','Occupancy threshold (dBm)','number',-127,-1,1],
  ['timeout','Safety timeout (s)','number',30,1800,1]
];
const SURVEY_PRESETS = {'full':[863000,870000,50], 'upper':[868000,870000,25], 'ism':[868000,868600,25], 'high':[869400,869650,25]};
// The site report is a PHY observation, not an authenticated network identity.
const SITE_NAMES=['Proxy PHY','Meshtastic Long Fast candidate','Meshtastic Medium Slow candidate','Meshtastic Medium Fast candidate','MeshCore Narrow candidate'];
const SITE_LABELS=['Proxy PHY','Meshtastic Long Fast','Meshtastic Medium Slow','Meshtastic Medium Fast','MeshCore Narrow'];
function decodeSiteResult(raw,index){
  const m=/^([^|]+) \| (\d+) kHz \/ SF(\d+) \/ BW (\d+) Hz \/ CR4\/(\d+) \| observed (\d+) s \| RX (\d+) \| preamble (\d+) \| header (\d+) \| errors (\d+) \| peak (n\/a|-?\d+(?:\.\d+)? dBm)(?: \| slot (\d+) \| (Generic|Proxy|Meshtastic|MeshCore) (\d+) \/ other (\d+) \/ unread (\d+))?$/.exec(raw||'');
  if(!m||(m[12]?Number(m[12])!==index+1||! /^[A-Za-z0-9][A-Za-z0-9 _.-]{0,35}$/.test(m[1]):m[1]!==SITE_NAMES[index]))return null;
  const [khz,sf,bw,cr,seconds,rx,preamble,header,errors]=m.slice(2,11).map(Number);
  const peak=m[11]==='n/a'?null:parseFloat(m[11]);
  if(![khz,sf,bw,cr,seconds,rx,preamble,header,errors].every(Number.isSafeInteger)||khz<863000||khz>870000||sf<5||sf>12||bw<=0||cr<5||cr>8||peak!==null&&(!Number.isFinite(peak)||peak< -127.5||peak>0))return null;
  const family=m[13]||null, matched=family?Number(m[14]):null, other=family?Number(m[15]):null, unread=family?Number(m[16]):null;
  if(family&&(![matched,other,unread].every(Number.isSafeInteger)||matched+other+unread!==rx||(family==='Generic'&&matched)))return null;
  return {name:m[1],khz,sf,bw,cr,seconds,rx,preamble,header,errors,peak,family,matched,other,unread};
}
function siteVisit(status){
  const m=/^Monitor - site survey (\d+)\/(\d+); ([^;]+?)(?:; slot (\d+))?$/.exec(status||'');
  if(!m)return null;
  const round=Number(m[1]),rounds=Number(m[2]),index=m[4]?Number(m[4])-1:SITE_NAMES.indexOf(m[3]);
  return index>=0&&index<SITE_NAMES.length&&round>=1&&round<=rounds&&rounds===2?{round,rounds,index,name:m[3],completed:(round-1)*SITE_NAMES.length+index,total:rounds*SITE_NAMES.length}:null;
}
// Absolute RSSI bins are indicative display levels, never link quality/SNR.
function siteBars(peak){return peak===null?0:peak>=-70?4:peak>=-90?3:peak>=-110?2:1;}
class LoRaSurveyCard extends HTMLElement {
  setConfig(config) {
    if (!Array.isArray(config.entities)||config.entities.length!==6) throw new Error('Provide exactly six ordered survey chunk entities');
    const signature=JSON.stringify(config);
    if(this.signature===signature&&this.q)return;
    this.signature=signature;this.config=config;this.frame=null;this.history=[];this.hold=[];this.lastKey='';this.rawKey='';this.lastHoldKey='';this.frameTimes=[];this.mode='mean';this.zoom='all';this.marker=null;this.draft={};this.actual={};this.applying=false;this.pending=false;this.message='';this.epoch=(this.epoch||0)+1;
    const root=this.shadowRoot||this.attachShadow({mode:'open'});
    root.innerHTML=`<style>
      :host{display:block;--lap-accent:var(--primary-color,#35a2da);--lap-fg:var(--primary-text-color,#e4e9f0);--lap-muted:var(--secondary-text-color,#a1aab8);--lap-border:var(--divider-color,#8593a333);--lap-panel:var(--card-background-color,#20242b);font-family:var(--paper-font-body1_-_font-family,inherit);color:var(--lap-fg)}
      *{box-sizing:border-box} [hidden]{display:none!important} ha-card{overflow:hidden} .shell{padding:16px;display:grid;gap:14px;min-width:0} .head,.section-head,.settings-head{display:flex;align-items:center;justify-content:space-between;gap:10px;min-width:0} h2,h3,p{margin:0} h2{font-size:19px;line-height:24px;font-weight:650} h3{font-size:14px;line-height:20px;font-weight:600} .muted{color:var(--lap-muted);font-size:12px;line-height:18px} .version{font-size:10px;white-space:nowrap;color:var(--lap-muted)}
      .status{display:grid;grid-template-columns: minmax(0,1fr) auto;gap:8px;align-items:center;min-height:26px} .status-text{overflow:hidden;white-space:nowrap;text-overflow:ellipsis;font-size:12px;color:var(--lap-muted)} .pill{border:1px solid var(--lap-border);border-radius:20px;padding:3px 9px;min-width:104px;text-align:center;font-size:11px;font-weight:600;white-space:nowrap} .pill[data-mode=monitor]{color:#089b86;border-color:#089b8680} .pill[data-mode=error]{color:#e67b67;border-color:#e67b6770}
      .actions{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:7px} button,select,input{font:inherit;font-size:13px;color:var(--lap-fg);border:1px solid var(--lap-border);border-radius:8px;background:var(--lap-panel);min-width:0;height:36px;padding:0 10px} button{cursor:pointer;font-weight:550;white-space:nowrap;overflow:hidden;text-overflow:ellipsis} button.primary{background:var(--lap-accent);color:var(--text-primary-color,#fff);border-color:transparent} button:disabled,select:disabled,input:disabled{opacity:.42;cursor:default} button:focus-visible,select:focus-visible,input:focus-visible{outline:2px solid var(--lap-accent);outline-offset:2px} button:hover:not(:disabled){filter:brightness(1.13)}
      .metrics{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:6px} .metric{border:1px solid var(--lap-border);border-radius:9px;padding:8px 9px;min-width:0} .metric small{display:block;color:var(--lap-muted);font-size:10px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis} .metric strong{display:block;font-size:16px;line-height:25px;font-weight:600;font-variant-numeric:tabular-nums;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
      .tools{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:6px} .tools label,.field{display:grid;gap:4px;min-width:0;font-size:11px;color:var(--lap-muted)} .tools select,.field input,.field select{width:100%} .chart{border:1px solid var(--lap-border);border-radius:10px;padding:10px 6px 6px;min-width:0} .chart .section-head{padding:0 6px 3px} canvas{display:block;width:100%;touch-action:pan-y} #spectrum{height:248px} #waterfall{height:190px} .marker{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:4px;padding:6px 6px 0;font-size:11px;font-variant-numeric:tabular-nums} .marker span{overflow:hidden;white-space:nowrap;text-overflow:ellipsis} .marker b{display:block;line-height:20px;font-size:13px;font-weight:600} .marker small{color:var(--lap-muted)} .legend{display:grid;grid-template-columns:auto minmax(0,1fr) auto;gap:8px;align-items:center;padding:2px 6px 4px;font-size:10px;color:var(--lap-muted)} .gradient{height:8px;border-radius:4px;background:linear-gradient(90deg,#111a36,#244c95,#079d9b,#9dcd4b,#ffd45a,#ef6244)}
      details{border:1px solid var(--lap-border);border-radius:10px;padding:0 11px} summary{padding:12px 0;cursor:pointer;font-size:14px;font-weight:600;list-style-position:inside} .settings{display:grid;gap:10px;padding-bottom:12px} .fields{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:9px} .presets{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:5px} .apply{display:grid;grid-template-columns:1fr 1fr;gap:6px} .notice{font-size:12px;line-height:18px;color:var(--lap-muted);min-height:36px;overflow-wrap:anywhere} .notice[data-error=true]{color:#e67b67} .footer{display:grid;grid-template-columns:1fr 1fr;gap:6px} .fine{font-size:11px;color:var(--lap-muted);line-height:16px}
      #site{container-type:inline-size} .site-panel{display:grid;gap:12px;padding-bottom:12px;min-width:0} .site-actions{display:grid;grid-template-columns: minmax(0,2fr) minmax(0,1fr);gap:7px}
      .site-scan{border:1px solid var(--lap-border);border-radius:10px;padding:12px;display:grid;gap:10px;background:color-mix(in srgb,var(--lap-accent) 4%,transparent)}
      .site-scan-top{display:grid;grid-template-columns:38px minmax(0,1fr) auto;align-items:center;gap:9px;min-height:44px}.site-radar{width:36px;height:36px;border:1px solid var(--lap-border);border-radius:50%;position:relative;overflow:hidden;color:var(--lap-muted);background:repeating-radial-gradient(circle,transparent 0 6px,currentColor 6.5px 7px,transparent 7.5px 10px)}.site-radar:before{content:'';position:absolute;inset:0;background:conic-gradient(from 0deg,transparent 0 270deg,currentColor 359deg);opacity:0}.site-radar:after{content:'';position:absolute;width:4px;height:4px;left:calc(50% - 2px);top:calc(50% - 2px);border-radius:50%;background:currentColor}.site-scan[data-active=true] .site-radar{color:var(--lap-accent)}.site-scan[data-active=true] .site-radar:before{opacity:.7;animation:site-rotate 1.8s linear infinite}@keyframes site-rotate{to{transform:rotate(360deg)}}
      .site-state{font-size:14px;font-weight:650;line-height:20px}.site-current{font-size:11px;color:var(--lap-muted);line-height:16px;min-height:32px;overflow-wrap:anywhere}.site-count{font-size:22px;font-variant-numeric:tabular-nums;font-weight:600;white-space:nowrap}.site-count small{display:block;color:var(--lap-muted);font-size:10px;font-weight:400;text-align:right}.site-track{display:grid;grid-template-columns:repeat(10,minmax(0,1fr));gap:4px;height:8px}.site-segment{border-radius:3px;background:var(--lap-border)}.site-segment[data-state=done]{background:#159a80}.site-segment[data-state=current]{background:var(--lap-accent);animation:site-pulse 1.2s ease-in-out infinite alternate}@keyframes site-pulse{to{opacity:.35}} .site-summary{min-height:32px;line-height:16px;overflow-wrap:anywhere}.site-notice{min-height:32px;line-height:16px;overflow-wrap:anywhere}
      .site-totals{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:6px}.site-totals .metric strong{font-size:19px}.site-toolbar{display:flex;align-items:center;justify-content:space-between;gap:8px;min-width:0}.site-toolbar label{font-size:11px;color:var(--lap-muted);display:flex;align-items:center;gap:5px}.site-toolbar select{max-width:145px;height:30px;font-size:12px}.site-table{border:1px solid var(--lap-border);border-radius:9px;overflow:hidden;min-width:0}.site-row{display:grid;grid-template-columns:minmax(0,2fr) minmax(74px,1fr) minmax(38px,.55fr) minmax(48px,.65fr);gap:4px 8px;padding:9px 10px;align-items:center;border-bottom:1px solid var(--lap-border);min-width:0;position:relative;font-variant-numeric:tabular-nums}.site-row:last-child{border-bottom:0}.site-row[data-current=true]{background:color-mix(in srgb,var(--lap-accent) 9%,transparent);box-shadow:inset 3px 0 var(--lap-accent)}.site-table-head{background:color-mix(in srgb,var(--lap-muted) 6%,transparent);color:var(--lap-muted);font-size:10px;padding-block:7px}.site-name{min-width:0}.site-name strong{display:block;font-size:13px;font-weight:650;line-height:18px;overflow-wrap:anywhere}.site-phy{font-size:11px;line-height:16px;color:var(--lap-muted);overflow-wrap:anywhere}.site-signal{display:flex;flex-direction:column;align-items:flex-start;gap:3px;white-space:nowrap;font-size:12px}.site-bars{display:flex;align-items:flex-end;gap:3px;height:18px;color:#169c80}.site-bars i{display:block;width:6px;background:var(--lap-border);border-radius:1px}.site-bars i:nth-child(1){height:5px}.site-bars i:nth-child(2){height:9px}.site-bars i:nth-child(3){height:13px}.site-bars i:nth-child(4){height:17px}.site-bars i[data-on=true]{background:currentColor}.site-bars[data-level='1']{color:#d39a43}.site-number{text-align:center;font-size:13px}.site-details{grid-column:1/-1;display:flex;align-items:center;flex-wrap:wrap;gap:4px 10px;font-size:10px;color:var(--lap-muted);line-height:16px}.site-tag{font-size:10px;font-weight:650;padding:1px 6px;border-radius:4px;border:1px solid var(--lap-border);white-space:nowrap}.site-tag[data-kind=rx]{color:#169c80;border-color:#169c8070}.site-tag[data-kind=activity],.site-tag[data-kind=errors]{color:#c68b32;border-color:#c68b3270}.site-tag[data-kind=errors]{color:#d96b5d;border-color:#d96b5d70}.site-list{display:flex;flex-direction:column}.site-legend{font-size:11px;color:var(--lap-muted);line-height:17px}
      @container(max-width:350px){.site-row{grid-template-columns:minmax(0,1fr) 72px 32px 42px;gap:4px;padding:8px 6px}.site-name strong{font-size:11px}.site-phy{font-size:10px}.site-signal{font-size:10px}.site-number{font-size:12px}.site-details{gap:3px 6px}.site-toolbar select{max-width:120px}.site-totals .metric strong{font-size:16px}}
      @media(prefers-reduced-motion:reduce){.site-scan[data-active=true] .site-radar:before,.site-segment[data-state=current]{animation:none}}
      @media(max-width:420px){.shell{padding:11px;gap:11px}button,select,input{padding:0 6px;font-size:12px}.metric{padding:6px}.metric strong{font-size:14px}.marker b{font-size:11px}h2{font-size:17px}}
    </style><ha-card><div class="shell">
      <div class="head"><h2>LoRa Spectrum Analyzer</h2><span class="version">0.5.3 · A2</span></div>
      <div class="status"><div id="status" class="status-text" title="">Waiting for gateway</div><span id="state" class="pill">Unknown</span></div>
      <div class="actions"><button class="primary" id="start">Start monitor</button><button id="single">Single sweep</button><button id="stop">Stop</button></div>
      <div class="metrics"><div class="metric"><small>Last acquisition</small><strong id="acq">—</strong></div><div class="metric"><small>Received FPS</small><strong id="rate">—</strong></div><div class="metric"><small>Sweep / bins</small><strong id="seq">—</strong></div></div>
      <div class="tools"><label>Trace<select id="mode"><option value="mean">Average</option><option value="peak">Peak</option><option value="floor">Noise floor</option><option value="hold">Max Hold</option><option value="occupancy">Occupancy</option></select></label><label>Display span<select id="zoom"><option value="all">Full sweep</option><option value="868:870">868–870</option><option value="868:868.6">868–868.6</option><option value="869.4:869.65">869.4–869.65</option></select></label><label>RSSI scale<select id="scale"><option value="-130:-60">−130 to −60</option><option value="-130:0">−130 to 0</option><option value="-125:-85">−125 to −85</option><option value="-120:-40">−120 to −40</option></select></label></div>
      <div class="chart"><div class="section-head"><h3>Spectrum</h3><span class="muted" id="span">Frequency (MHz)</span></div><canvas id="spectrum" aria-label="RSSI spectrum by frequency" tabindex="0"></canvas><div class="marker"><span><small>Marker MHz</small><b id="mf">—</b></span><span><small>Average dBm</small><b id="mm">—</b></span><span><small>Peak dBm</small><b id="mp">—</b></span><span><small>Hold dBm</small><b id="mh">—</b></span></div></div>
      <div class="chart"><div class="section-head"><h3>Waterfall</h3><span class="muted">Newest at top · Peak RSSI</span></div><canvas id="waterfall" aria-label="Waterfall frequency and time" tabindex="0"></canvas><div class="legend"><span>−127.5 dBm</span><div class="gradient"></div><span>−60 dBm</span></div></div>
      <details id="settings" open><summary>Acquisition settings</summary><div class="settings"><div class="presets"><button data-preset="full">863–870 MHz</button><button data-preset="upper">868–870 MHz</button><button data-preset="ism">868–868.6 MHz</button><button data-preset="high">869.4–869.65 MHz</button></div><div class="fields" id="fields"></div><div class="apply"><button id="discard">Discard changes</button><button id="apply" class="primary">Apply settings</button></div><div id="notice" class="notice" role="status"></div></div></details>
      <details id="site" hidden><summary>Site Survey · passive profile search</summary><div class="site-panel">
      <div class="site-actions"><button class="primary" id="site-start">Start Site Survey</button><button id="site-stop">Stop</button></div>
      <div class="site-scan" id="site-scan" data-active="false"><div class="site-scan-top"><div class="site-radar" aria-hidden="true"></div><div><div class="site-state" id="site-state">Not run</div><div class="site-current" id="site-current">Passive LoRa profile search</div></div><div class="site-count"><span id="site-count">—</span><small>visits done</small></div></div><div class="site-track" id="site-track" role="progressbar" aria-label="Completed survey visits" aria-valuemin="0" aria-valuemax="10"></div><div class="muted site-summary" id="site-summary" aria-live="polite">Not run</div></div>
      <div class="site-totals"><div class="metric"><small>Profiles with RX</small><strong id="site-detected">—</strong></div><div class="metric"><small>RX events</small><strong id="site-rx">—</strong></div><div class="metric"><small>Observed time</small><strong id="site-observed">—</strong></div></div>
      <div class="site-toolbar"><h3>Candidate profiles</h3><label>Sort <select id="site-sort" aria-label="Sort candidate profiles"><option value="plan">Scan order</option><option value="activity">RX events</option><option value="signal">Peak RSSI</option><option value="frequency">Frequency</option></select></label></div>
      <div class="site-table"><div class="site-row site-table-head"><span>Profile / PHY</span><span>Peak RSSI</span><span class="site-number">RX</span><span class="site-number">Time</span></div><div id="site-rows" class="site-list"></div></div>
      <div class="muted site-notice" id="site-notice" role="status"></div>
      <div class="site-legend">RX = reception without reported header/CRC error; Pre = preamble; HDR = valid header; Err = header/CRC error. Bars show absolute peak RSSI (not link quality). Results are candidate PHY observations, not confirmed network identities. Header matches are structural hints, not authenticated networks. No message bodies or node IDs are exported. RX only; spectrum frozen until survey ends.</div>
      </div></details>
      <details id="ota-section" hidden><summary>Firmware update · LoRa OTA</summary><lora-ota-panel id="ota-panel"></lora-ota-panel></details>
      <div class="footer"><button id="clear">Clear waterfall</button><button id="csv">Export CSV</button></div><div class="fine">Waterfall rows are received sweeps; time labels show their actual relative arrival times. Passive sequential RSSI, not simultaneous IQ. Occupancy is sampled, not regulatory airtime. Max Hold uses gateway session data when available; Clear waterfall does not reset gateway Max Hold.</div>
    </div></ha-card>`;
    this.q=id=>root.getElementById(id);const q=this.q;
    q('ota-section').hidden=!config.ota;if(config.ota)q('ota-panel').setConfig(config.ota);
    q('start').onclick=()=>this.command('start');q('single').onclick=()=>this.command('single');q('stop').onclick=()=>this.command('stop');q('single').hidden=!config.single;q('start').textContent=config.single?'Start monitor':'Start';
    q('mode').onchange=e=>{this.mode=e.target.value;this.scheduleDraw();};q('zoom').onchange=e=>{this.zoom=e.target.value;this.marker=null;this.scheduleDraw();};q('scale').onchange=()=>this.scheduleDraw();
    q('clear').onclick=()=>{this.history=[];if(!config.hold_entities)this.hold=this.frame?this.frame.bins.map(b=>b.peak):[];this.scheduleDraw();};q('csv').onclick=()=>this.exportCsv();
    q('site').hidden=!config.site?.start||!Array.isArray(config.site?.results)||config.site.results.length!==5;
    q('site-start').onclick=()=>this.command('site');q('site-stop').onclick=()=>this.command('stop');
    this.siteData=Array(5).fill(null);this.siteOrder='';this.siteProgress=null;this.siteRaw=[];this.siteRun=false;
    q('site-sort').onchange=()=>this.sortSite();
    for(let i=0;i<10;i++){const el=document.createElement('span');el.className='site-segment';el.id='site-seg-'+i;q('site-track').append(el);}
    for(let i=0;i<5;i++){const row=document.createElement('div');row.className='site-row';row.id='site-row-'+i;
      row.innerHTML=`<div class="site-name"><strong></strong><div class="site-phy" id="site-phy-${i}">—</div></div><div class="site-signal"><div class="site-bars" id="site-bars-${i}" aria-hidden="true"><i></i><i></i><i></i><i></i></div><span id="site-peak-${i}">—</span></div><span class="site-number" id="site-rx-${i}">—</span><span class="site-number" id="site-time-${i}">—</span><div class="site-details"><span class="site-tag" id="site-tag-${i}">Not measured</span><span id="site-result-${i}">Pre — · HDR — · Err —</span></div>`;
      row.querySelector('strong').textContent=SITE_LABELS[i];q('site-rows').append(row);}
    this.inputs={};q('settings').hidden=!config.controls||!Object.keys(config.controls).length;
    for(const [key,label,type,lo,hi,div=1] of SURVEY_SETTINGS){if(!config.controls?.[key])continue;const wrap=document.createElement('label');wrap.className='field';wrap.textContent=label;const el=document.createElement(type==='select'?'select':'input');el.id='setting-'+key;if(type==='number'){el.type='number';el.min=lo/div;el.max=hi/div;el.step=1/div;}el.setAttribute('aria-label',label);wrap.append(el);q('fields').append(wrap);this.inputs[key]=el;el.onblur=()=>this.updateControls();el.oninput=()=>{this.draft[key]=type==='number'?(el.value===''?NaN:Number(el.value)*div):el.value;this.message='';this.updateControls();};}
    q('apply').onclick=()=>this.applySettings();q('discard').onclick=()=>{this.draft={};this.message='';this.updateControls();};
    for(const el of root.querySelectorAll('[data-preset]'))el.onclick=()=>{const p=SURVEY_PRESETS[el.dataset.preset];if(!p)return;['first','last','step'].forEach((k,i)=>{if(this.inputs[k]){this.draft[k]=p[i];this.inputs[k].value=p[i]/(i===2?1:1000);}});this.message='';this.updateControls();};
    for(const id of ['spectrum','waterfall']){const el=q(id);el.onpointermove=e=>this.pick(e,el);el.onclick=e=>this.pick(e,el);el.onkeydown=e=>{if(!this.frame||!['ArrowLeft','ArrowRight','Escape'].includes(e.key))return;e.preventDefault();const ix=this.visibleIndices();if(!ix.length)return;if(e.key==='Escape')this.marker=null;else{let pos=ix.indexOf(this.marker);pos=pos<0?0:Math.max(0,Math.min(ix.length-1,pos+(e.key==='ArrowRight'?1:-1)));this.marker=ix[pos];}this.scheduleDraw();};}
    this.observe();if(this._hass)this.hass=this._hass;else this.updateControls();
  }
  connectedCallback(){this.observe();this.scheduleDraw();}
  disconnectedCallback(){this.ro?.disconnect();this.ro=null;if(this.raf)cancelAnimationFrame(this.raf);this.raf=0;}
  observe(){if(!this.q||!this.isConnected||this.ro)return;this.ro=new ResizeObserver(()=>this.scheduleDraw());this.ro.observe(this.q('spectrum'));this.ro.observe(this.q('waterfall'));}
  getCardSize(){return 12;}
  getGridOptions(){return {columns:12,min_columns:6,rows:'auto',min_rows:8};}
  text(id,value){const el=this.q(id);if(el.textContent!==String(value))el.textContent=String(value);}
  available(id){const s=this._hass?.states?.[id]?.state;return !!id&&s!=null&&s!=='unavailable'&&s!=='unknown';}
  // Button states are last-press timestamps; unknown is normal before the first press.
  buttonAvailable(id){const s=this._hass?.states?.[id]?.state;return typeof id==='string'&&id.startsWith('button.')&&s!=null&&s!=='unavailable';}
  state(){return this.config.status?this._hass?.states?.[this.config.status]?.state||'unavailable':'';}
  phase(){const s=this.state();if(!this.config.status)return 'idle';if(/^Gateway mode/i.test(s)||(!this.config.single&&/^(Idle|Stopped|Sweep complete)/i.test(s)))return 'idle';if(/^(Monitor|RF benchmark|Scanning|Running)/i.test(s))return 'monitor';if(/restore failed|failed|unsupported|error/i.test(s))return 'error';return 'unknown';}
  async command(action){const id=action==='site'?this.config.site?.start:this.config[action];if(!this.buttonAvailable(id)||this.pending||this.applying||action!=='stop'&&(this.phase()!=='idle'||Object.keys(this.draft).length))return;const epoch=this.epoch;this.pending=true;this.message='';this.updateControls();try{await this._hass.callService('button','press',{entity_id:id});}catch(e){this.message='Command failed: '+(e.message||e);this.messageError=true;}finally{if(epoch===this.epoch){this.pending=false;this.updateControls();}}}
  readActual(){for(const [k,,type] of SURVEY_SETTINGS){const id=this.config.controls?.[k];if(!id)continue;const state=this._hass?.states?.[id];if(!this.available(id)){delete this.actual[k];continue;}this.actual[k]=type==='number'?Number(state.state):state.state;}}
  validation(){const v={...this.actual,...this.draft};for(const [k,,type,lo,hi] of SURVEY_SETTINGS){if(!this.inputs[k])continue;if(v[k]===undefined)return 'Settings unavailable';if(type==='number'&&(!Number.isFinite(v[k])||Math.abs(v[k]-Math.round(v[k]))>1e-6||v[k]<lo||v[k]>hi))return 'Check numeric limits and increments';if(type==='select'&&!Array.from(this.inputs[k].options).some(o=>o.value===v[k]))return 'Select a supported option';}if(['first','last','step'].every(k=>this.inputs[k])){const a=Math.round(v.first),b=Math.round(v.last),s=Math.round(v.step);if(b<a||(b-a)%s!==0||(b-a)/s+1>144)return 'Range must be aligned to step, with 1–144 bins';}return '';}
  updateControls(){if(!this.q)return;const phase=this.phase(),dirty=Object.keys(this.draft).length>0,blocked=phase!=='idle'||this.applying||this.pending;
    for(const [k,,type,,,div=1] of SURVEY_SETTINGS){const el=this.inputs[k];if(!el)continue;const id=this.config.controls[k];if(type==='select'){const opts=this._hass?.states?.[id]?.attributes?.options||[];const sig=JSON.stringify(opts);if(el.dataset.options!==sig){el.replaceChildren(...opts.map(v=>{const o=document.createElement('option');o.value=v;o.textContent=v;return o;}));el.dataset.options=sig;}}const edited=Object.hasOwn(this.draft,k);if(!edited&&this.shadowRoot.activeElement!==el){const v=this.actual[k];const display=v===undefined?'':String(type==='number'?v/div:v);if(el.value!==display)el.value=display;}el.disabled=blocked||!this.available(id);}
    const err=this.validation();this.q('start').disabled=blocked||dirty||!!err||!this.buttonAvailable(this.config.start);this.q('single').disabled=blocked||dirty||!!err||!this.buttonAvailable(this.config.single);this.q('stop').disabled=this.pending||this.applying||!this.buttonAvailable(this.config.stop)||(phase==='idle'&&!!this.config.status);this.q('apply').disabled=blocked||!dirty||!!err;this.q('discard').disabled=this.applying||!dirty;for(const el of this.shadowRoot.querySelectorAll('[data-preset]'))el.disabled=blocked||!['first','last','step'].every(k=>this.inputs[k]&&!this.inputs[k].disabled);
    this.q('site-start').disabled=blocked||dirty||!this.buttonAvailable(this.config.site?.start);
    this.q('site-stop').disabled=this.q('stop').disabled||!/^Monitor - site survey/i.test(this.state());
    const siteId=this.config.site?.start;
    const siteNotice=!siteId?'Site Survey button is not configured.':!this.buttonAvailable(siteId)?`Button missing or unavailable: ${siteId}`:this.pending||this.applying?'Command or settings update in progress.':phase!=='idle'?(/^Monitor - site survey/i.test(this.state())?'Passive scan in progress; Stop cancels it.':'Stop the active task and wait for Operational.'):dirty?'Apply or discard pending acquisition settings.':'Ready to start passive Site Survey.';
    this.text('site-notice',siteNotice);
    const msg=this.message||(phase!=='idle'?'Stop monitor to change settings.':err|| (dirty?'Pending changes — apply before starting.':this.planLabel()));this.text('notice',msg);this.q('notice').dataset.error=String(!!err||!!(this.message&&this.messageError));
  }
  planLabel(){const {first,last,step}=this.actual;return Number.isFinite(first)&&Number.isFinite(last)&&step>0?`${(first/1000).toFixed(3)}–${(last/1000).toFixed(3)} MHz · ${(last-first)/step+1} bins · settings active at next Start.`:'Settings active at next Start.';}
  async applySettings(){if(this.applying||this.phase()!=='idle'||this.validation()||!Object.keys(this.draft).length)return;const desired={...this.draft},epoch=this.epoch;this.applying=true;this.message='Applying settings…';this.messageError=false;this.updateControls();try{for(const [k,,type] of SURVEY_SETTINGS){if(!Object.hasOwn(desired,k))continue;if(this.epoch!==epoch||this.phase()!=='idle')throw Error('Gateway is no longer idle');const id=this.config.controls[k],v=type==='number'?Math.round(desired[k]):desired[k];if(this.actual[k]!==v){await this._hass.callService(type,type==='number'?'set_value':'select_option',{entity_id:id,[type==='number'?'value':'option']:v});const deadline=Date.now()+4000;while(this.actual[k]!==v&&Date.now()<deadline&&this.epoch===epoch){await new Promise(r=>setTimeout(r,80));}if(this.actual[k]!==v)throw Error('No device confirmation for '+k);}if(this.epoch!==epoch)return;delete this.draft[k];}this.message='Settings confirmed by gateway.';}catch(e){this.message='Apply incomplete: '+(e.message||e)+'. Check current values and retry.';this.messageError=true;}finally{if(this.epoch===epoch){this.applying=false;this.updateControls();}}}
  set hass(hass){this._hass=hass;if(!this.q)return;if(this.config.ota)this.q('ota-panel').hass=hass;this.readActual();const raw=this.config.entities.map(id=>hass.states[id]?.state||''),key=raw.join('|');if(key!==this.rawKey){this.rawKey=key;const frame=decodeLoRaSurvey(raw);if(frame&&key!==this.lastKey){const prior=this.frame,changed=!prior||prior.boot!==frame.boot||prior.first!==frame.first||prior.step!==frame.step||prior.bins.length!==frame.bins.length||frame.seq<prior.seq;if(changed){this.history=[];this.hold=[];this.frameTimes=[];this.marker=null;}const now=Date.now();if(this.frameTimes.length&&now-this.frameTimes.at(-1)>5000)this.frameTimes=[];this.frameTimes.push(now);if(this.frameTimes.length>12)this.frameTimes.shift();this.frame=frame;this.lastKey=key;this.history.unshift({frame,time:now});if(this.history.length>90)this.history.pop();this.hold=frame.bins.map((b,i)=>Math.max(b.peak,this.config.hold_entities?-127.5:(this.hold[i]??-127.5)));this.holdNative=false;this.scheduleDraw();}}
    if(this.config.hold_entities&&this.frame){const states=this.config.hold_entities.map(id=>hass.states[id]?.state||''),hk=states.join('|');if(hk!==this.lastHoldKey||!this.holdNative){const hold=decodeLoRaHold(states,this.frame);if(hold){this.hold=hold;this.holdNative=true;this.lastHoldKey=hk;this.scheduleDraw();}}}
    const phase=this.phase(),stat=this.state(),p=this.config.performance?hass.states[this.config.performance]?.state||'':'';const perf=/last acquisition (\d+) ms/.exec(p);const t=this.frameTimes,rate=phase==='monitor'&&t.length>1&&t.at(-1)>t[0]&&Date.now()-t.at(-1)<5000?((t.length-1)*1000/(t.at(-1)-t[0])).toFixed(2):'—';this.text('status',stat||'Ready');this.q('status').title=[stat,p].filter(Boolean).join(' · ');this.text('state',phase==='idle'?'Operational':phase==='monitor'?'Monitor':phase==='error'?'Radio error':'Unknown');this.q('state').dataset.mode=phase;this.text('acq',perf?perf[1]+' ms':'—');this.text('rate',rate);this.q('mh').title=this.holdNative?'Gateway session Max Hold':'Latest frame / browser fallback';this.text('seq',this.frame?`#${this.frame.seq} / ${this.frame.bins.length}`:'—');if(!this.q('site').hidden)this.updateSite();this.q('csv').disabled=!this.frame;this.q('clear').disabled=!this.frame;this.updateControls();}
  sortSite(){
    const key=this.q('site-sort').value;
    const order=[0,1,2,3,4].sort((a,b)=>{const x=this.siteData[a],y=this.siteData[b];if(key==='plan')return a-b;if(key==='activity')return (y?.rx??-1)-(x?.rx??-1)||a-b;if(key==='signal')return (y?.peak??-Infinity)-(x?.peak??-Infinity)||a-b;return (x?.khz??Infinity)-(y?.khz??Infinity)||a-b;});
    // CSS order preserves row nodes. Scan order is locked while receiving.
    const signature=order.join(',');if(signature===this.siteOrder)return;this.siteOrder=signature;order.forEach((v,i)=>{this.q('site-row-'+v).style.order=i;});
  }
  updateSite(){
    const h=this._hass.states,stat=this.state(),summary=h[this.config.site.summary]?.state||'Unavailable';
    const active=/^Monitor - site survey/i.test(stat),visit=active?siteVisit(stat):null;
    const complete=/^complete; operational restored(?: after retry)?;/i.test(summary);
    const terminal=/^(complete|stopped|timeout|sync read error|setup error|IRQ read error)\b/i.test(summary);
    const connected=stat!=='unavailable'&&stat!=='unknown';
    if(active&&!this.siteRun)this.siteProgress=null;
    if(visit)this.siteProgress=visit.completed;
    if(!active&&complete)this.siteProgress=10;
    if(!active&&summary==='Not run')this.siteProgress=null;
    this.siteRun=active;
    const known=!!visit||(!active&&terminal&&this.siteProgress!==null);
    this.q('site-scan').dataset.active=String(active);
    this.text('site-state',active?(visit?'Scanning…':'Waiting for radio…'):!connected?'Gateway unavailable':complete?'Scan complete':terminal?(/restore pending/.test(summary)?'Restore pending':/^stopped/.test(summary)?'Scan stopped':/^timeout/.test(summary)?'Scan timed out':'Scan ended'):'Ready to scan');
    this.text('site-current',visit?`Pass ${visit.round}/${visit.rounds} · ${visit.name.replace(/ candidate$/,'')}`:active?'Waiting for profile status':complete?'Operational restored':terminal?'Partial results may be shown':'Passive LoRa profile search');
    this.text('site-count',known?`${this.siteProgress}/10`:'—');
    const track=this.q('site-track');if(known)track.setAttribute('aria-valuenow',String(this.siteProgress));else track.removeAttribute('aria-valuenow');
    track.setAttribute('aria-valuetext',active?(visit?`${this.siteProgress} completed; listening to ${visit.name.replace(/ candidate$/,'')}`:'Waiting for radio'):known?`${this.siteProgress} completed`:'No visit count available');
    for(let i=0;i<10;i++)this.q('site-seg-'+i).dataset.state=known&&i<this.siteProgress?'done':visit&&i===visit.completed?'current':'pending';
    this.text('site-summary',active?(visit?`Listening to candidate ${visit.index+1}/5. Results update after each visit.`:summary):summary);
    this.config.site.results.forEach((id,i)=>{
      const raw=h[id]?.state||'Unavailable',r=decodeSiteResult(raw,i);this.siteData[i]=r;
      this.q('site-row-'+i).dataset.current=String(!!visit&&visit.index===i);
      const label=r?r.name.replace(/ candidate$/,''):visit?.index===i?visit.name.replace(/ candidate$/,''):SITE_LABELS[i];
      const nameNode=this.q('site-row-'+i).querySelector('strong');if(nameNode.textContent!==label)nameNode.textContent=label;
      if(raw===this.siteRaw[i])return;this.siteRaw[i]=raw;
      this.text('site-phy-'+i,r?`${(r.khz/1000).toFixed(3)} MHz · SF${r.sf} · BW ${r.bw/1000} kHz · CR4/${r.cr}`:'—');
      this.text('site-peak-'+i,r?.peak!=null?`${r.peak.toFixed(1)} dBm`:'—');
      this.text('site-rx-'+i,r?String(r.rx):'—');this.text('site-time-'+i,r?`${r.seconds} s`:'—');
      this.text('site-result-'+i,r?`Pre ${r.preamble} · HDR ${r.header} · Err ${r.errors}${r.family?` · ${r.family==='Generic'?'Unclassified '+r.other:r.family+' header '+r.matched+'/'+r.rx+' · Other '+r.other} · Unread ${r.unread}`:''}`:'Pre — · HDR — · Err —');
      const level=siteBars(r?.peak??null),bars=this.q('site-bars-'+i);bars.dataset.level=String(level);[...bars.children].forEach((el,j)=>el.dataset.on=String(j<level));
      const kind=!r?'none':r.rx?'rx':r.errors?'errors':r.preamble||r.header?'activity':'none';
      this.q('site-tag-'+i).dataset.kind=kind;
      this.text('site-tag-'+i,!r?(/^(Not measured|unknown)$/i.test(raw)?'Not measured':raw==='Unavailable'||raw==='unavailable'?'Unavailable':'Invalid report'):r.matched?'Header match':r.rx?'RX detected':r.errors?'RX errors':r.preamble||r.header?'Activity only':r.seconds?'No activity':'Not measured');
    });
    const rows=this.siteData.filter(Boolean);this.text('site-detected',rows.length?`${rows.filter(r=>r.rx>0).length}/5`:'—');this.text('site-rx',rows.length?rows.reduce((n,r)=>n+r.rx,0):'—');this.text('site-observed',rows.length?`${rows.reduce((n,r)=>n+r.seconds,0)} s`:'—');
    this.q('site-sort').disabled=active;
    if(active){if(this.siteOrder!=='0,1,2,3,4'){this.siteOrder='0,1,2,3,4';for(let i=0;i<5;i++)this.q('site-row-'+i).style.order=i;}this.q('site-sort').value='plan';}else this.sortSite();
  }
  visibleIndices(){if(!this.frame)return [];const range=this.zoom==='all'?null:this.zoom.split(':').map(Number);return this.frame.bins.map((b,i)=>i).filter(i=>!range||bIn(this.frame.bins[i].f,range));}
  scheduleDraw(){if(!this.q||this.raf||!this.isConnected)return;this.raf=requestAnimationFrame(()=>{this.raf=0;this.draw();});}
  geometry(canvas){const w=canvas.clientWidth,h=canvas.clientHeight;if(!w||!h)return null;const ratio=Math.min(3,window.devicePixelRatio||1);if(canvas.width!==Math.round(w*ratio)||canvas.height!==Math.round(h*ratio)){canvas.width=Math.round(w*ratio);canvas.height=Math.round(h*ratio);}const c=canvas.getContext('2d');c.setTransform(ratio,0,0,ratio,0,0);return {c,w,h,l:48,r:16,top:12,bottom:32};}
  pick(e,el){const indices=this.visibleIndices();if(!indices.length)return;const r=el.getBoundingClientRect(),width=r.width-64;if(width<=0)return;const pos=Math.max(0,Math.min(1,(e.clientX-r.left-48)/width));this.marker=indices[Math.round(pos*(indices.length-1))];this.scheduleDraw();}
  draw(){const a=this.geometry(this.q('spectrum')),b=this.geometry(this.q('waterfall'));if(!a||!b)return;const style=getComputedStyle(this),fg=style.getPropertyValue('--secondary-text-color').trim()||'#a1aab8',grid=style.getPropertyValue('--divider-color').trim()||'#8593a333';const ix=this.visibleIndices();for(const g of [a,b])g.c.clearRect(0,0,g.w,g.h);if(!ix.length){for(const g of [a,b]){g.c.font='13px sans-serif';g.c.fillStyle=fg;g.c.fillText(this.frame?'No acquired bins in display span':'Waiting for complete sweep',12,32);}this.text('span','Frequency (MHz)');for(const id of ['mf','mm','mp','mh'])this.text(id,'—');return;}
    const bins=this.frame.bins,first=bins[ix[0]].f,last=bins[ix.at(-1)].f,n=ix.length;this.text('span',`${first.toFixed(3)}–${last.toFixed(3)} MHz`);const x=(g,j)=>g.l+(g.w-g.l-g.r)*(n===1?.5:j/(n-1));const occ=this.mode==='occupancy',[lo,hi]=occ?[0,100]:this.q('scale').value.split(':').map(Number),y=v=>a.top+(a.h-a.top-a.bottom)*(1-(v-lo)/(hi-lo));
    // Use conventional frequency divisions, not arbitrary rounded bin indices.
    const plotWidth=a.w-a.l-a.r,spanK=Math.round((last-first)*1000),firstK=Math.round(first*1000),lastK=Math.round(last*1000),target=spanK/Math.max(1,Math.floor(plotWidth/62));
    const spacing=[1,2,5,10,20,25,50,100,200,250,500,1000,2000,2500,5000,10000].find(v=>v>=target)||10000;
    const ticks=n===1?[firstK]:[firstK];if(n>1){for(let f=Math.ceil(firstK/spacing)*spacing;f<lastK;f+=spacing){if(f>firstK&&(f-firstK)/spanK*plotWidth>=59&&(lastK-f)/spanK*plotWidth>=59)ticks.push(f);}ticks.push(lastK);}
    const axes=g=>{const c=g.c;c.font='11px sans-serif';c.fillStyle=fg;c.strokeStyle=grid;c.lineWidth=1;for(const f of ticks){const xx=g.l+(g.w-g.l-g.r)*(n===1?.5:(f-firstK)/spanK);c.beginPath();c.moveTo(xx,g.top);c.lineTo(xx,g.h-g.bottom);c.stroke();c.textAlign=f===firstK&&n>1?'left':f===lastK&&n>1?'right':'center';c.fillText((f/1000).toFixed(3),xx,g.h-17);}c.textAlign='center';c.fillText('Frequency (MHz)',g.l+(g.w-g.l-g.r)/2,g.h-3);};
    const c=a.c;c.font='11px sans-serif';c.fillStyle=fg;c.strokeStyle=grid;c.textAlign='right';for(let v=lo;v<=hi;v+=occ?20:hi-lo>90?20:10){c.beginPath();c.moveTo(a.l,y(v));c.lineTo(a.w-a.r,y(v));c.stroke();c.fillText(String(v),a.l-6,y(v)+4);}c.textAlign='left';c.fillText(occ?'%':'dBm',4,10);axes(a);c.save();c.beginPath();c.rect(a.l,a.top,a.w-a.l-a.r,a.h-a.top-a.bottom);c.clip();const values=ix.map(i=>this.mode==='hold'?this.hold[i]:bins[i][this.mode]);const accent=style.getPropertyValue('--primary-color').trim()||'#35a2da';c.strokeStyle=accent;c.lineWidth=1.6;c.beginPath();values.forEach((v,j)=>j?c.lineTo(x(a,j),y(v)):c.moveTo(x(a,j),y(v)));c.stroke();if(n===1){c.fillStyle=accent;c.beginPath();c.arc(x(a,0),y(values[0]),3,0,Math.PI*2);c.fill();}c.restore();
    const t=b.c,plotW=b.w-b.l-b.r,plotH=b.h-b.top-b.bottom,bh=plotH/90;t.fillStyle='#111a36';t.fillRect(b.l,b.top,plotW,plotH);const palette=['#111a36','#244c95','#079d9b','#9dcd4b','#ffd45a','#ef6244'];const rgb=palette.map(s=>[1,3,5].map(i=>parseInt(s.slice(i,i+2),16)));const colors=Array.from({length:256},(_,i)=>{const p=Math.max(0,Math.min(1,(127.5-i/2)/67.5))*5,j=Math.min(4,Math.floor(p)),f=p-j;return `rgb(${rgb[j].map((v,k)=>Math.round(v+(rgb[j+1][k]-v)*f)).join(',')})`;});
    this.history.forEach(({frame},row)=>ix.forEach((idx,j)=>{const left=n===1?b.l:j===0?b.l:(x(b,j-1)+x(b,j))/2,right=n===1?b.w-b.r:j===n-1?b.w-b.r:(x(b,j)+x(b,j+1))/2;t.fillStyle=colors[Math.max(0,Math.min(255,Math.round(-2*frame.bins[idx].peak)))];t.fillRect(left,b.top+row*bh,right-left+.25,bh+.25);}));axes(b);t.font='10px sans-serif';t.fillStyle=fg;t.textAlign='right';if(this.history.length){const latest=this.history[0].time;for(const row of [0,30,60,89])if(this.history[row])t.fillText(row===0?'0 s':`-${((latest-this.history[row].time)/1000).toFixed(1)} s`,b.l-5,b.top+row*bh+8);}
    const pos=ix.indexOf(this.marker);if(pos>=0){for(const g of [a,b]){const xx=x(g,pos);g.c.strokeStyle='#e7b64f';g.c.lineWidth=1;g.c.setLineDash([4,3]);g.c.beginPath();g.c.moveTo(xx,g.top);g.c.lineTo(xx,g.h-g.bottom);g.c.stroke();g.c.setLineDash([]);}const m=bins[this.marker];this.text('mf',m.f.toFixed(3));this.text('mm',m.mean.toFixed(1));this.text('mp',m.peak.toFixed(1));this.text('mh',this.hold[this.marker]?.toFixed(1)||'—');}else for(const id of ['mf','mm','mp','mh'])this.text(id,'—');
  }
  exportCsv(){if(!this.frame)return;const rows=['frequency_mhz,mean_dbm,peak_dbm,p10_dbm,occupancy_percent,max_hold_dbm',...this.frame.bins.map((b,i)=>[b.f,b.mean,b.peak,b.floor,b.occupancy,this.hold[i]].join(','))];const url=URL.createObjectURL(new Blob([rows.join('\n')],{type:'text/csv'}));const a=document.createElement('a');a.href=url;a.download=`lora-survey-${this.frame.seq}.csv`;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);}
}
function bIn(f,r){return f>=r[0]-1e-9&&f<=r[1]+1e-9;}
// Unique tag avoids a stale alpha3/alpha4 class already registered in the same page.
if(!customElements.get('lora-spectrum-card'))customElements.define('lora-spectrum-card',LoRaSurveyCard);
if(!customElements.get('lora-survey-card'))customElements.define('lora-survey-card',class extends LoRaSurveyCard{});

// OTA controls use only the native physical gateway entities. The gateway is
// authoritative for consent, health, policy, FAST, activation and confirmation.
const OTA_ACTIONS = [
 ['open_upload','Open upload'],['close_upload','Close upload'],
 ['prepare_normal','Prepare full · Normal'],['prepare_fast','Prepare full · FAST'],
 ['prepare_delta_normal','Prepare delta · Normal'],['prepare_delta_fast','Prepare delta · FAST'],
 ['enter_fast','Enter FAST'],['start_resume','Start / resume'],['pause','Pause'],['return_fast','Return FAST'],
 ['cancel','Cancel job'],['activate','Activate firmware'],['reconcile','Check installed firmware']
];
const OTA_MAC=/^[0-9A-F]{2}(?::[0-9A-F]{2}){5}$/i;
function otaReadState(hass,id){const s=hass?.states?.[id]?.state;return typeof s==='string'&&!['unknown','unavailable',''].includes(s)?s:null;}
function otaJob(raw){
 const m=/^(Empty|Pending|Running|Staged - not installed|Cancelled|Blocked|Confirmed)(?: \| ([0-9A-F]{2}(?::[0-9A-F]{2}){5}) \| release ([1-9]\d*))?(?: \| mode (NORMAL|FAST|LAB))?(?: \| (Activation\/health window|Checking installed proof))?$/.exec(raw||'');
 if(!m)return null;
 const state=m[1]==='Staged - not installed'?'Staged':m[1];
 if((['Pending','Running','Staged','Cancelled','Confirmed'].includes(state)&&!m[2])||(['Empty','Blocked'].includes(state)&&m[2])||(m[4]&&!m[2])||(m[5]&&state!=='Staged'))return null;
 return {state,mac:m[2]||null,release:m[3]||null,mode:m[4]||null,activity:m[5]||null};
}
function otaProgress(raw,job){
 const m=/^(\d+) \/ (\d+) B (committed|verified)$/.exec(raw||'');if(!m||!job)return null;
 const done=Number(m[1]),total=Number(m[2]);
 if(!Number.isSafeInteger(done)||!Number.isSafeInteger(total)||total<=0||total>0xffffffff||done>total)return null;
 if(m[3]==='verified'&&(!['Staged','Confirmed'].includes(job.state)||done!==total)||m[3]==='committed'&&job.state!=='Running')return null;
 return {done,total,percent:Math.floor(done*100/total),kind:m[3]};
}
function otaUpload(raw){const m=/^(Listening|Starting\/stopping|Closed) \| stored (\d+) B$/.exec(raw||'');if(!m)return null;const bytes=Number(m[2]);return Number.isSafeInteger(bytes)&&bytes<=0xffffffff?{state:m[1],bytes}:null;}
function otaModel(hass,c){
 const job=otaJob(otaReadState(hass,c.job_state)),fast=otaReadState(hass,c.fast_state),upload=otaUpload(otaReadState(hass,c.upload_state)),target=otaReadState(hass,c.selected_target);
 const sel=hass?.states?.[c.target_select],options=Array.isArray(sel?.attributes?.options)?sel.attributes.options.filter(x=>typeof x==='string'&&OTA_MAC.test(x)):[];
 const selected=typeof target==='string'&&OTA_MAC.test(target)?target:null;
 const ready=!!job&&['Idle','Entering','Ready','Returning','Recovery','Blocked'].includes(fast)&&!!upload&&!!selected;
 const match=!!job?.mac&&job.mac===selected;
 return {job,fast,upload,selected,options,ready,match,selectAvailable:!!otaReadState(hass,c.target_select),progress:otaProgress(otaReadState(hass,c.progress),job),result:otaReadState(hass,c.result)};
}
function otaCan(action,m){
 // Stops remain available even with missing telemetry/consent. No granting
 // action is enabled on unknown state. The server still checks every request.
 if(['close_upload','pause','return_fast'].includes(action))return true;
 if(!m.ready)return false;
 const {job,fast,upload,match}=m,s=job.state,closed=upload.state==='Closed',idle=fast==='Idle',terminal=['Empty','Cancelled','Confirmed'].includes(s);
 if(action==='open_upload')return terminal&&idle&&closed;
 if(action==='select')return closed&&idle&&m.selectAvailable&&['Empty','Cancelled','Confirmed','Pending','Staged'].includes(s)&&!job.activity;
 if(!closed||job.activity)return false;
 if(action.startsWith('prepare_'))return terminal&&idle&&upload.bytes>0&&(!action.includes('delta')||(s==='Confirmed'&&match));
 if(action==='enter_fast')return s==='Pending'&&match&&idle&&job.mode!=='NORMAL'&&job.mode!=='LAB';
 if(action==='start_resume')return s==='Pending'&&match&&(job.mode==='FAST'?fast==='Ready':job.mode==='NORMAL'?idle:job.mode==='LAB'?false:['Idle','Ready'].includes(fast));
 if(action==='cancel')return ['Pending','Running','Staged'].includes(s)&&match;
 if(action==='activate'||action==='reconcile')return s==='Staged'&&match&&idle;
 return false;
}
class LoRaOtaPanel extends HTMLElement {
 setConfig(c){
  if(!c||typeof c!=='object')throw new Error('Provide OTA entity mapping');
  const fields={target_select:'select',job_state:'sensor',fast_state:'sensor',selected_target:'sensor',progress:'sensor',upload_state:'sensor',result:'sensor'};
  for(const [k,d] of Object.entries(fields))if(typeof c[k]!=='string'||!new RegExp('^'+d+'\\.[a-z0-9_]+$').test(c[k]))throw new Error('Invalid OTA entity: '+k);
  for(const [k] of OTA_ACTIONS)if(typeof c.buttons?.[k]!=='string'||!/^button\.[a-z0-9_]+$/.test(c.buttons[k]))throw new Error('Invalid OTA button: '+k);
  if(new Set([...Object.keys(fields).map(k=>c[k]),...OTA_ACTIONS.map(([k])=>c.buttons[k])]).size!==Object.keys(fields).length+OTA_ACTIONS.length)throw new Error('OTA entity IDs must be distinct');
  const sig=JSON.stringify(c);if(sig===this.signature)return;this.signature=sig;this.config=c;this.generation=(this.generation||0)+1;this.pending=false;this.notice='';this.error=false;this.confirmAction=null;
  const root=this.shadowRoot||this.attachShadow({mode:'open'});
  root.innerHTML=`<style>
 :host{display:block;color:var(--primary-text-color);font:inherit;--line:var(--divider-color,#8885);--muted:var(--secondary-text-color,#777)}*{box-sizing:border-box}[hidden]{display:none!important}.ota-shell{display:grid;gap:12px;padding:12px;min-width:0}h3,h4,p{margin:0}h3{font-size:16px}h4{font-size:13px}.fine{color:var(--muted);font-size:12px;overflow-wrap:anywhere}.fields,.actions{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:7px}.field{border:1px solid var(--line);border-radius:8px;padding:8px;min-width:0;overflow-wrap:anywhere}.field small{display:block;color:var(--muted);font-size:11px;margin-bottom:4px}.field b{font-size:13px;font-weight:600}.group{display:grid;gap:7px;border-top:1px solid var(--line);padding-top:10px}button,select{font:inherit;font-size:12px;color:inherit;background:var(--card-background-color,transparent);border:1px solid var(--line);border-radius:8px;min-width:0;min-height:40px;padding:7px;white-space:normal;overflow-wrap:anywhere}button{cursor:pointer}button:disabled,select:disabled{opacity:.45;cursor:default}button:focus-visible,select:focus-visible{outline:2px solid var(--primary-color);outline-offset:2px}select{width:100%}.progress{width:100%;height:10px;accent-color:var(--primary-color)}.verified{font-weight:600}.confirm{border:1px solid var(--line);padding:10px;border-radius:8px;display:grid;gap:8px}.status{min-height:32px;overflow-wrap:anywhere;font-size:12px}.status[data-error=true]{color:var(--error-color,#c44)}@media(max-width:350px){.fields,.actions{grid-template-columns:1fr}}
 </style><div class="ota-shell"><h3>LoRa firmware update</h3><p class="fine">Local consent, health and node authorization are checked by the gateway. Requests do not imply success.</p>
 <label class="fine">Target<select id="target" aria-label="OTA target"></select></label><div class="fields"><div class="field"><small>Selected MAC</small><b id="mac">—</b></div><div class="field"><small>Job target / release</small><b id="job-id">—</b></div><div class="field"><small>Job state</small><b id="job">—</b></div><div class="field"><small>FAST state</small><b id="fast">—</b></div><div class="field"><small>Job mode</small><b id="mode">—</b></div><div class="field"><small>Upload listener</small><b id="upload">—</b></div><div class="field"><small>Stored bundle</small><b id="bytes">—</b></div></div>
 <div><h4 id="progress-label">Transfer progress unavailable</h4><progress class="progress" id="progress" max="100" aria-labelledby="progress-label" hidden></progress><p id="progress-detail" class="fine">—</p></div><p id="outcome" class="verified" role="status">—</p>
 ${[['1. Upload',0,2],['2. Prepare job',2,6],['3. Transfer and return',6,10],['4. Finish / recover',10,13]].map(([label,a,b])=>`<div class="group"><h4>${label}</h4><div class="actions">${OTA_ACTIONS.slice(a,b).map(([k,v])=>`<button id="${k}" type="button" disabled>${v}</button>`).join('')}</div></div>`).join('')}
 <div class="confirm" id="confirm" hidden><p id="confirm-text"></p><div class="actions"><button id="confirm-yes">Confirm request</button><button id="confirm-no">Back</button></div></div><div class="status" id="notice" role="status"></div><p class="fine">Gateway last request: <span id="result">—</span></p></div>`;
  this.q=id=>root.getElementById(id);for(const [k] of OTA_ACTIONS)this.q(k).onclick=()=>this.request(k);this.q('target').onchange=e=>{const value=e.target.value;this.update();this.send('select',value);};this.q('confirm-no').onclick=()=>{this.confirmAction=null;this.update();};this.q('confirm-yes').onclick=()=>{const a=this.confirmAction;this.confirmAction=null;if(a&&a.fingerprint===this.fingerprint(this.model()))this.send(a.action);else{this.notice='State changed; review and request again.';this.update();}};this.update();
 }
 set hass(h){this._hass=h;this.update();}
 model(){return otaModel(this._hass,this.config);}
 fingerprint(m){return JSON.stringify([m.job,m.fast,m.upload,m.selected]);}
 buttonAvailable(k){const s=this._hass?.states?.[this.config.buttons[k]]?.state;return typeof s==='string'&&s!=='unavailable';}
 text(id,value){const el=this.q(id);if(el.textContent!==value)el.textContent=value;}
 update(){if(!this.q)return;const m=this.model(),{job,progress:p,upload}=m;
  this.text('mac',m.selected||'Unavailable');this.text('job-id',job?.mac?`${job.mac} · release ${job.release}`:'—');this.text('job',job?job.state+(job.activity?' · '+job.activity:''):'Unavailable');this.text('fast',m.fast||'Unavailable');this.text('mode',job?.mode||'Not reported');this.text('upload',upload?.state||'Unavailable');this.text('bytes',upload?`${upload.bytes.toLocaleString()} B`:'—');
  this.text('progress-label',p?`${p.percent}% · ${p.kind==='verified'?'image verified':'image bytes committed'}`:'Transfer progress unavailable');this.q('progress').hidden=!p;if(p)this.q('progress').value=p.percent;this.text('progress-detail',p?`${p.done.toLocaleString()} / ${p.total.toLocaleString()} B · gateway report`:'No usable progress reported');
  this.text('outcome',job?.state==='Confirmed'?'Gateway journal: installation confirmed (last authenticated proof)':job?.state==='Staged'?'STAGED — verified, not confirmed installed':job?.state==='Cancelled'?'Job cancelled — not proof of rollback':job?.state==='Blocked'?'Job blocked — local recovery may be required':job?.state==='Running'?'Transfer in progress — not installed':'Installation not confirmed by current job');
  if(this.confirmAction&&this.confirmAction.fingerprint!==this.fingerprint(m)){this.confirmAction=null;this.notice='State changed; review and request again.';}
  this.text('result',m.result||'Unavailable');const sel=this.q('target'),opts=m.options,sig=JSON.stringify(opts);if(sel.dataset.options!==sig){sel.replaceChildren(...opts.map(v=>{const o=document.createElement('option');o.value=v;o.textContent=v;return o;}));sel.dataset.options=sig;}sel.value=m.selected||'';sel.disabled=this.pending||!otaCan('select',m)||!opts.length||!!this.confirmAction;
  for(const [k] of OTA_ACTIONS)this.q(k).disabled=this.pending||!!this.confirmAction&&!['close_upload','pause','return_fast'].includes(k)||!this.buttonAvailable(k)||!otaCan(k,m);
  this.q('confirm').hidden=!this.confirmAction;if(this.confirmAction)this.text('confirm-text',`${this.confirmAction.action==='activate'?'Request firmware activation (node may reboot)':'Cancel current job (does not undo a prior installation)'} for ${job.mac}, release ${job.release}?`);
  this.text('notice',this.notice||(!m.ready?'Status unavailable — only safety stop requests are enabled.':'Check gateway state and local consent before proceeding.'));this.q('notice').dataset.error=String(!!this.error);
 }
 request(k){const m=this.model();if(this.pending||!this.buttonAvailable(k)||!otaCan(k,m))return;if(this.confirmAction){if(!['close_upload','pause','return_fast'].includes(k))return;this.confirmAction=null;}if(['activate','cancel'].includes(k)){this.confirmAction={action:k,fingerprint:this.fingerprint(m)};this.update();return;}this.send(k);}
 async send(k,value){const m=this.model();if(this.pending||!otaCan(k,m)||k!=='select'&&!this.buttonAvailable(k)||k==='select'&&(!m.options.includes(value)||value===m.selected))return;const gen=this.generation;this.pending=true;this.error=false;this.notice='Sending request…';this.update();try{if(k==='select')await this._hass.callService('select','select_option',{entity_id:this.config.target_select,option:value});else await this._hass.callService('button','press',{entity_id:this.config.buttons[k]});if(gen===this.generation)this.notice='Request sent. Wait for gateway status; success is not implied.';}catch(e){if(gen===this.generation){this.error=true;this.notice='Request failed: '+(e?.message||String(e));}}finally{if(gen===this.generation){this.pending=false;this.update();}}}
}
class LoRaOtaCard extends HTMLElement {
 setConfig(c){if(!this.panel){const r=this.attachShadow({mode:'open'});r.innerHTML='<ha-card><lora-ota-panel></lora-ota-panel></ha-card>';this.panel=r.querySelector('lora-ota-panel');}this.panel.setConfig(c);if(this._hass)this.panel.hass=this._hass;}
 set hass(h){this._hass=h;if(this.panel)this.panel.hass=h;}getCardSize(){return 9;}getGridOptions(){return {columns:12,min_columns:6,rows:'auto'};}
}
if(!customElements.get('lora-ota-panel'))customElements.define('lora-ota-panel',LoRaOtaPanel);
if(!customElements.get('lora-ota-card'))customElements.define('lora-ota-card',LoRaOtaCard);
