"""Optional receive-only survey using the gateway's existing legacy SX126x SPI client."""
import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.components import button, text_sensor
from esphome.components.lora_api_gateway import Gateway
DEPENDENCIES = ['esp32', 'lora_api_gateway', 'sx126x']
AUTO_LOAD = ['button', 'text_sensor', 'lora_survey_core']
ns = cg.esphome_ns.namespace('lora_gateway_survey')
Survey = ns.class_('GatewaySurvey', cg.Component)
SurveyButton = ns.class_('SurveyButton', button.Button)
BW = {'31_25': 2, '62_5': 3, '125': 4, '250': 5}
def check(c):
    start,end,step=(c[k] for k in ('start_khz','end_khz','step_khz'))
    if end<start or (end-start)%step or (end-start)//step+1>144:
        raise cv.Invalid('Survey plan requires an aligned endpoint and 1-144 bins')
    if c['settle_ms']+c['samples_per_bin']*c['sample_spacing_ms']>500:
        raise cv.Invalid('A survey bin must fit within the 500 ms sampling budget')
    return c
CONFIG_SCHEMA = cv.All(cv.Schema({
    cv.GenerateID(): cv.declare_id(Survey),
    cv.Required('gateway_id'): cv.use_id(Gateway),
    # GPIO number only: read the existing pin, never instantiate or configure it again.
    cv.Required('busy_gpio'): cv.int_range(min=0,max=48),
    cv.Required('dio1_gpio'): cv.int_range(min=0,max=48),
    cv.Optional('start_khz',default=863000): cv.int_range(min=863000,max=870000),
    cv.Optional('end_khz',default=870000): cv.int_range(min=863000,max=870000),
    cv.Optional('step_khz',default=50): cv.int_range(min=25,max=500),
    cv.Optional('bandwidth_khz',default='62_5'): cv.one_of(*BW),
    cv.Optional('samples_per_bin',default=8): cv.int_range(min=4,max=64),
    cv.Optional('settle_ms',default=15): cv.int_range(min=10,max=200),
    cv.Optional('sample_spacing_ms',default=10): cv.int_range(min=5,max=200),
    cv.Optional('sweep_pause_ms',default=1500): cv.int_range(min=100,max=60000),
    cv.Optional('monitor_timeout_seconds',default=300): cv.int_range(min=30,max=1800),
    cv.Optional('threshold_dbm',default=-95): cv.int_range(min=-127,max=-1),
    cv.Optional('status',default={'name':'LoRa survey status'}): text_sensor.text_sensor_schema(entity_category='diagnostic'),
    cv.Optional('start',default={'name':'LoRa survey start'}): button.button_schema(SurveyButton),
    cv.Optional('single',default={'name':'LoRa survey single sweep'}): button.button_schema(SurveyButton),
    cv.Optional('benchmark',default={'name':'LoRa RF benchmark'}): button.button_schema(SurveyButton),
    cv.Optional('stop',default={'name':'LoRa survey stop'}): button.button_schema(SurveyButton),
    cv.Required('chunks'): cv.All(cv.ensure_list(text_sensor.text_sensor_schema()),cv.Length(min=6,max=6)),
}).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'),check)
def final_validate(c):
    full=fv.full_config.get()
    if 'lora_survey' in full or 'lora_api_node' in full:
        raise cv.Invalid('Shared gateway survey cannot coexist with an independent survey or a local LoRa node')
    gw=fv.get_declaring_config(c['gateway_id'])
    if 'radio_id' not in gw:
        raise cv.Invalid('Shared survey requires a gateway with a native radio_id')
    r=fv.get_declaring_config(gw['radio_id'])
    for key,setting in [('busy_pin','busy_gpio'),('dio1_pin','dio1_gpio')]:
        pin=r.get(key)
        if not isinstance(pin,dict) or pin.get('number')!=c[setting] or pin.get('inverted',False) or any(x in pin for x in ('mcp23017','pcf8574','pca9554','sx1509')):
            raise cv.Invalid(f'{setting} must match the existing non-inverted internal SX126x {key}')
    if r.get('modulation')!='LORA' or not r.get('rx_start'):
        raise cv.Invalid('Shared survey requires LoRa continuous RX')
    return c
FINAL_VALIDATE_SCHEMA=final_validate
async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]);await cg.register_component(var,c)
    cg.add(var.set_gateway(await cg.get_variable(c['gateway_id'])))
    cg.add(var.set_busy_gpio(c['busy_gpio']));cg.add(var.set_dio1_gpio(c['dio1_gpio']))
    cg.add(var.set_plan(c['start_khz'],c['end_khz'],c['step_khz'],BW[c['bandwidth_khz']],c['samples_per_bin'],c['settle_ms'],c['sample_spacing_ms'],c['sweep_pause_ms'],-2*c['threshold_dbm']))
    cg.add(var.set_monitor_timeout(c['monitor_timeout_seconds']))
    cg.add(var.set_status(await text_sensor.new_text_sensor(c['status'])))
    await button.new_button(c['start'],var,1);await button.new_button(c['single'],var,2);await button.new_button(c['stop'],var,0);await button.new_button(c['benchmark'],var,3)
    for i,chunk in enumerate(c['chunks']): cg.add(var.set_chunk(i,await text_sensor.new_text_sensor(chunk)))
