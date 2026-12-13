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
