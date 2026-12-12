"""Policy validation is independent of ESPHome and radio hardware."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'components'/'lora_api_wire'))
from policy_rules import policy_error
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
print('PASS: EU868 ERP/duty policy, explicit authorized/lab caps, hardware ceiling')
