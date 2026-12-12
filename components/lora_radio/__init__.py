import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.components import sx126x, number, button, text_sensor
DEPENDENCIES = ['esp32','sx126x']
AUTO_LOAD = ['number','button','text_sensor']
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
SCHEMA = {cv.GenerateID():cv.declare_id(Radio),cv.Required('radio_id'):cv.use_id(sx126x.SX126x),cv.Optional('max_tx_power',default=10):cv.int_range(min=0,max=10)}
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
    radio=fv.get_declaring_config(c['radio_id'])
    expected={'frequency':868300000,'bandwidth':'125_0kHz','spreading_factor':7,'coding_rate':'CR_4_5','preamble_size':8,'pa_power':10,'modulation':'LORA','rx_start':True,'crc_enable':True,'payload_length':0,'sync_value':[0x14,0x24]}
    for key,value in expected.items():
        if radio.get(key)!=value:
            raise cv.Invalid(f'lora_radio 0.3.0 requires bootstrap {key}: {value!r}')
    return c
FINAL_VALIDATE_SCHEMA=final_validate
async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]);await cg.register_component(var,c)
    cg.add(var.set_radio(await cg.get_variable(c['radio_id'])))
    cg.add(var.set_max_power(c['max_tx_power']))
    for i,(key,_,_,lo,hi,step) in enumerate(NUMBERS):
        if key=='tx_power':hi=c['max_tx_power']
        entity=await number.new_number(c[key],var,i,min_value=lo,max_value=hi,step=step)
        cg.add(var.set_control(i,entity))
    for i,(key,_) in enumerate(BUTTONS):
        await button.new_button(c[key],var,i)
    status=await text_sensor.new_text_sensor(c['profile_status'])
    cg.add(var.set_status_sensor(status))
    active=await text_sensor.new_text_sensor(c['active_profile'])
    cg.add(var.set_active_sensor(active))
