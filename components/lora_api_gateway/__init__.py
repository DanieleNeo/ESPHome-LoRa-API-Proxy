import base64
import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.components.lora_api_wire.policy import POLICY_SCHEMA, validate_policy, validate_hardware, duty_ms, channel_mask, scan_mask, allowed_channels
from esphome.components.lora_api_wire.ota_credentials_rules import gateway_credentials_error, mac_bytes
from esphome.components.lora_api_wire.ota_deployment_rules import gateway_deployment_error, signing_key_bytes, embedded_upload_key_error
from esphome.components import sx126x
from esphome.components.esp32 import add_idf_sdkconfig_option, require_mbedtls_ecp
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
CONFIG_SCHEMA=cv.All(cv.Schema({cv.Optional('adaptive_network',default=False):cv.boolean,cv.Optional('radio_discovery',default=True):cv.boolean,cv.Optional('restart_announcements',default=True):cv.boolean,cv.Optional('discovery_mode',default='RENDEZVOUS'):cv.one_of('RENDEZVOUS','SCAN',upper=True),cv.Optional('network_id',default='home'):network_id,cv.Optional('require_association',default=True):cv.boolean,cv.Optional('radio_policy',default={}):cv.All(POLICY_SCHEMA,validate_policy),cv.GenerateID():cv.declare_id(Gateway),cv.Required('encryption_key'):cv.sensitive(validate_encryption_key),cv.Required('radio_key'):cv.sensitive(radio_key),cv.Optional('ota_deployment'):cv.Schema({cv.Required('board'):cv.string_strict,cv.Required('target'):cv.string_strict,cv.Required('public_key'):cv.string_strict,cv.Required('minimum_release'):cv.int_range(min=1,max=2**63-1),cv.Required('inactive_capacity'):cv.int_range(min=4096,max=2**32-1),cv.Required('bind_ip'):cv.string_strict,cv.Required('port'):cv.int_range(min=1024,max=65535),cv.Required('health_check'):cv.returning_lambda,cv.Optional('embedded_upload_key'):cv.sensitive(radio_key),cv.Optional('max_poll_us',default=20000):cv.int_range(min=1000,max=1000000),cv.Optional('minimum_free_block',default=65536):cv.int_range(min=16384,max=2**32-1)}),cv.Optional('ota_node_credentials',default=[]):cv.ensure_list(cv.Schema({cv.Required('mac'):cv.string_strict,cv.Required('key'):cv.sensitive(radio_key)})),cv.Optional('radio_id'):cv.use_id(sx126x.SX126x),cv.Optional('mdns_discovery',default=True):cv.boolean,cv.Optional('port',default=6054):cv.int_range(min=6054,max=65528)}).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'))
def final_validate(c):
    error=gateway_credentials_error(c['radio_key'],c['ota_node_credentials']) or gateway_deployment_error(c) or embedded_upload_key_error(c, fv.full_config.get())
    if error: raise cv.Invalid(error)
    if c['ota_node_credentials'] and (not c['radio_discovery'] or not c['require_association'] or 'radio_id' not in c):
        raise cv.Invalid('OTA credentials require strict authenticated association and a radio_id')
    if c['discovery_mode']=='SCAN' and (not c['radio_discovery'] or 'radio_id' not in c):
        raise cv.Invalid('SCAN requires radio discovery and a radio_id')
    if c['adaptive_network'] and (not c['require_association'] or not c['radio_discovery'] or 'radio_id' not in c):
        raise cv.Invalid('Adaptive network requires strict authenticated association and a radio_id')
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
    cg.add(var.set_adaptive_network(c['adaptive_network']))
    cg.add(var.set_restart_announcements(c['restart_announcements']))
    cg.add(var.set_policy(c['radio_policy']['max_tx_power'],duty_ms(c['radio_policy']),('EU868','LICENSED','LABORATORY').index(c['radio_policy']['profile'])))
    cg.add(var.set_lab_override_allowed(c['radio_policy']['profile']=='LABORATORY' and c['radio_policy']['allow_lab_airtime_override']))
    cg.add(var.set_fast_airtime_limit(int(c['radio_policy']['fast_high_band_duty_cycle_percent'] * 36000)))
    cg.add(var.set_base_port(c['port']))
    if 'radio_id' in c: cg.add(var.set_radio(await cg.get_variable(c['radio_id'])))
    cg.add(var.set_mdns_discovery(c['mdns_discovery']))
    if c['mdns_discovery']:
        add_idf_sdkconfig_option('CONFIG_MDNS_MULTIPLE_INSTANCE', True)
    for i,b in enumerate(decode_encryption_key(c['encryption_key'])):cg.add(var.set_key_byte(i,b))
    for i,b in enumerate(base64.b64decode(c['radio_key'])):cg.add(var.set_radio_key_byte(i,b))

    for slot,credential in enumerate(c['ota_node_credentials']):
        for i,b in enumerate(mac_bytes(credential['mac'])): cg.add(var.set_ota_mac_byte(slot,i,b))
        for i,b in enumerate(base64.b64decode(credential['key'])): cg.add(var.set_ota_key_byte(slot,i,b))

    if 'ota_deployment' in c:
        d=c['ota_deployment']
        # Manifest signatures use ECDSA outside TLS; retain ECP on radio-only builds.
        require_mbedtls_ecp()
        cg.add_define('USE_LAP_OTA_GATEWAY')
        health=await cg.process_lambda(d['health_check'], [], return_type=cg.bool_)
        cg.add(var.configure_ota_deployment(d['board'],d['minimum_release'],d['inactive_capacity'],d['bind_ip'],d['port'],d['max_poll_us'],d['minimum_free_block'],health))
        for i,b in enumerate(mac_bytes(d['target'])): cg.add(var.set_ota_deployment_target_byte(i,b))
        for i,b in enumerate(signing_key_bytes(d['public_key'])): cg.add(var.set_ota_deployment_key_byte(i,b))
        if 'embedded_upload_key' in d:
            for i,b in enumerate(base64.b64decode(d['embedded_upload_key'])): cg.add(var.set_ota_upload_key_byte(i,b))
