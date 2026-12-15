#!/usr/bin/env python3
"""Offline config policy, fixture secrets and example partition contracts."""
import base64
import copy
from pathlib import Path
import sys
import yaml
ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'components'), str(ROOT/'tools')]
from lora_api_wire.ota_deployment_rules import embedded_upload_key_error, gateway_deployment_error, node_deployment_error
from ota_target_preflight import check
from run_ota_target_build import fixture_secrets, CONFIGS

s = fixture_secrets()
keys = [s[x] for x in ('gateway_api_key','tracker_api_key','lora_radio_key','lap_test_node_key','lap_test_upload_key')]
assert len(set(keys)) == 5 and all(len(base64.b64decode(k, validate=True)) == 32 for k in keys)
assert s['lap_test_signing_public'].startswith('04') and len(s['lap_test_signing_public']) == 130
assert fixture_secrets()['lap_test_upload_key'] != s['lap_test_upload_key']
class FixtureLoader(yaml.SafeLoader):
    pass
FixtureLoader.add_constructor('!secret', lambda l,n: s[l.construct_scalar(n)])
FixtureLoader.add_constructor('!lambda', lambda l,n: l.construct_scalar(n))
FixtureLoader.add_constructor('!include', lambda l,n: l.construct_scalar(n))
def load(name):
    return yaml.load((ROOT/name).read_text(), Loader=FixtureLoader)
gw,node = (load(n) for n in CONFIGS)
gbase = load(gw['packages']['base'])
nbase = load(node['packages']['base'])
c = dict(gbase['lora_api_gateway'], **gw['lora_api_gateway'])
n = dict(nbase['lora_api_node'], **node['lora_api_node'])
assert gateway_deployment_error(c) is None
assert node_deployment_error(nbase, n) is None
assert embedded_upload_key_error(c, gbase) is None
for bad in (*keys[:-1], 'bad', base64.b64encode(bytes(32)).decode(), base64.b64encode(b'a'*31).decode()):
    other = copy.deepcopy(c); other['ota_deployment']['embedded_upload_key'] = bad
    error = embedded_upload_key_error(other, gbase)
    assert error and bad not in error
other = copy.deepcopy(c); del other['ota_deployment']['embedded_upload_key']
assert embedded_upload_key_error(other, {}) is None
assert gw['lora_api_gateway']['ota_deployment']['health_check'].strip() == 'return false;'
assert node['lora_api_node']['ota_deployment']['health_check'].strip() == 'return false;'
assert node['esp32']['framework']['sdkconfig_options']['CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE'] == 'y'
assert check(ROOT/gw['esp32']['partitions'], 'gateway', 8*1048576, 0x240000, 0x180000) == 7
assert check(ROOT/node['esp32']['partitions'], 'node', 4*1048576, 0x1e0000) == 5
print('PASS: opt-in PSK domain separation including native API, invalid keys, default runtime-only mode')
print('PASS: independent disposable fixture keys, valid signing public key, node/gateway policy compatibility')
print('PASS: both build-only configurations keep health false; rollback option and static partition capacity')
