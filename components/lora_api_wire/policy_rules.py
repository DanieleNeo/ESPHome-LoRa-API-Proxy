"""Pure policy rules for the qualified 868.3 MHz bootstrap profile."""
import math

def policy_error(p):
    if not math.isfinite(p['antenna_net_gain_dbd']) or not math.isfinite(p['duty_cycle_percent']):
        return 'RF policy values must be finite'
    if p['max_tx_power'] > p['hardware_max_tx_power']:
        return 'TX limit exceeds configured hardware capability'
    if p['profile'] == 'EU868':
        if p['max_tx_power'] > math.floor(14 - p['antenna_net_gain_dbd']):
            return 'TX limit exceeds EU868 ERP budget on 868.3 MHz'
        if p['duty_cycle_percent'] > 1:
            return 'EU868 bootstrap duty cycle must not exceed 1%'
    if p.get('initial_tx_power', 10) > p['max_tx_power']:
        return 'Initial TX power exceeds local policy'
    return None
