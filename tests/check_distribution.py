"""Static checks, not ESPHome validation or target compilation."""
from pathlib import Path
import re
import yaml
ROOT=Path(__file__).resolve().parents[1]
class Loader(yaml.SafeLoader): pass
Loader.add_constructor('!secret',lambda loader,node: ('secret',loader.construct_scalar(node)))
def load(p): return yaml.load(p.read_text(encoding='utf-8'),Loader=Loader)
for name, selected in [('proxy',['lora_api_gateway','lora_api_wire','lora_radio']),('tracker',['lora_api_node','lora_api_wire','lora_survey_core'])]:
    remote=load(ROOT/f'{name}.yaml');local=load(ROOT/f'{name}.local.yaml')
    assert 'packages' not in remote and 'packages' not in local
    rc=remote.pop('external_components')[0];lc=local.pop('external_components')[0]
    assert remote==local
    assert rc['source']=={'type':'git','url':('secret','lora_proxy_repository'),'ref':('secret','lora_proxy_ref')}
    assert rc['refresh']=='always'
    assert lc['source']=={'type':'local','path':'components'}
    assert rc['components']==lc['components']==selected
    for c in selected: assert (ROOT/'components'/c/'__init__.py').is_file()
    old_text=(ROOT/'packages'/f'{name}.yaml').read_text()
    old=yaml.load(re.sub(r'\$\{(\w+)\}',r'!secret \1',old_text),Loader=Loader)
    assert remote['sx126x']==old['sx126x'] and remote['spi']==old['spi']
    assert remote['sx126x']['id']=='sx1262_hw'
    assert remote['sx126x']['id'] not in set(remote) | set(selected)
    manager=remote['lora_radio'] if name=='proxy' else remote['lora_api_node']
    assert manager['radio_id']==remote['sx126x']['id']
    if name=='tracker':
        assert not ({'wifi','api','ota','mqtt'} & set(remote))
        for k in ('uart','gps','sensor','switch','lora_api_node'): assert remote[k]==old[k]
        assert 'sensors' not in manager and manager['nmea_fix_guard'] is True
        assert len(remote['gps'])==9 and remote['sensor'][0]['device_class']=='voltage'
    else:
        assert remote['api']==old['api'] and remote['ota']==old['ota']
        assert remote['wifi']==old['wifi']
        assert remote['lora_api_gateway']['mdns_discovery'] is True
        assert remote['lora_api_gateway']['require_association'] is True
        assert old['lora_api_gateway']['require_association'] is True
        assert remote['lora_api_gateway']['port']==6054
    print(f'PASS: {name} standalone remote/local equivalence, secrets, unchanged radio and hardware settings')
print('PASS: no required packages; legacy package files still available')
remote=load(ROOT/'survey.yaml');local=load(ROOT/'survey.local.yaml')
rc=remote.pop('external_components')[0];lc=local.pop('external_components')[0]
assert remote==local and rc['components']==lc['components']==['lora_survey','lora_survey_core']
assert lc['source']=={'type':'local','path':'components'}
assert not ({'sx126x','lora_api_gateway','lora_api_node','lora_radio'} & set(remote))
s=remote['lora_survey'];assert len(s['chunks'])==6 and (s['end_khz']-s['start_khz'])//s['step_khz']+1==141
print('PASS: standalone RX-only survey YAML remote/local parity, exclusive radio ownership, 141 bins and six chunks')

remote=load(ROOT/'proxy.survey.yaml');local=load(ROOT/'proxy.survey.local.yaml')
rc=remote.pop('external_components')[0];lc=local.pop('external_components')[0]
assert remote==local and rc['components']==lc['components']==['lora_api_gateway','lora_api_wire','lora_radio','lora_gateway_survey','lora_survey_core']
shared=remote.pop('lora_gateway_survey');base=load(ROOT/'proxy.yaml');base.pop('external_components')
assert remote==base and shared['busy_gpio']==13 and shared['dio1_gpio']==14 and len(shared['chunks'])==6
print('PASS: shared survey example uses identical gateway configuration, Wi-Fi/API/OTA and existing radio pins; no second SPI owner')
