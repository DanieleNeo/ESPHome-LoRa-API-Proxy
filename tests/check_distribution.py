"""Static checks, not ESPHome validation or target compilation."""
from pathlib import Path
import re
import yaml
ROOT=Path(__file__).resolve().parents[1]
class Loader(yaml.SafeLoader): pass
Loader.add_constructor('!secret',lambda loader,node: ('secret',loader.construct_scalar(node)))
def load(p): return yaml.load(p.read_text(encoding='utf-8'),Loader=Loader)
for name, selected in [('proxy',['lora_api_gateway','lora_api_wire','lora_radio']),('tracker',['lora_api_node','lora_api_wire'])]:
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
    if name=='tracker':
        assert not ({'wifi','api','ota','mqtt'} & set(remote))
        for k in ('uart','gps','sensor','switch','lora_api_node'): assert remote[k]==old[k]
    else:
        assert remote['api']==old['api'] and remote['ota']==old['ota']
        assert remote['wifi']==old['wifi']
        assert remote['lora_api_gateway']['mdns_discovery'] is True
        assert remote['lora_api_gateway']['port']==6054
    print(f'PASS: {name} standalone remote/local equivalence, secrets, unchanged radio and hardware settings')
print('PASS: no required packages; legacy package files still available')
