"""Optional real Chromium frontend regression with a simulated HA state/service feed.
Requires playwright and a locally installed Chromium (CHROMIUM env override).
No actual Home Assistant connection or firmware is involved.
"""
from pathlib import Path
import os
from playwright.sync_api import sync_playwright
ROOT=Path(__file__).resolve().parents[1]
with sync_playwright() as pw:
    browser=pw.chromium.launch(executable_path=os.environ.get('CHROMIUM','/usr/bin/chromium'),args=['--no-sandbox'])
    page=browser.new_page(viewport={'width':1000,'height':1400},device_scale_factor=1)
    errors=[]
    page.on('pageerror',lambda e: errors.append(str(e)))
    page.set_content('''<style>body{margin:12px;background:#14171c;color:#e5e9f0;font:14px Arial;--primary-text-color:#e5e9f0;--secondary-text-color:#a1aab8;--divider-color:#ffffff20;--card-background-color:#20242b;--primary-color:#2994d1}ha-card{display:block;background:var(--card-background-color);border-radius:12px}</style><main style="width:620px"></main>''')
    page.add_script_tag(path=str(ROOT/'frontend/lora-spectrum-card.js'))
    page.evaluate('''() => {
      window.card=document.createElement('lora-spectrum-card');document.querySelector('main').append(card);
      window.cfg={entities:Array.from({length:6},(_,i)=>'sensor.chunk'+i),hold_entities:['sensor.hold0','sensor.hold1'],status:'sensor.status',performance:'sensor.perf',start:'button.start',single:'button.single',stop:'button.stop',site:{start:'button.site',summary:'sensor.site_summary',results:Array.from({length:5},(_,i)=>'sensor.site'+i)},controls:{profile:'select.profile',bandwidth:'select.bw',first:'number.first',last:'number.last',step:'number.step',threshold:'number.threshold',timeout:'number.timeout',fps:'number.fps'}};
      window.states={};window.calls=[];window.put=(id,state,attributes={})=>states[id]={state:String(state),attributes};
      put('sensor.status','Gateway mode - idle');put('sensor.perf','Idle');for(const id of ['button.start','button.single','button.stop','button.site'])put(id,'unknown');
      put('select.profile','Balanced',{options:['Ultra Fast','Fast','Balanced','Precision']});put('select.bw','58.6 kHz',{options:['39 kHz','58.6 kHz','117.3 kHz','234.3 kHz']});for(const [k,v] of Object.entries({first:863000,last:870000,step:50,threshold:-95,timeout:300,fps:2}))put('number.'+k,v);
      window.push=()=>card.hass={states:{...states},callService:async(d,s,p)=>{calls.push([d,s,p]);if(d==='number'||d==='select'){put(p.entity_id,p.value??p.option,states[p.entity_id].attributes);push();}else if(p.entity_id==='button.start'){put('sensor.status','Monitor - spectrum; 4/141 bins; 300 s remaining');push();}else if(p.entity_id==='button.site'){put('sensor.status','Monitor - site survey 1/2; Proxy PHY');put('sensor.site_summary','Running');push();}else if(p.entity_id==='button.stop'){put('sensor.status','Gateway mode - idle');push();}}};
      window.feed=(seq,partial=false)=>{for(let i=0;i<6;i++){const n=i<5?24:21;const raw=Array.from({length:n},(_,j)=>{const a=204+((i*24+j+seq)%23);return [a,a-4,a+2,0].map(x=>x.toString(16).padStart(2,'0')).join('')}).join('');put('sensor.chunk'+i,`1234:${seq}:${863000+i*1200}:50:${n}:${raw}`);push();if(partial)break;}if(!partial){put('sensor.hold0',`1234:${seq}:863000:50:72:`+'b8'.repeat(72));put('sensor.hold1',`1234:${seq}:866600:50:69:`+'b8'.repeat(69));push();}};
      card.setConfig(cfg);push();feed(1);window.q=id=>card.shadowRoot.getElementById(id);
    }''')
    page.wait_for_timeout(100)
    assert page.evaluate('card.frame.seq')==1
    assert page.evaluate('card.holdNative')
    assert page.evaluate('q("setting-first").value')=='863'
    # New HA buttons have unknown state until their first press. Only missing
    # or unavailable buttons must be blocked; ordinary sensor validation stays strict.
    assert page.evaluate('!q("start").disabled && !q("single").disabled && !q("site-start").disabled')
    page.evaluate('put("button.site","unavailable");push()')
    assert page.evaluate('q("site-start").disabled && q("site-notice").textContent.includes("unavailable")')
    page.evaluate('delete states["button.site"];push()')
    assert page.evaluate('q("site-start").disabled')
    page.evaluate('put("button.site","unknown");push()')
    assert page.evaluate('!q("site-start").disabled && q("site-notice").textContent.includes("Ready")')
    page.evaluate('put("number.first","unknown");push()')
    assert page.evaluate('q("setting-first").disabled && q("start").disabled')
    page.evaluate('put("number.first",863000);push()')
    # Fixed control nodes and geometry under coherent and incoherent frame bursts.
    page.evaluate('window.startNode=q("start");window.rect=JSON.stringify(startNode.getBoundingClientRect());feed(2,true)')
    assert page.evaluate('card.frame.seq')==1
    page.evaluate('''() => {for(let i=2;i<=101;i++){feed(i);put('sensor.perf',`${i} acquired; ${i} published; last acquisition 320 ms; BW 58600 Hz`);put('sensor.status',i%2?'Monitor - spectrum; 4/141 bins; 300 s remaining':'Monitor - spectrum; 137/141 bins; 9 s remaining');push();}}''')
    page.wait_for_timeout(100)
    assert page.evaluate('card.frame.seq')==101 and page.evaluate('card.history.length')==90
    assert page.evaluate('q("start")===startNode && JSON.stringify(startNode.getBoundingClientRect())===rect')
    assert page.evaluate('q("start").disabled && q("setting-first").disabled && !q("stop").disabled')
    page.locator('lora-spectrum-card').locator('#stop').click()
    field=page.locator('lora-spectrum-card').locator('#setting-first')
    field.fill('868.300')
    page.evaluate('feed(102);push()')
    assert field.input_value()=='868.300' and page.evaluate('q("start").disabled')
    # Invalid range (not aligned) blocks Apply; preset writes confirmed values.
    page.locator('lora-spectrum-card').locator('#setting-last').fill('868.311')
    assert page.evaluate('q("apply").disabled')
    page.locator('lora-spectrum-card').locator('[data-preset=high]').click()
    page.locator('lora-spectrum-card').locator('#apply').click()
    page.wait_for_timeout(120)
    assert page.evaluate('!card.applying && Object.keys(card.draft).length===0 && states["number.first"].state==="869400" && states["number.last"].state==="869650" && states["number.step"].state==="25"')
    assert page.evaluate('calls.filter(x=>x[0]==="number").length')==3
    page.locator('lora-spectrum-card').locator('#start').click()
    assert page.evaluate('card.phase()')=='monitor'
    # Zoom and cursor in both plots. Same x-coordinate selects the same bin.
    page.locator('lora-spectrum-card').locator('#zoom').select_option('869.4:869.65')
    page.wait_for_timeout(100)
    page.evaluate('''() => {const a=q('spectrum'),b=q('waterfall');const r=a.getBoundingClientRect(),s=b.getBoundingClientRect();a.dispatchEvent(new PointerEvent('pointermove',{clientX:r.left+48+(r.width-64)/2}));window.marker1=card.marker;b.dispatchEvent(new PointerEvent('pointermove',{clientX:s.left+48+(s.width-64)/2}));}''')
    assert page.evaluate('card.marker===marker1 && card.marker!==null')
    for width in [340,620,930]:
        page.evaluate('(w)=>document.querySelector("main").style.width=w+"px"',width)
        page.wait_for_timeout(120)
        assert page.evaluate('q("spectrum").clientWidth===q("waterfall").clientWidth')
        assert page.evaluate('card.shadowRoot.querySelector(".shell").scrollWidth<=card.clientWidth+1')
    page.evaluate('document.querySelector("main").style.width="620px";q("zoom").value="all";q("zoom").dispatchEvent(new Event("change"));')
    page.wait_for_timeout(150)
    if os.environ.get('SURVEY_SCREENSHOT'):page.screenshot(path=os.environ['SURVEY_SCREENSHOT'],full_page=True)
    page.locator('lora-spectrum-card').locator('#stop').click()
    page.locator('lora-spectrum-card').locator('#site summary').click()
    page.locator('lora-spectrum-card').locator('#site-start').click()
    assert page.evaluate('card.phase()==="monitor" && q("site-start").disabled && q("start").disabled')
    page.evaluate('''() => {put('sensor.site0','Proxy PHY | 868300 kHz / SF8 / BW 250000 Hz / CR4/5 | observed 30 s | RX 1 | preamble 2 | header 1 | errors 0 | peak -85.0 dBm');push();}''')
    assert page.evaluate('q("site-time-0").textContent==="30 s" && q("site-peak-0").textContent==="-85.0 dBm" && q("site-tag-0").textContent==="RX detected"')
    assert page.evaluate('q("site-count").textContent==="0/10" && q("site-scan").dataset.active==="true" && !q("site-stop").disabled')
    page.evaluate('''() => {window.siteNode=q('site-row-0');window.siteButton=q('site-start');window.siteRect=JSON.stringify(siteButton.getBoundingClientRect());put('sensor.status','Monitor - site survey 2/2; Meshtastic Medium Fast candidate');put('sensor.site3','Meshtastic Medium Fast candidate | 869525 kHz / SF9 / BW 250000 Hz / CR4/5 | observed 15 s | RX 5 | preamble 11 | header 5 | errors 1 | peak -93.0 dBm');put('sensor.site1','Meshtastic Long Fast candidate | 869525 kHz / SF11 / BW 250000 Hz / CR4/5 | observed 30 s | RX 0 | preamble 1 | header 0 | errors 0 | peak n/a');put('sensor.site2','Meshtastic Medium Slow candidate | 869525 kHz / SF10 / BW 250000 Hz / CR4/5 | observed 30 s | RX 0 | preamble 0 | header 0 | errors 0 | peak n/a');push();}''')
    assert page.evaluate('q("site-count").textContent==="8/10" && q("site-seg-8").dataset.state==="current" && q("site-row-3").dataset.current==="true"')
    assert page.evaluate('q("site-rx").textContent==="6" && q("site-detected").textContent==="2/5" && q("site-observed").textContent==="105 s"')
    assert page.evaluate('q("site-tag-1").textContent==="Activity only" && q("site-tag-2").textContent==="No activity" && q("site-peak-1").textContent==="—"')
    assert page.evaluate('q("site-row-0")===siteNode && q("site-start")===siteButton && JSON.stringify(siteButton.getBoundingClientRect())===siteRect')
    assert page.evaluate('getComputedStyle(q("site-scan").querySelector(".site-radar"),"::before").animationName==="site-rotate"')
    for width in [340,620,930]:
        page.evaluate('(w)=>document.querySelector("main").style.width=w+"px"',width)
        page.wait_for_timeout(80)
        assert page.evaluate('q("site").scrollWidth<=q("site").clientWidth+1')
    page.evaluate('document.querySelector("main").style.width="620px"')
    page.evaluate("put('sensor.status','Monitor - site survey 2/2; Custom Fast; slot 4');put('sensor.site3','Custom Fast | 869525 kHz / SF9 / BW 250000 Hz / CR4/5 | observed 15 s | RX 5 | preamble 11 | header 5 | errors 1 | peak -93.0 dBm | slot 4 | Meshtastic 3 / other 1 / unread 1');push()")
    assert page.evaluate('q("site-count").textContent==="8/10" && q("site-row-3").querySelector("strong").textContent==="Custom Fast" && q("site-tag-3").textContent==="Header match" && q("site-result-3").textContent.includes("Meshtastic header 3/5")')
    if os.environ.get('SITE_SCREENSHOT'):page.locator('lora-spectrum-card').locator('#site').screenshot(path=os.environ['SITE_SCREENSHOT'])
    page.evaluate('put("sensor.site_summary","complete; operational restored; candidate PHYs only");put("sensor.status","Gateway mode - site survey ended");push()')
    assert page.evaluate('q("site-count").textContent==="10/10" && q("site-scan").dataset.active==="false" && q("site-state").textContent==="Scan complete"')
    page.locator('lora-spectrum-card').locator('#site-sort').select_option('activity')
    assert page.evaluate('q("site-row-3").style.order==="0"')
    page.evaluate('put("sensor.status","unavailable");push()')
    assert page.evaluate('q("site-state").textContent==="Gateway unavailable" && q("site-start").disabled')
    page.evaluate('put("sensor.status","Gateway mode - idle");push()')
    page.locator('lora-spectrum-card').locator('#site-start').click()
    assert page.evaluate('q("site-count").textContent==="0/10"')
    page.evaluate('put("sensor.site_summary","stopped; operational restored; candidate PHYs only");put("sensor.status","Gateway mode - site survey ended");push()')
    assert page.evaluate('q("site-state").textContent==="Scan stopped" && q("site-count").textContent==="0/10"')
    page.locator('lora-spectrum-card').locator('#site-start').click()
    page.locator('lora-spectrum-card').locator('#stop').click()
    assert page.evaluate('!q("site-start").disabled')
    assert page.evaluate('calls.some(x=>x[0]==="button" && x[1]==="press" && x[2].entity_id==="button.site")')
    assert not errors,errors
    print('PASS: Chromium — 100 coherent frames, mixed frame rejection, stable controls, edit preservation, validation, confirmed service calls, zoom, aligned cursor, 340/620/930px layouts, unknown first-press buttons, unavailable/missing interlock, Site Survey progress/animation/metrics/sorting/stop/responsive layout, no JS errors')
    browser.close()
