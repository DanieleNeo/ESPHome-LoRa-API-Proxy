"""Policy validation is independent of ESPHome and radio hardware."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'components'/'lora_api_wire'))
from policy_rules import policy_error, channel_mask, OPERATING_CHANNELS, allowed_channels
p=dict(profile='EU868',hardware_max_tx_power=22,max_tx_power=14,antenna_net_gain_dbd=0,duty_cycle_percent=1)
assert policy_error(p) is None
assert policy_error(dict(p,max_tx_power=15))
assert policy_error(dict(p,antenna_net_gain_dbd=float('nan')))
assert policy_error(dict(p,duty_cycle_percent=float('nan')))
assert policy_error(dict(p,antenna_net_gain_dbd=2))
assert policy_error(dict(p,max_tx_power=12,antenna_net_gain_dbd=2)) is None
assert policy_error(dict(p,duty_cycle_percent=10))
assert policy_error(dict(p,profile='LICENSED',max_tx_power=22,duty_cycle_percent=100)) is None
assert policy_error(dict(p,profile='LICENSED',hardware_max_tx_power=15,max_tx_power=22))
assert policy_error(dict(p,profile='LABORATORY',max_tx_power=22,duty_cycle_percent=100)) is None
assert policy_error(dict(p,max_tx_power=9))
assert policy_error(dict(p,max_tx_power=9,initial_tx_power=8)) is None
assert policy_error(dict(p,allow_lab_airtime_override=True))
assert policy_error(dict(p,profile='LICENSED',allow_lab_airtime_override=True))
assert policy_error(dict(p,profile='LABORATORY',allow_lab_airtime_override=True)) is None
print('PASS: EU868 ERP/duty policy, explicit authorized/lab caps, hardware ceiling and laboratory-only opt-in')

assert channel_mask(p)==1023
assert allowed_channels(dict(p,profile='LICENSED'))==(868300,)
assert channel_mask(dict(p,profile='LABORATORY'))==1023
from policy_rules import LAB_CHANNELS
assert len(LAB_CHANNELS)==275 and LAB_CHANNELS[0]==863075 and LAB_CHANNELS[-1]==869925
assert policy_error(dict(p,profile='LABORATORY',allowed_operating_channels=[863075,868300,869925])) is None
assert policy_error(dict(p,profile='LICENSED',allowed_operating_channels=[863075,868300]))
assert policy_error(dict(p,profile='LABORATORY',allowed_operating_channels=[863000,868300]))
assert policy_error(dict(p,profile='LABORATORY',allowed_operating_channels=[868300,869926]))
assert policy_error(dict(p,allowed_operating_channels=[868300,869525])) is None
assert policy_error(dict(p,allowed_operating_channels=[869525]))
assert policy_error(dict(p,allowed_operating_channels=[868300,868300]))
assert policy_error(dict(p,allowed_operating_channels=[868300,868700]))
import re
header=(Path(__file__).resolve().parents[1]/'components/lora_api_wire/channel.h').read_text()
assert tuple(map(int,re.search(r'OPERATING_CHANNELS=\{([^}]+)\}',header)[1].split(',')))==OPERATING_CHANNELS
print('PASS: channel allowlists, bootstrap requirement and Python/C++ channel-plan parity')

from policy_rules import SCAN_MODULATIONS, scan_mask
assert scan_mask(p)==15
assert scan_mask(dict(p,scan_modulations=[SCAN_MODULATIONS[0],SCAN_MODULATIONS[2]]))==5
assert policy_error(dict(p,scan_modulations=[SCAN_MODULATIONS[1]]))
assert policy_error(dict(p,scan_modulations=[SCAN_MODULATIONS[0]]*2))
assert policy_error(dict(p,scan_modulations=[SCAN_MODULATIONS[0],'UNKNOWN']))
print('PASS: finite SCAN modulation catalog, bootstrap preset and subset validation')

rows=re.search(r'SCAN_PRESETS=\{([^;]+)\};',header)[1]
parsed=['SF7_BW125_CR45_P8']
for bw,sf,cr,pre in re.findall(r'Phy\{BOOTSTRAP_KHZ,(\d+),(\d+),(\d+),(\d+)\}',rows):
    parsed.append(f'SF{sf}_BW{bw}_CR4{cr}_P{pre}')
assert tuple(parsed)==SCAN_MODULATIONS
print('PASS: Python/C++ SCAN preset parity')

assert policy_error(dict(p,fast_high_band_duty_cycle_percent=10)) is None
assert policy_error(dict(p,fast_high_band_duty_cycle_percent=0)) is None
for bad in (-1,0.5,10.01,float('nan'),float('inf')):
    assert policy_error(dict(p,fast_high_band_duty_cycle_percent=bad))
assert policy_error(dict(p,fast_high_band_duty_cycle_percent=10,allowed_operating_channels=[868300]))
for profile in ('LABORATORY','LICENSED'):
    assert policy_error(dict(p,profile=profile,fast_high_band_duty_cycle_percent=10))
print('PASS: FAST opt-in high-band policy, invalid limits, allowlist and profile rejection')

from ota_credentials_rules import gateway_credentials_error, node_credentials_error
from base64 import b64encode
shared=b64encode(bytes([1])*32).decode(); k1=b64encode(bytes([2])*32).decode(); k2=b64encode(bytes([3])*32).decode()
a={'mac':'02:00:00:00:00:01','key':k1}; b={'mac':'02:00:00:00:00:02','key':k2}
assert gateway_credentials_error(shared,[a,b]) is None
assert gateway_credentials_error(shared,[a,dict(b,key=k1)])
assert gateway_credentials_error(shared,[a,dict(b,mac=a['mac'])])
assert gateway_credentials_error(shared,[dict(a,key=shared)])
assert gateway_credentials_error(shared,[dict(a,mac='01:00:00:00:00:01')])
assert gateway_credentials_error(shared,[dict(a,mac='00:00:00:00:00:00')])
assert gateway_credentials_error(shared,[dict(a,key='invalid')])
assert gateway_credentials_error(shared,[a]*9)
assert node_credentials_error(shared,k1) is None and node_credentials_error(shared,shared)
print('PASS: static OTA credential schema, duplicate MAC/root rejection, malformed and shared key rejection')

from ota_deployment_rules import node_deployment_error, signing_key_bytes
cfg={'radio_discovery':True,'ota_radio_key':'individual','ota_deployment':{'public_key':'04'+'01'*64}}
assert not node_deployment_error({},cfg)
for conflict in ('safe_mode','ota','web_server'):
    assert node_deployment_error({conflict:{}},cfg)
assert node_deployment_error({},dict(cfg,radio_discovery=False))
assert node_deployment_error({},dict(cfg,ota_radio_key=''))
assert not node_deployment_error({'ota':{}},{})
for key in ('00'+'01'*64,'04'+'00'*64,'04ff','04'+'zz'*64):
    try: signing_key_bytes(key)
    except ValueError: pass
    else: raise AssertionError('accepted invalid signing key encoding')
print('PASS: opt-in node OTA deployment credential and competing writer checks')
