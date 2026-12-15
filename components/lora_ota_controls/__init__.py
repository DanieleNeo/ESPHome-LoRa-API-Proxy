"""Opt-in native ESPHome controls; no commands accepted from virtual APIs."""
import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.components import button, select, text_sensor
from esphome.components.lora_api_gateway import Gateway
from esphome.components.lora_api_wire.ota_credentials_rules import mac_bytes
from esphome.components.lora_api_wire.ota_deployment_rules import signing_key_bytes
from esphome.components.lora_api_wire.ota_controls_rules import controls_error
DEPENDENCIES=['lora_api_gateway','api']
AUTO_LOAD=['button','select','text_sensor']
ns=cg.esphome_ns.namespace('lora_ota_controls')
Controls=ns.class_('OtaControls',cg.Component)
OtaSelect=ns.class_('OtaSelect',select.Select)
OtaButton=ns.class_('OtaButton',button.Button)
# Order is the C++ OtaAction ABI, not a radio protocol.
BUTTONS=('open_upload','close_upload','prepare_normal','prepare_fast','enter_fast','start_resume','pause','return_fast','cancel','activate','reconcile','prepare_delta_normal','prepare_delta_fast')
STATUSES=('job_state','fast_state','selected_target','progress','upload_state')
TARGET=cv.Schema({cv.Required('board'):cv.string_strict,cv.Required('target'):cv.string_strict,cv.Required('public_key'):cv.string_strict,cv.Required('minimum_release'):cv.int_range(min=1,max=2**63-1),cv.Required('inactive_capacity'):cv.int_range(min=4096,max=2**32-1)})
SCHEMA={cv.GenerateID():cv.declare_id(Controls),cv.Required('gateway_id'):cv.use_id(Gateway),cv.Required('local_consent'):cv.returning_lambda,cv.Required('targets'):cv.All(cv.ensure_list(TARGET),cv.Length(min=1,max=8)),cv.Optional('upload_lease_ms',default=600000):cv.int_range(min=1000,max=600000),cv.Optional('fast_lease_ms',default=3600000):cv.int_range(min=1000,max=604800000),cv.Optional('target_select',default={'name':'LoRa OTA target'}):select.select_schema(OtaSelect,entity_category='config'),cv.Optional('result',default={'name':'LoRa OTA last request'}):text_sensor.text_sensor_schema(entity_category='diagnostic')}
for field in BUTTONS:
    SCHEMA[cv.Optional(field,default={'name':'LoRa OTA '+field.replace('_',' ')})]=button.button_schema(OtaButton,entity_category='config')
for field in STATUSES:
    SCHEMA[cv.Optional(field,default={'name':'LoRa OTA '+field.replace('_',' ')})]=text_sensor.text_sensor_schema(entity_category='diagnostic')
CONFIG_SCHEMA=cv.All(cv.Schema(SCHEMA).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'))
def final_validate(c):
    g=fv.get_declaring_config(c['gateway_id'])
    full=fv.full_config.get()
    error=controls_error(c,g,full)
    if error:raise cv.Invalid(error)
    return c
FINAL_VALIDATE_SCHEMA=final_validate
async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]);await cg.register_component(var,c)
    consent=await cg.process_lambda(c['local_consent'],[],return_type=cg.bool_)
    cg.add(var.configure(await cg.get_variable(c['gateway_id']),consent,c['upload_lease_ms'],c['fast_lease_ms']))
    for i,t in enumerate(c['targets']):
        cg.add(var.add_target(t['board'],t['minimum_release'],t['inactive_capacity']))
        for j,b in enumerate(mac_bytes(t['target'])):cg.add(var.set_mac_byte(i,j,b))
        for j,b in enumerate(signing_key_bytes(t['public_key'])):cg.add(var.set_key_byte(i,j,b))
    selector=await select.new_select(c['target_select'],var,options=[t['target'].upper() for t in c['targets']])
    cg.add(var.set_selector(selector))
    for i,field in enumerate(BUTTONS):await button.new_button(c[field],var,i)
    for i,field in enumerate(STATUSES):cg.add(var.set_status(i,await text_sensor.new_text_sensor(c[field])))
    cg.add(var.set_result(await text_sensor.new_text_sensor(c['result'])))
