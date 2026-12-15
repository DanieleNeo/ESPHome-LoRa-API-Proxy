"""Validate the local RF policy for the fixed 868.3 MHz bootstrap channel."""
from .policy_rules import policy_error, allowed_channels, channel_mask, SCAN_MODULATIONS, scan_presets, scan_mask
import esphome.config_validation as cv
import esphome.final_validate as fv

POLICY_SCHEMA = cv.Schema({
    cv.Optional('profile', default='EU868'): cv.one_of('EU868', 'LICENSED', 'LABORATORY', upper=True),
    cv.Optional('hardware_max_tx_power', default=22): cv.int_range(min=0, max=22),
    cv.Optional('initial_tx_power', default=10): cv.int_range(min=-3, max=22),
    cv.Optional('max_tx_power', default=10): cv.int_range(min=-3, max=22),
    cv.Optional('antenna_net_gain_dbd', default=0): cv.float_range(min=-20, max=30),
    cv.Optional('scan_modulations'): cv.ensure_list(cv.one_of(*SCAN_MODULATIONS, upper=True)),
    cv.Optional('allowed_operating_channels'): cv.ensure_list(cv.int_range(min=863075,max=869925)),
    cv.Optional('allow_lab_airtime_override', default=False): cv.boolean,
    cv.Optional('fast_high_band_duty_cycle_percent', default=0): cv.float_range(min=0, max=10),
    cv.Optional('duty_cycle_percent', default=1): cv.float_range(min=0.01, max=100),
})

def validate_policy(p):
    error = policy_error(p)
    if error:
        raise cv.Invalid(error)
    p['allowed_operating_channels']=list(allowed_channels(p))
    p['scan_modulations']=list(scan_presets(p))
    return p

def validate_hardware(c, policy):
    radio = fv.get_declaring_config(c['radio_id'])
    # All airtime calculations and the current migration logic assume this exact PHY.
    expected = {'frequency':868300000, 'bandwidth':'125_0kHz', 'spreading_factor':7,
                'coding_rate':'CR_4_5', 'preamble_size':8, 'pa_power':policy['initial_tx_power'],
                'modulation':'LORA', 'rx_start':True, 'crc_enable':True,
                'payload_length':0, 'sync_value':[0x14,0x24]}
    for key, value in expected.items():
        if radio.get(key) != value:
            raise cv.Invalid(f'LoRa API Proxy requires bootstrap {key}: {value!r}')
    if str(radio.get('hw_version', '')).lower() == 'sx1261' and policy['hardware_max_tx_power'] > 15:
        raise cv.Invalid('SX1261 hardware limit is 15 dBm')
    return c

def duty_ms(p):
    return int(p['duty_cycle_percent'] * 36000)
