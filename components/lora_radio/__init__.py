import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID
from esphome.components import sx126x, number, button, text_sensor
from esphome.components.lora_api_wire.policy import POLICY_SCHEMA, validate_policy, validate_hardware
DEPENDENCIES = ['esp32','sx126x']
AUTO_LOAD = ['number','button','text_sensor','lora_api_wire']
ns = cg.esphome_ns.namespace('lora_radio_ctrl')
Radio = ns.class_('LoraRadio',cg.Component)
ProfileNumber = ns.class_('ProfileNumber',number.Number)
ProfileButton = ns.class_('ProfileButton',button.Button)
# Name overrides are optional; controls are ordinary registered ESPHome entities.
NUMBERS = [
    ('frequency','LoRa proposed frequency','MHz',868.1,868.5,0.2),
    ('bandwidth','LoRa proposed bandwidth','kHz',125,250,125),
    ('spreading_factor','LoRa proposed spreading factor','',7,12,1),
    ('coding_rate','LoRa proposed CR denominator','',5,8,1),
    ('preamble','LoRa proposed preamble','',8,32,1),
    ('tx_power','LoRa proposed local TX power','dBm',-3,10,1),
]
BUTTONS = [('save_profile','LoRa save profile and apply local power'),('restore_defaults','LoRa restore profile defaults')]
TEXTS = [('profile_status','LoRa profile status'),('active_profile','LoRa active profile')]
SCHEMA = {cv.GenerateID():cv.declare_id(Radio),cv.Required('radio_id'):cv.use_id(sx126x.SX126x),cv.Optional('max_tx_power',default=10):cv.int_range(min=-3,max=22),cv.Optional('radio_policy'):cv.All(POLICY_SCHEMA,validate_policy)}
for key,name,unit,_,_,_ in NUMBERS:
    SCHEMA[cv.Optional(key,default={'name':name})]=number.number_schema(ProfileNumber,entity_category='config',unit_of_measurement=unit)
for key,name in BUTTONS:
    SCHEMA[cv.Optional(key,default={'name':name})]=button.button_schema(ProfileButton,entity_category='config')
for key,name in TEXTS:
    SCHEMA[cv.Optional(key,default={'name':name})]=text_sensor.text_sensor_schema(entity_category='diagnostic')
CONFIG_SCHEMA = cv.All(cv.Schema(SCHEMA).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'))
# Deliberately only the qualified, fixed bootstrap profile. Never silently report
# a hard-coded active profile for arbitrary native radio YAML.
def final_validate(c):
    p=c.get('radio_policy')
    if p is None:
        p=validate_policy(POLICY_SCHEMA({'max_tx_power':c['max_tx_power']}))
    return validate_hardware(c,p)
FINAL_VALIDATE_SCHEMA=final_validate
async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]);await cg.register_component(var,c)
    cg.add(var.set_radio(await cg.get_variable(c['radio_id'])))
    cap=c.get('radio_policy',{}).get('max_tx_power',c['max_tx_power'])
    cg.add(var.set_max_power(cap))
    cg.add(var.set_initial_power(c.get('radio_policy',{}).get('initial_tx_power',10)))
    for i,(key,_,_,lo,hi,step) in enumerate(NUMBERS):
        if key=='tx_power':hi=cap
        entity=await number.new_number(c[key],var,i,min_value=lo,max_value=hi,step=step)
        cg.add(var.set_control(i,entity))
    for i,(key,_) in enumerate(BUTTONS):
        await button.new_button(c[key],var,i)
    status=await text_sensor.new_text_sensor(c['profile_status'])
    cg.add(var.set_status_sensor(status))
    active=await text_sensor.new_text_sensor(c['active_profile'])
    cg.add(var.set_active_sensor(active))
