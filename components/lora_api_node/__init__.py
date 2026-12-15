import base64
import re
import math
import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.components.lora_api_wire.policy import POLICY_SCHEMA, validate_policy, validate_hardware, duty_ms, channel_mask, scan_mask, allowed_channels
from esphome.components.lora_api_wire.ota_credentials_rules import node_credentials_error
from esphome.components.lora_api_wire.ota_deployment_rules import node_deployment_error, signing_key_bytes
from esphome.components import sensor, sx126x
from esphome.components.esp32 import require_mbedtls_ecp
DEPENDENCIES = ['esp32','sx126x']
AUTO_LOAD = ['lora_api_wire','lora_survey_core']
ns = cg.esphome_ns.namespace('lora_api_node')
Node = ns.class_('LoraApiNode',cg.Component)
def radio_key(value):
    value=cv.string_strict(value)
    try:
        raw=base64.b64decode(value,validate=True)
        if len(raw)==32 and any(raw): return value
    except Exception: pass
    raise cv.Invalid('Expected a nonzero 32-byte base64 key')
def id_str(v):
    v=cv.string_strict(v)
    if not re.fullmatch('[a-z][a-z0-9_]{0,30}',v): raise cv.Invalid('Invalid stable object ID')
    return v
def ota_board(v):
    v=cv.string_strict(v)
    if not re.fullmatch(r"[a-z0-9_-]{1,31}",v): raise cv.Invalid("Invalid manifest board identifier")
    return v

def signing_key(v):
    v=cv.string_strict(v)
    try: signing_key_bytes(v)
    except ValueError as e: raise cv.Invalid(str(e)) from e
    return v

def check(c):
    if 'ota_radio_key' in c:
        error=node_credentials_error(c['radio_key'],c['ota_radio_key'])
        if error: raise cv.Invalid(error)
        if not c['radio_discovery']: raise cv.Invalid('OTA credentials require authenticated discovery')
    if 'sensors' in c:
        ids=[e['object_id'] for e in c['sensors']]
        if not 1<=len(ids)<=(32 if c['extended_catalog'] else 16) or len(set(ids))!=len(ids): raise cv.Invalid('Expected 1-32 distinct sensors (1-16 with legacy catalog)')
        if c['exclude_sensors'] or c['exclude_entities'] or c['export_actuators']: raise cv.Invalid('exclude_sensors, exclude_entities and export_actuators are only supported in automatic mode')
    if c['export_actuators'] and (not c['radio_discovery'] or len(set(c['export_actuators']))!=len(c['export_actuators'])):
        raise cv.Invalid('Actuators require authenticated discovery and unique object IDs')
    if len(set(c['event_entities']))!=len(c['event_entities']): raise cv.Invalid('event_entities must contain unique object IDs')
    if c['event_entities'] and not c['event_updates']: raise cv.Invalid('event_entities requires event_updates')
    if (c['event_thresholds'] or c['gps_min_distance']>0) and not c['event_updates']: raise cv.Invalid('Thresholds require event_updates')
    ids=[e['object_id'] for e in c['event_thresholds']]
    if len(set(ids))!=len(ids) or any(not math.isfinite(e['threshold']) for e in c['event_thresholds']) or not math.isfinite(c['gps_min_distance']): raise cv.Invalid('Thresholds must be finite and unique')
    if c['gps_min_distance']>0 and any(i in ('latitude','longitude') for i in ids): raise cv.Invalid('GPS distance and individual coordinate thresholds are mutually exclusive')
    return c
def network_id(v):
    v=cv.string_strict(v)
    if not 1<=len(v)<=31 or any(c not in 'abcdefghijklmnopqrstuvwxyz0123456789-' for c in v):
        raise cv.Invalid('Network ID must contain 1-31 lowercase letters, digits or hyphens')
    return v
CONFIG_SCHEMA=cv.All(cv.Schema({cv.Optional('radio_discovery',default=True):cv.boolean,cv.Optional('discovery_mode',default='RENDEZVOUS'):cv.one_of('RENDEZVOUS','SCAN',upper=True),cv.Optional('network_id',default='home'):network_id,cv.Optional('radio_policy',default={}):cv.All(POLICY_SCHEMA,validate_policy),cv.GenerateID():cv.declare_id(Node),cv.Required('radio_id'):cv.use_id(sx126x.SX126x),cv.Required('radio_key'):cv.sensitive(radio_key),cv.Optional('ota_radio_key'):cv.sensitive(radio_key),cv.Optional('ota_deployment'):cv.Schema({cv.Required('board'):ota_board,cv.Required('public_key'):signing_key,cv.Required('minimum_release'):cv.int_range(min=1,max=2**63-1),cv.Required('health_check'):cv.returning_lambda}),cv.Optional('node_name'):cv.string_strict,cv.Optional('friendly_name'):cv.string_strict,cv.Optional('extended_catalog',default=True):cv.boolean,cv.Optional('delta_updates',default=True):cv.boolean,cv.Optional('adaptive_compression',default=True):cv.boolean,cv.Optional('traffic_spacing',default=True):cv.boolean,cv.Optional('adaptive_power_trial',default=False):cv.boolean,cv.Optional('remote_passive_survey'):cv.Schema({cv.Required('busy_gpio'):cv.int_range(min=0,max=48),cv.Required('dio1_gpio'):cv.int_range(min=0,max=48)}),cv.Optional('event_updates',default=True):cv.boolean,cv.Optional('event_min_interval',default=10):cv.int_range(min=5,max=3600),cv.Optional('event_entities',default=[]):cv.ensure_list(id_str),cv.Optional('event_thresholds',default=[]):cv.ensure_list(cv.Schema({cv.Required('object_id'):id_str,cv.Required('threshold'):cv.float_range(min=0.000001,max=1e12)})),cv.Optional('gps_min_distance',default=0):cv.float_range(min=0,max=20000000),cv.Optional('export_actuators',default=[]):cv.ensure_list(id_str),cv.Optional('exclude_entities',default=[]):cv.ensure_list(id_str),cv.Optional('exclude_sensors',default=[]):cv.ensure_list(cv.use_id(sensor.Sensor)),cv.Optional('nmea_fix_guard'):cv.boolean,cv.Optional('sensors'):cv.ensure_list(cv.Schema({cv.Required('source_id'):cv.use_id(sensor.Sensor),cv.Required('object_id'):id_str,cv.Required('name'):cv.string_strict,cv.Optional('unit',default=''):cv.string_strict,cv.Optional('device_class',default=''):cv.string_strict,cv.Optional('accuracy_decimals',default=0):cv.int_range(min=0,max=7)}))}).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'),check)
def final_validate(c):
    error=node_deployment_error(fv.full_config.get(),c)
    if error: raise cv.Invalid(error)
    if c['discovery_mode']=='SCAN' and (not c['radio_discovery'] or 'radio_id' not in c):
        raise cv.Invalid('SCAN requires radio discovery and a radio_id')
    if c['adaptive_power_trial'] and not c['radio_discovery']: raise cv.Invalid('Adaptive power trial requires authenticated discovery')
    if 'remote_passive_survey' in c:
        if not c['radio_discovery']: raise cv.Invalid('Remote passive survey requires authenticated discovery')
        radio=fv.get_declaring_config(c['radio_id'])
        for k,setting in [('busy_pin','busy_gpio'),('dio1_pin','dio1_gpio')]:
            pin=radio.get(k)
            if not isinstance(pin,dict) or pin.get('number')!=c['remote_passive_survey'][setting] or pin.get('inverted',False) or any(x in pin for x in ('mcp23017','pcf8574','pca9554','sx1509')): raise cv.Invalid('Remote passive survey requires internal non-inverted radio pins')
    return validate_hardware(c,c['radio_policy']) if 'radio_id' in c else c
FINAL_VALIDATE_SCHEMA=final_validate

async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]); await cg.register_component(var,c)
    cg.add(var.set_scan_discovery(c['discovery_mode']=='SCAN'))
    cg.add(var.set_channel_mask(channel_mask(c['radio_policy'])))
    if c['radio_policy']['profile']=='LABORATORY':
        for f in allowed_channels(c['radio_policy']): cg.add(var.add_lab_channel(f))
    cg.add(var.set_scan_presets(scan_mask(c['radio_policy'])))
    cg.add(var.set_discovery(c['radio_discovery'],c['network_id']))
    p=c['radio_policy']
    cg.add(var.set_policy(p['max_tx_power'],duty_ms(p),p['initial_tx_power'],p['hardware_max_tx_power'],('EU868','LICENSED','LABORATORY').index(p['profile'])))
    cg.add(var.set_lab_override_allowed(p['profile']=='LABORATORY' and p['allow_lab_airtime_override']))
    cg.add(var.set_fast_airtime_limit(int(p['fast_high_band_duty_cycle_percent'] * 36000)))
    cg.add(var.set_radio(await cg.get_variable(c['radio_id'])))
    # Preserve historical defaults for explicitly mapped legacy nodes.
    manual='sensors' in c
    cg.add(var.set_identity(c.get('node_name','loratracker866' if manual else ''),c.get('friendly_name','LoRa Tracker' if manual else '')))
    cg.add(var.set_auto_discovery('sensors' not in c))
    cg.add(var.set_extended_catalog(c['extended_catalog']))
    cg.add(var.set_delta_updates(c['delta_updates']))
    cg.add(var.set_adaptive_compression(c['adaptive_compression']))
    cg.add(var.set_traffic_spacing(c['traffic_spacing']))
    cg.add(var.set_power_trial_enabled(c['adaptive_power_trial']))
    if 'remote_passive_survey' in c:
        p_survey=c['remote_passive_survey'];cg.add(var.set_passive_survey(p_survey['busy_gpio'],p_survey['dio1_gpio']))
    cg.add(var.set_nmea_fix_guard(c.get('nmea_fix_guard','sensors' in c)))
    cg.add(var.set_event_updates(c['event_updates'],c['event_min_interval']))
    cg.add(var.set_gps_min_distance(c['gps_min_distance']))
    for e in c['event_thresholds']: cg.add(var.add_event_threshold(e['object_id'],e['threshold']))
    for id in c['event_entities']: cg.add(var.add_event_entity(id))
    for id in c['exclude_entities']: cg.add(var.exclude_entity(id))
    for id in c['export_actuators']: cg.add(var.export_actuator(id))
    for source in c['exclude_sensors']:
        cg.add(var.exclude_sensor(await cg.get_variable(source)))
    for i,b in enumerate(base64.b64decode(c['radio_key'])): cg.add(var.set_key_byte(i,b))
    for e in c.get('sensors',[]):
        cg.add(var.add_sensor(await cg.get_variable(e['source_id']),e['object_id'],e['name'],e['unit'],e['device_class'],e['accuracy_decimals']))

    if 'ota_radio_key' in c:
        for i,b in enumerate(base64.b64decode(c['ota_radio_key'])): cg.add(var.set_ota_key_byte(i,b))

    if 'ota_deployment' in c:
        deployment=c['ota_deployment']
        # Manifest signatures use ECDSA outside TLS; retain ECP on radio-only builds.
        require_mbedtls_ecp()
        cg.add_define('USE_LAP_OTA_NODE')
        health=await cg.process_lambda(deployment['health_check'], [], return_type=cg.bool_)
        cg.add(var.configure_ota_deployment(deployment['board'], deployment['minimum_release'], health))
        for i,b in enumerate(signing_key_bytes(deployment['public_key'])):
            cg.add(var.set_ota_signing_key_byte(i,b))
