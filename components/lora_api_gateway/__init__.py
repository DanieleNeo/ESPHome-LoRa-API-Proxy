import base64
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID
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
CONFIG_SCHEMA=cv.All(cv.Schema({cv.GenerateID():cv.declare_id(Gateway),cv.Required('encryption_key'):cv.sensitive(validate_encryption_key),cv.Required('radio_key'):cv.sensitive(radio_key),cv.Optional('radio_id'):cv.use_id(sx126x.SX126x),cv.Optional('mdns_discovery',default=True):cv.boolean,cv.Optional('port',default=6054):cv.int_range(min=6054,max=65535)}).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'))
async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]);await cg.register_component(var,c)
    cg.add(var.set_base_port(c['port']))
    if 'radio_id' in c: cg.add(var.set_radio(await cg.get_variable(c['radio_id'])))
    cg.add(var.set_mdns_discovery(c['mdns_discovery']))
    if c['mdns_discovery']:
        add_idf_sdkconfig_option('CONFIG_MDNS_MULTIPLE_INSTANCE', True)
    for i,b in enumerate(decode_encryption_key(c['encryption_key'])):cg.add(var.set_key_byte(i,b))
    for i,b in enumerate(base64.b64decode(c['radio_key'])):cg.add(var.set_radio_key_byte(i,b))
