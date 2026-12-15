import copy,sys
from pathlib import Path
import yaml
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'components'))
from lora_api_wire.ota_controls_rules import controls_error
from run_ota_target_build import fixture_secrets
secrets=fixture_secrets()
class Loader(yaml.SafeLoader):pass
Loader.add_constructor('!secret',lambda l,n:secrets[l.construct_scalar(n)])
for tag in ('!lambda','!include'):Loader.add_constructor(tag,lambda l,n:l.construct_scalar(n))
base=yaml.load((ROOT/'proxy.local.yaml').read_text(),Loader=Loader)
fixture=yaml.load((ROOT/'ota-gateway-qualification.local.yaml').read_text(),Loader=Loader)
assert 'lora_ota_controls' not in base['external_components'][0]['components']
assert fixture['external_components']==[{'source':{'type':'local','path':'components'},'components':['lora_ota_controls']}]
g=dict(base['lora_api_gateway'],**fixture['lora_api_gateway']);c=fixture['lora_ota_controls']
assert controls_error(c,g,base) is None
assert c['local_consent'].strip()=='return false;'
assert controls_error(c,g,{})
for field,value in [('target','02:00:00:00:00:02'),('board','wrong'),('minimum_release',2),('inactive_capacity',4096),('public_key','bad')]:
 bad=copy.deepcopy(c);bad['targets'][0][field]=value;assert controls_error(bad,g,base),field
bad=copy.deepcopy(c);bad['targets']*=2;assert controls_error(bad,g,base)
bad=copy.deepcopy(c);other=copy.deepcopy(bad['targets'][0]);other['target']='02:00:00:00:00:02';bad['targets'].append(other);assert controls_error(bad,g,base)
more=copy.deepcopy(g);more['ota_node_credentials'].append({'mac':other['target'],'key':secrets['tracker_api_key']});assert controls_error(bad,more,base) is None
no_key=copy.deepcopy(g);del no_key['ota_deployment']['embedded_upload_key'];assert controls_error(c,no_key,base)
print('PASS: native encrypted API required, initial policy binding, unique individually credentialed target list, explicit PSK, fixture consent false')
