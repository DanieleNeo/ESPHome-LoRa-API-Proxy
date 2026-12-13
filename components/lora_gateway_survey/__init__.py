"""Optional receive-only survey using the gateway's existing legacy SX126x SPI client."""
import re
import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.components import button, text_sensor, number, select
from esphome.components.lora_api_gateway import Gateway
DEPENDENCIES = ['esp32', 'lora_api_gateway', 'sx126x']
AUTO_LOAD = ['button', 'text_sensor', 'number', 'select', 'lora_survey_core']
ns = cg.esphome_ns.namespace('lora_gateway_survey')
Survey = ns.class_('GatewaySurvey', cg.Component)
SurveyButton = ns.class_('SurveyButton', button.Button)
BW = {'31_25': 2, '62_5': 3, '125': 4, '250': 5}
PROFILES = ['Ultra Fast', 'Fast', 'Balanced', 'Precision']
GFSK_BW = ['39', '58.6', '117.3', '234.3']
SurveyNumber = ns.class_('SurveyNumber', number.Number)
SurveySelect = ns.class_('SurveySelect', select.Select)
NUMBERS = [
    ('start_control', 'LoRa survey start frequency', 863000, 870000, 'kHz'),
    ('end_control', 'LoRa survey end frequency', 863000, 870000, 'kHz'),
    ('step_control', 'LoRa survey frequency step', 25, 500, 'kHz'),
    ('threshold_control', 'LoRa survey occupancy threshold', -127, -1, 'dBm'),
    ('timeout_control', 'LoRa survey monitor timeout', 30, 1800, 's'),
    ('fps_control', 'LoRa survey publication FPS', 1, 5, None),
]
SITE_BW = {'31_25': (2,31250), '62_5': (3,62500), '125': (4,125000), '250': (5,250000), '500': (6,500000)}
SITE_FAMILY = ['Generic', 'Proxy', 'Meshtastic', 'MeshCore']
def site_name(value):
    value=cv.string(value)
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9 _.-]{0,35}',value) or value!=value.strip() or value=='Proxy PHY':
        raise cv.Invalid('Site profile name: 1-36 ASCII letters/digits/spaces/_.-, not Proxy PHY')
    return value
SITE_PROFILE = cv.Schema({
    cv.Required('name'): site_name,
    cv.Required('frequency_khz'): cv.int_range(min=863000,max=870000),
    cv.Required('bandwidth_khz'): cv.one_of(*SITE_BW),
    cv.Required('spreading_factor'): cv.int_range(min=7,max=12),
    cv.Optional('coding_rate',default=5): cv.int_range(min=5,max=8),
    cv.Optional('preamble',default=16): cv.int_range(min=8,max=64),
    cv.Required('sync_word'): cv.int_range(min=1,max=65534),
    cv.Optional('family',default='Generic'): cv.one_of(*SITE_FAMILY),
})
def check(c):
    if 'site_profiles' in c and len({p['name'] for p in c['site_profiles']})!=4:
        raise cv.Invalid('Site profile names must be distinct')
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
    cv.Optional('profile',default='Balanced'): cv.one_of(*PROFILES),
    cv.Optional('gfsk_bandwidth_khz'): cv.one_of(*GFSK_BW),
    cv.Optional('publication_fps',default=2): cv.int_range(min=1,max=5),
    cv.Optional('profile_control',default={'name':'LoRa survey profile'}): select.select_schema(SurveySelect),
    cv.Optional('bandwidth_control',default={'name':'LoRa survey bandwidth'}): select.select_schema(SurveySelect),
    cv.Optional('performance',default={'name':'LoRa survey performance'}): text_sensor.text_sensor_schema(entity_category='diagnostic'),
    cv.Optional('hold_chunks',default=[{'name':'LoRa survey hold 1'},{'name':'LoRa survey hold 2'}]): cv.All(cv.ensure_list(text_sensor.text_sensor_schema()),cv.Length(min=2,max=2)),
    **{cv.Optional(k,default={'name':name}): number.number_schema(SurveyNumber, **({'unit_of_measurement':unit} if unit else {})) for k,name,lo,hi,unit in NUMBERS},
    cv.Optional('status',default={'name':'LoRa survey status'}): text_sensor.text_sensor_schema(entity_category='diagnostic'),
    cv.Optional('start',default={'name':'LoRa survey start'}): button.button_schema(SurveyButton),
    cv.Optional('single',default={'name':'LoRa survey single sweep'}): button.button_schema(SurveyButton),
    cv.Optional('benchmark',default={'name':'LoRa RF benchmark'}): button.button_schema(SurveyButton),
    cv.Optional('site_profiles'): cv.All(cv.ensure_list(SITE_PROFILE),cv.Length(min=4,max=4)),
    cv.Optional('site_start',default={'name':'LoRa site survey start'}): button.button_schema(SurveyButton),
    cv.Optional('site_dwell_seconds',default=15): cv.int_range(min=5,max=60),
    cv.Optional('site_summary',default={'name':'LoRa site survey summary'}): text_sensor.text_sensor_schema(),
    cv.Optional('site_results',default=[{'name':f'LoRa site survey profile {i+1}'} for i in range(5)]): cv.All(cv.ensure_list(text_sensor.text_sensor_schema()),cv.Length(min=5,max=5)),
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
    cg.add(var.set_profile(PROFILES.index(c['profile'])))
    cg.add(var.set_publish_fps(c['publication_fps']))
    cg.add(var.set_gfsk_bw(GFSK_BW.index(c['gfsk_bandwidth_khz']) if 'gfsk_bandwidth_khz' in c else BW[c['bandwidth_khz']]-2))
    cg.add(var.set_profile_select(await select.new_select(c['profile_control'],var,0,options=PROFILES)))
    cg.add(var.set_bw_select(await select.new_select(c['bandwidth_control'],var,1,options=[x+' kHz' for x in GFSK_BW])))
    for i,(k,name,lo,hi,unit) in enumerate(NUMBERS):
        cg.add(var.set_number(i,await number.new_number(c[k],var,i,min_value=lo,max_value=hi,step=1)))
    cg.add(var.set_performance(await text_sensor.new_text_sensor(c['performance'])))
    for i,chunk in enumerate(c['hold_chunks']): cg.add(var.set_hold_chunk(i,await text_sensor.new_text_sensor(chunk)))
    cg.add(var.set_status(await text_sensor.new_text_sensor(c['status'])))
    await button.new_button(c['start'],var,1);await button.new_button(c['single'],var,2);await button.new_button(c['stop'],var,0);await button.new_button(c['benchmark'],var,3)
    await button.new_button(c['site_start'],var,4)
    cg.add(var.set_site_dwell(c['site_dwell_seconds']))
    for i,p in enumerate(c.get('site_profiles',[]),1):
        bw,hz=SITE_BW[p['bandwidth_khz']]
        cg.add(var.set_site_profile(i,p['name'],p['frequency_khz'],hz,bw,p['spreading_factor'],p['coding_rate']-4,p['preamble'],p['sync_word'],SITE_FAMILY.index(p['family'])))
    cg.add(var.set_site_summary(await text_sensor.new_text_sensor(c['site_summary'])))
    for i,result in enumerate(c['site_results']): cg.add(var.set_site_result(i,await text_sensor.new_text_sensor(result)))
    for i,chunk in enumerate(c['chunks']): cg.add(var.set_chunk(i,await text_sensor.new_text_sensor(chunk)))
