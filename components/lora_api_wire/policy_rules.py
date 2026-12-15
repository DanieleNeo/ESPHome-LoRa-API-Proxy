"""Pure policy rules for the qualified 868.3 MHz bootstrap profile."""
import math

# Legacy qualified centres. LICENSED requires explicit additional channels.
# LABORATORY explicitly opts into its separate grid; an allowlist may narrow it.
OPERATING_CHANNELS = (868100,868150,868200,868250,868300,868350,868400,868450,868500,869525)

SCAN_MODULATIONS = ('SF7_BW125_CR45_P8','SF8_BW125_CR45_P8','SF9_BW125_CR45_P8','SF9_BW250_CR46_P12')

def scan_presets(p):
    return tuple(p.get('scan_modulations', SCAN_MODULATIONS))

def scan_mask(p):
    return sum(1 << i for i,v in enumerate(SCAN_MODULATIONS) if v in scan_presets(p))

LAB_CHANNELS = tuple(range(863075,869926,25))
def allowed_channels(p):
    default=LAB_CHANNELS if p['profile']=='LABORATORY' else OPERATING_CHANNELS if p['profile']=='EU868' else (868300,)
    return tuple(p.get('allowed_operating_channels', default))

def channel_mask(p):
    return sum(1 << i for i,f in enumerate(OPERATING_CHANNELS) if f in allowed_channels(p))


def policy_error(p):
    presets=scan_presets(p)
    if SCAN_MODULATIONS[0] not in presets or len(set(presets))!=len(presets) or any(v not in SCAN_MODULATIONS for v in presets):
        return 'SCAN modulations must be unique qualified presets and include SF7_BW125_CR45_P8'
    channels=allowed_channels(p)
    if 868300 not in channels or len(set(channels))!=len(channels) or any(f not in (LAB_CHANNELS if p['profile']=='LABORATORY' else OPERATING_CHANNELS) for f in channels):
        return 'Operating channels must be unique qualified kHz values and include bootstrap 868300'
    if not math.isfinite(p['antenna_net_gain_dbd']) or not math.isfinite(p['duty_cycle_percent']):
        return 'RF policy values must be finite'
    fast=p.get('fast_high_band_duty_cycle_percent',0)
    if not math.isfinite(fast) or fast<0 or fast>10 or (fast and (p['profile']!='EU868' or fast<p['duty_cycle_percent'] or 869525 not in channels)):
        return 'FAST high-band duty requires EU868, 869525 in the allowlist and an explicit ceiling between ordinary duty and 10%'
    if p['max_tx_power'] > p['hardware_max_tx_power']:
        return 'TX limit exceeds configured hardware capability'
    if p.get('allow_lab_airtime_override', False) and p['profile'] != 'LABORATORY':
        return 'Airtime override requires an explicit LABORATORY policy'
    if p['profile'] == 'EU868':
        if p['max_tx_power'] > math.floor(14 - p['antenna_net_gain_dbd']):
            return 'TX limit exceeds EU868 ERP budget on 868.3 MHz'
        if p['duty_cycle_percent'] > 1:
            return 'EU868 bootstrap duty cycle must not exceed 1%'
    if p.get('initial_tx_power', 10) > p['max_tx_power']:
        return 'Initial TX power exceeds local policy'
    return None
