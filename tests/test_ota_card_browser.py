"""Real Chromium, simulated HA entities/services; no device access."""
from pathlib import Path
import os
from playwright.sync_api import sync_playwright
root=Path(__file__).resolve().parents[1]
with sync_playwright() as pw:
    browser=pw.chromium.launch(executable_path=os.environ.get('CHROMIUM','/usr/bin/chromium'),args=['--no-sandbox'])
    page=browser.new_page(viewport={'width':1000,'height':1000})
    errors=[];page.on('pageerror',lambda e: errors.append(str(e)))
    page.set_content('<style>body{font:14px Arial;--primary-text-color:#eee;--secondary-text-color:#aaa;--card-background-color:#20242b;--primary-color:#2994d1;background:#20242b;color:#eee}ha-card{display:block}</style><main style="width:620px"></main>')
    page.add_script_tag(path=str(root/'frontend/lora-spectrum-card.js'))
    page.evaluate('''() => {
      window.mac='02:00:00:00:00:01';window.other='02:00:00:00:00:02';window.calls=[];window.states={};window.put=(id,state,attributes={})=>states[id]={state,attributes};
      window.cfg={target_select:'select.target',buttons:{}};for(const k of ['job_state','fast_state','selected_target','progress','upload_state','result'])cfg[k]='sensor.'+k;
      for(const k of ['open_upload','close_upload','prepare_normal','prepare_fast','prepare_delta_normal','prepare_delta_fast','enter_fast','start_resume','pause','return_fast','cancel','activate','reconcile']){cfg.buttons[k]='button.'+k;put(cfg.buttons[k],'unknown');}
      put('select.target',mac,{options:[mac,other]});put('sensor.selected_target',mac);put('sensor.job_state','Empty');put('sensor.fast_state','Idle');put('sensor.progress','Not available');put('sensor.upload_state','Closed | stored 0 B');put('sensor.result','Idle');
      window.card=document.createElement('lora-ota-card');document.querySelector('main').append(card);card.setConfig(cfg);window.panel=card.panel;window.q=id=>panel.q(id);
      window.fail=false;window.push=()=>card.hass={states:{...states},callService:async(...a)=>{calls.push(a);if(fail)throw Error('offline');}};push();
    }''')
    assert page.evaluate('!q("open_upload").disabled && q("prepare_normal").disabled && calls.length===0')
    page.evaluate('q("open_upload").click()');page.wait_for_timeout(20)
    assert page.evaluate('calls.length===1 && calls[0][2].entity_id==="button.open_upload" && q("notice").textContent.includes("success is not implied") && q("upload").textContent==="Closed"')
    page.evaluate('q("target").value=other;q("target").dispatchEvent(new Event("change"))');page.wait_for_timeout(20)
    assert page.evaluate('calls.at(-1)[1]==="select_option" && calls.at(-1)[2].option===other && q("target").value===mac')
    page.evaluate('put("sensor.upload_state","Closed | stored 200 B");put("sensor.job_state",`Pending | ${mac} | release 42 | mode FAST`);push();window.stable=q("start_resume")')
    assert page.evaluate('q("start_resume").disabled && !q("enter_fast").disabled && q("activate").disabled && q("mode").textContent==="FAST"')
    page.evaluate('put("sensor.fast_state","Ready");push()');assert page.evaluate('!q("start_resume").disabled')
    page.evaluate('put("sensor.fast_state","Idle");put("sensor.job_state",`Running | ${mac} | release 42`);put("sensor.progress","4096 / 8192 B committed");push()')
    assert page.evaluate('q("progress").value===50 && q("start_resume")===stable && q("activate").disabled')
    page.evaluate('for(let i=0;i<100;i++){put("sensor.progress",`${i} / 8192 B committed`);push()}')
    assert page.evaluate('q("start_resume")===stable')
    page.evaluate('put("sensor.job_state",`Staged - not installed | ${mac} | release 42`);put("sensor.progress","8192 / 8192 B verified");push()')
    assert page.evaluate('q("progress").value===100 && q("outcome").textContent.includes("not confirmed installed") && !q("activate").disabled')
    page.evaluate('window.before=calls.length;q("activate").click()');assert page.evaluate('!q("confirm").hidden && calls.length===before')
    page.evaluate('put("sensor.fast_state","Returning");push()');assert page.evaluate('q("confirm").hidden && q("activate").disabled && calls.length===before')
    page.evaluate('put("sensor.fast_state","Idle");push();q("activate").click();q("confirm-yes").click()');page.wait_for_timeout(20)
    assert page.evaluate('calls.length===before+1 && calls.at(-1)[2].entity_id==="button.activate" && q("outcome").textContent.includes("not confirmed installed")')
    page.evaluate('put("sensor.job_state",`Staged - not installed | ${mac} | release 42 | Checking installed proof`);push()');assert page.evaluate('q("activate").disabled && q("reconcile").disabled')
    page.evaluate('put("sensor.job_state",`Confirmed | ${mac} | release 42`);push()');assert page.evaluate('q("outcome").textContent.includes("last authenticated proof") && !q("prepare_delta_fast").disabled')
    page.evaluate('put("sensor.job_state","unavailable");push()');assert page.evaluate('q("progress").hidden && q("activate").disabled && q("open_upload").disabled && !q("pause").disabled')
    page.evaluate('window.fail=true;q("pause").click()');page.wait_for_timeout(20);assert page.evaluate('q("notice").textContent.includes("offline")')
    for width in [340,620,930]:
        page.evaluate('(w)=>document.querySelector("main").style.width=w+"px"',width)
        assert page.evaluate('panel.shadowRoot.querySelector(".ota-shell").scrollWidth<=panel.clientWidth+1')
    page.evaluate('''() => {window.survey=document.createElement('lora-spectrum-card');document.querySelector('main').append(survey);const sc={entities:Array.from({length:6},(_,i)=>'sensor.chunk'+i),ota:cfg};survey.setConfig(sc);survey.hass={states:{...states},callService:async()=>{}};}''')
    assert page.evaluate('!survey.q("ota-section").hidden && survey.q("ota-panel").q("mac").textContent===mac')
    page.evaluate('survey.setConfig({entities:Array.from({length:6},(_,i)=>"sensor.chunk"+i)})');assert page.evaluate('survey.q("ota-section").hidden')
    assert not errors,errors
    browser.close()
print('PASS: Chromium OTA standalone and embedded, stable controls, no optimistic outcome, explicit confirmation, stale state, unavailable telemetry, service rejection, responsive widths')
