"""Independent receive-only SX126x RSSI survey probe."""
import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome import pins
from esphome.const import CONF_ID
from esphome.components import spi, button, text_sensor
DEPENDENCIES = ['esp32', 'spi']
AUTO_LOAD = ['button', 'text_sensor', 'lora_survey_core']
ns = cg.esphome_ns.namespace('lora_survey')
Survey = ns.class_('LoraSurvey', cg.Component, spi.SPIDevice)
SurveyButton = ns.class_('SurveyButton', button.Button)
TCXO = {'NONE': -1, '1_6V': 0, '1_7V': 1, '1_8V': 2, '2_2V': 3, '2_4V': 4, '2_7V': 5, '3_0V': 6, '3_3V': 7}
BW = {'31_25': 2, '62_5': 3, '125': 4, '250': 5}
def check(c):
    start,end,step=(c[k] for k in ('start_khz','end_khz','step_khz'))
    if end<start or (end-start)%step or (end-start)//step+1>144:
        raise cv.Invalid('Survey plan requires an aligned endpoint and 1-144 bins')
    return c
CONFIG_SCHEMA = cv.All(cv.Schema({
    cv.GenerateID(): cv.declare_id(Survey),
    cv.Required('rst_pin'): pins.gpio_output_pin_schema,
    cv.Required('busy_pin'): pins.gpio_input_pin_schema,
    cv.Optional('tcxo_voltage',default='1_7V'): cv.one_of(*TCXO,upper=True),
    cv.Optional('rf_switch',default=True): cv.boolean,
    cv.Optional('dcdc',default=False): cv.boolean,
    cv.Optional('start_khz',default=863000): cv.int_range(min=863000,max=870000),
    cv.Optional('end_khz',default=870000): cv.int_range(min=863000,max=870000),
    cv.Optional('step_khz',default=50): cv.int_range(min=25,max=500),
    cv.Optional('bandwidth_khz',default='62_5'): cv.one_of(*BW),
    cv.Optional('samples_per_bin',default=8): cv.int_range(min=4,max=64),
    cv.Optional('settle_ms',default=15): cv.int_range(min=10,max=200),
    cv.Optional('sample_spacing_ms',default=10): cv.int_range(min=5,max=200),
    cv.Optional('sweep_pause_ms',default=1000): cv.int_range(min=100,max=60000),
    cv.Optional('threshold_dbm',default=-95): cv.int_range(min=-127,max=-1),
    cv.Optional('status',default={'name':'LoRa survey status'}): text_sensor.text_sensor_schema(entity_category='diagnostic'),
    cv.Optional('start',default={'name':'LoRa survey start'}): button.button_schema(SurveyButton),
    cv.Optional('stop',default={'name':'LoRa survey stop'}): button.button_schema(SurveyButton),
    cv.Required('chunks'): cv.All(cv.ensure_list(text_sensor.text_sensor_schema()),cv.Length(min=6,max=6)),
}).extend(cv.COMPONENT_SCHEMA).extend(spi.spi_device_schema(cs_pin_required=True)),cv.only_with_framework('esp-idf'),check)
def final_validate(c):
    # This first driver is exclusive even if a second CS could theoretically be used.
    full=fv.full_config.get()
    if any(k in full for k in ('sx126x','lora_api_gateway','lora_api_node','lora_radio')):
        raise cv.Invalid('The standalone survey requires exclusive ownership of the radio; remove transport components from this device')
    return c
FINAL_VALIDATE_SCHEMA=final_validate
async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]);await cg.register_component(var,c);await spi.register_spi_device(var,c)
    cg.add(var.set_pins(await cg.gpio_pin_expression(c['rst_pin']),await cg.gpio_pin_expression(c['busy_pin'])))
    cg.add(var.set_radio_options(TCXO[c['tcxo_voltage']],c['rf_switch'],c['dcdc']))
    cg.add(var.set_plan(c['start_khz'],c['end_khz'],c['step_khz'],BW[c['bandwidth_khz']],c['samples_per_bin'],c['settle_ms'],c['sample_spacing_ms'],c['sweep_pause_ms'],-2*c['threshold_dbm']))
    cg.add(var.set_status(await text_sensor.new_text_sensor(c['status'])))
    await button.new_button(c['start'],var,True);await button.new_button(c['stop'],var,False)
    for i,chunk in enumerate(c['chunks']): cg.add(var.set_chunk(i,await text_sensor.new_text_sensor(chunk)))
