import base64
import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.components.lora_api_wire.policy import POLICY_SCHEMA, validate_policy, validate_hardware, duty_ms, channel_mask, scan_mask, allowed_channels
from esphome.components import sx126x
from esphome.components.esp32 import add_idf_sdkconfig_option
from esphome.components.noise import validate_encryption_key, decode_encryption_key
DEPENDENCIES=['esp32','wifi','sx126x','api']
AUTO_LOAD=['noise','lora_api_wire']
ns=cg.esphome_ns.namespace('lora_api_gateway')
Gateway=ns.class_('LoraApiGateway',cg.Component)
def radio_key(value):
    value=cv.string_strict(value)
    try:
        raw=base64.b64decode(value,validate=True)
        if len(raw)==32 and any(raw): return value
    except Exception: pass
    raise cv.Invalid('Expected a nonzero 32-byte base64 key')
def network_id(v):
    v=cv.string_strict(v)
    if not 1<=len(v)<=31 or any(c not in 'abcdefghijklmnopqrstuvwxyz0123456789-' for c in v):
        raise cv.Invalid('Network ID must contain 1-31 lowercase letters, digits or hyphens')
    return v
CONFIG_SCHEMA=cv.All(cv.Schema({cv.Optional('radio_discovery',default=True):cv.boolean,cv.Optional('restart_announcements',default=True):cv.boolean,cv.Optional('discovery_mode',default='RENDEZVOUS'):cv.one_of('RENDEZVOUS','SCAN',upper=True),cv.Optional('network_id',default='home'):network_id,cv.Optional('require_association',default=False):cv.boolean,cv.Optional('radio_policy',default={}):cv.All(POLICY_SCHEMA,validate_policy),cv.GenerateID():cv.declare_id(Gateway),cv.Required('encryption_key'):cv.sensitive(validate_encryption_key),cv.Required('radio_key'):cv.sensitive(radio_key),cv.Optional('radio_id'):cv.use_id(sx126x.SX126x),cv.Optional('mdns_discovery',default=True):cv.boolean,cv.Optional('port',default=6054):cv.int_range(min=6054,max=65528)}).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'))
def final_validate(c):
    if c['discovery_mode']=='SCAN' and (not c['radio_discovery'] or 'radio_id' not in c):
        raise cv.Invalid('SCAN requires radio discovery and a radio_id')
    if c['require_association'] and (not c['radio_discovery'] or 'radio_id' not in c):
        raise cv.Invalid('Strict association requires radio discovery and a radio_id')
    if 'radio_id' not in c:
        return c
    p=c['radio_policy']
    validate_hardware(c,p)
    # The local power controller and the scheduler must agree on the installation policy.
    manager=fv.full_config.get().get('lora_radio')
    if isinstance(manager,dict) and str(manager.get('radio_id'))==str(c['radio_id']):
        other=manager.get('radio_policy')
        if other is None:
            other=validate_policy(POLICY_SCHEMA({'max_tx_power':manager.get('max_tx_power',10)}))
        if dict(other)!=dict(p):
            raise cv.Invalid('lora_radio and lora_api_gateway must use the same radio_policy')
    return c
FINAL_VALIDATE_SCHEMA=final_validate

async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]);await cg.register_component(var,c)
    cg.add(var.set_scan_discovery(c['discovery_mode']=='SCAN'))
    cg.add(var.set_channel_mask(channel_mask(c['radio_policy'])))
    if c['radio_policy']['profile']=='LABORATORY':
        for f in allowed_channels(c['radio_policy']): cg.add(var.add_lab_channel(f))
    cg.add(var.set_scan_presets(scan_mask(c['radio_policy'])))
    cg.add(var.set_discovery(c['radio_discovery'],c['require_association'],c['network_id']))
    cg.add(var.set_restart_announcements(c['restart_announcements']))
    cg.add(var.set_policy(c['radio_policy']['max_tx_power'],duty_ms(c['radio_policy']),('EU868','LICENSED','LABORATORY').index(c['radio_policy']['profile'])))
    cg.add(var.set_lab_override_allowed(c['radio_policy']['profile']=='LABORATORY' and c['radio_policy']['allow_lab_airtime_override']))
    cg.add(var.set_base_port(c['port']))
    if 'radio_id' in c: cg.add(var.set_radio(await cg.get_variable(c['radio_id'])))
    cg.add(var.set_mdns_discovery(c['mdns_discovery']))
    if c['mdns_discovery']:
        add_idf_sdkconfig_option('CONFIG_MDNS_MULTIPLE_INSTANCE', True)
    for i,b in enumerate(decode_encryption_key(c['encryption_key'])):cg.add(var.set_key_byte(i,b))
    for i,b in enumerate(base64.b64decode(c['radio_key'])):cg.add(var.set_radio_key_byte(i,b))
