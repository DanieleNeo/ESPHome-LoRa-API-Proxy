import base64
import re
import math
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID
from esphome.components.lora_api_wire.policy import POLICY_SCHEMA, validate_policy, validate_hardware, duty_ms, channel_mask, scan_mask, allowed_channels
from esphome.components import sensor, sx126x
DEPENDENCIES = ['esp32','sx126x']
AUTO_LOAD = ['lora_api_wire']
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
def check(c):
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
CONFIG_SCHEMA=cv.All(cv.Schema({cv.Optional('radio_discovery',default=True):cv.boolean,cv.Optional('discovery_mode',default='RENDEZVOUS'):cv.one_of('RENDEZVOUS','SCAN',upper=True),cv.Optional('network_id',default='home'):network_id,cv.Optional('radio_policy',default={}):cv.All(POLICY_SCHEMA,validate_policy),cv.GenerateID():cv.declare_id(Node),cv.Required('radio_id'):cv.use_id(sx126x.SX126x),cv.Required('radio_key'):cv.sensitive(radio_key),cv.Optional('node_name'):cv.string_strict,cv.Optional('friendly_name'):cv.string_strict,cv.Optional('extended_catalog',default=True):cv.boolean,cv.Optional('delta_updates',default=True):cv.boolean,cv.Optional('event_updates',default=True):cv.boolean,cv.Optional('event_min_interval',default=10):cv.int_range(min=5,max=3600),cv.Optional('event_entities',default=[]):cv.ensure_list(id_str),cv.Optional('event_thresholds',default=[]):cv.ensure_list(cv.Schema({cv.Required('object_id'):id_str,cv.Required('threshold'):cv.float_range(min=0.000001,max=1e12)})),cv.Optional('gps_min_distance',default=0):cv.float_range(min=0,max=20000000),cv.Optional('export_actuators',default=[]):cv.ensure_list(id_str),cv.Optional('exclude_entities',default=[]):cv.ensure_list(id_str),cv.Optional('exclude_sensors',default=[]):cv.ensure_list(cv.use_id(sensor.Sensor)),cv.Optional('nmea_fix_guard'):cv.boolean,cv.Optional('sensors'):cv.ensure_list(cv.Schema({cv.Required('source_id'):cv.use_id(sensor.Sensor),cv.Required('object_id'):id_str,cv.Required('name'):cv.string_strict,cv.Optional('unit',default=''):cv.string_strict,cv.Optional('device_class',default=''):cv.string_strict,cv.Optional('accuracy_decimals',default=0):cv.int_range(min=0,max=7)}))}).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'),check)
def final_validate(c):
    if c['discovery_mode']=='SCAN' and (not c['radio_discovery'] or 'radio_id' not in c):
        raise cv.Invalid('SCAN requires radio discovery and a radio_id')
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
    cg.add(var.set_radio(await cg.get_variable(c['radio_id'])))
    # Preserve historical defaults for explicitly mapped legacy nodes.
    manual='sensors' in c
    cg.add(var.set_identity(c.get('node_name','loratracker866' if manual else ''),c.get('friendly_name','LoRa Tracker' if manual else '')))
    cg.add(var.set_auto_discovery('sensors' not in c))
    cg.add(var.set_extended_catalog(c['extended_catalog']))
    cg.add(var.set_delta_updates(c['delta_updates']))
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
