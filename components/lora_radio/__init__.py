import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID
from esphome.components import sx126x, number, button, text_sensor, select
from esphome.components.lora_api_wire.policy import POLICY_SCHEMA, validate_policy, validate_hardware, channel_mask, allowed_channels
DEPENDENCIES = ['esp32','sx126x','lora_api_gateway']
AUTO_LOAD = ['number','button','text_sensor','select','lora_api_wire']
ns = cg.esphome_ns.namespace('lora_radio_ctrl')
Radio = ns.class_('LoraRadio',cg.Component)
ProfileNumber = ns.class_('ProfileNumber',number.Number)
ProfileButton = ns.class_('ProfileButton',button.Button)
ProfileChannel = ns.class_('ProfileChannel',select.Select)
ProfileMember = ns.class_('ProfileMember',select.Select)
from esphome.components.lora_api_gateway import Gateway
CHANNELS = ['868.100 MHz','868.150 MHz','868.200 MHz','868.250 MHz','868.300 MHz (bootstrap)','868.350 MHz','868.400 MHz','868.450 MHz','868.500 MHz','869.525 MHz']
# Name overrides are optional; controls are ordinary registered ESPHome entities.
NUMBERS = [
    ('frequency','LoRa proposed frequency','MHz',868.1,868.5,0.2),
    ('bandwidth','LoRa proposed bandwidth','kHz',7.81,500,0.01),
    ('spreading_factor','LoRa proposed spreading factor','',6,12,1),
    ('coding_rate','LoRa proposed CR denominator','',5,8,1),
    ('preamble','LoRa proposed preamble','',8,32,1),
    ('tx_power','LoRa proposed local TX power','dBm',-3,10,1),
]
BUTTONS = [('save_profile','LoRa apply local TX power'),('restore_defaults','LoRa restore local TX power default'),('apply_channel','LoRa apply operating channel'),('restore_channel','LoRa return to bootstrap channel'),('forget_member','LoRa forget offline member'),('apply_modulation','LoRa apply network profile'),('enable_airtime_override','LoRa enable laboratory airtime override'),('disable_airtime_override','LoRa disable laboratory airtime override')]
TEXTS = [('profile_status','LoRa profile status'),('active_profile','LoRa active profile')]
SCHEMA = {cv.GenerateID():cv.declare_id(Radio),cv.Required('radio_id'):cv.use_id(sx126x.SX126x),cv.Optional('max_tx_power',default=10):cv.int_range(min=-3,max=22),cv.Optional('radio_policy'):cv.All(POLICY_SCHEMA,validate_policy),cv.Optional('gateway_id'):cv.use_id(Gateway),cv.Optional('channel',default={'name':'LoRa proposed operating channel'}):select.select_schema(ProfileChannel,entity_category='config'),cv.Optional('migration_status',default={'name':'LoRa migration status'}):text_sensor.text_sensor_schema(entity_category='diagnostic')}
SCHEMA[cv.Optional('airtime_status',default={'name':'LoRa gateway airtime budget'})]=text_sensor.text_sensor_schema(entity_category='diagnostic')
SCHEMA[cv.Optional('member_select',default={'name':'LoRa member to forget'})]=select.select_schema(ProfileMember,entity_category='config')
SCHEMA[cv.Optional('members',default={'name':'LoRa registered members'})]=text_sensor.text_sensor_schema(entity_category='diagnostic')
SCHEMA[cv.Optional('member_action',default={'name':'LoRa membership action'})]=text_sensor.text_sensor_schema(entity_category='diagnostic')
for key,name,unit,_,_,_ in NUMBERS:
    SCHEMA[cv.Optional(key,default=({'name':name,'mode':'BOX'} if key=='bandwidth' else {'name':name})) if key!='frequency' else cv.Optional(key)]=number.number_schema(ProfileNumber,entity_category='config',unit_of_measurement=unit)
for key,name in BUTTONS:
    # Retain the old Apply channel YAML key as an explicit compatibility alias.
    # The default Apply button submits the complete staged network profile.
    field = cv.Optional(key) if key == 'apply_channel' else cv.Optional(key,default={'name':name})
    SCHEMA[field]=button.button_schema(ProfileButton,entity_category='config')
for key,name in TEXTS:
    SCHEMA[cv.Optional(key,default={'name':name})]=text_sensor.text_sensor_schema(entity_category='diagnostic')
CONFIG_SCHEMA = cv.All(cv.Schema(SCHEMA).extend(cv.COMPONENT_SCHEMA),cv.only_with_framework('esp-idf'))
# Deliberately only the qualified, fixed bootstrap profile. Never silently report
# a hard-coded active profile for arbitrary native radio YAML.
def final_validate(c):
    p=c.get('radio_policy')
    if p is None:
        p=validate_policy(POLICY_SCHEMA({'max_tx_power':c['max_tx_power']}))
    if p['allow_lab_airtime_override'] and 'gateway_id' not in c:
        raise cv.Invalid('Laboratory override requires a linked gateway_id')
    if 'gateway_id' in c:
        import esphome.final_validate as fv
        gateway=fv.get_declaring_config(c['gateway_id'])
        if str(gateway.get('radio_id'))!=str(c['radio_id']):
            raise cv.Invalid('Radio manager and gateway must use the same radio_id')
        gp=gateway.get('radio_policy')
        if gp and (p['profile']!=gp['profile'] or set(allowed_channels(p))!=set(allowed_channels(gp))):
            raise cv.Invalid('Radio manager and gateway must share the same channel policy')
    return validate_hardware(c,p)
FINAL_VALIDATE_SCHEMA=final_validate
async def to_code(c):
    var=cg.new_Pvariable(c[CONF_ID]);await cg.register_component(var,c)
    cg.add(var.set_radio(await cg.get_variable(c['radio_id'])))
    if 'gateway_id' in c: cg.add(var.set_gateway(await cg.get_variable(c['gateway_id'])))
    policy=c.get('radio_policy') or validate_policy(POLICY_SCHEMA({'max_tx_power':c['max_tx_power']}))
    mask=channel_mask(policy)
    cg.add(var.set_channel_mask(mask))
    if policy['profile']=='LABORATORY':
        frequencies=sorted(allowed_channels(policy))
        for f in frequencies: cg.add(var.add_lab_channel(f))
        options=[f'{f/1000:.3f} MHz'+(' (bootstrap)' if f==868300 else '') for f in frequencies]
    else: options=[name for i,name in enumerate(CHANNELS) if mask & (1<<i)]
    channel=await select.new_select(c['channel'],var,options=options)
    cg.add(var.set_channel_select(channel))
    members=await select.new_select(c['member_select'],var,options=['None']+[f'Slot {i}' for i in range(1,9)])
    cg.add(var.set_member_select(members))
    cg.add(var.set_members_sensor(await text_sensor.new_text_sensor(c['members'])))
    cg.add(var.set_member_action_sensor(await text_sensor.new_text_sensor(c['member_action'])))
    cg.add(var.set_airtime_sensor(await text_sensor.new_text_sensor(c['airtime_status'])))
    migration=await text_sensor.new_text_sensor(c['migration_status'])
    cg.add(var.set_migration_sensor(migration))
    cap=c.get('radio_policy',{}).get('max_tx_power',c['max_tx_power'])
    cg.add(var.set_max_power(cap))
    cg.add(var.set_initial_power(c.get('radio_policy',{}).get('initial_tx_power',10)))
    for i,(key,_,_,lo,hi,step) in enumerate(NUMBERS):
        if key not in c:continue
        if key=='tx_power':hi=cap
        if key=='frequency' and policy['profile']=='LABORATORY':lo,hi,step=863.075,869.925,0.025
        entity=await number.new_number(c[key],var,i,min_value=lo,max_value=hi,step=step)
        cg.add(var.set_control(i,entity))
    for i,(key,_) in enumerate(BUTTONS):
        if i>=6 and not (policy['profile']=='LABORATORY' and policy['allow_lab_airtime_override']): continue
        if key in c: await button.new_button(c[key],var,i)
    status=await text_sensor.new_text_sensor(c['profile_status'])
    cg.add(var.set_status_sensor(status))
    active=await text_sensor.new_text_sensor(c['active_profile'])
    cg.add(var.set_active_sensor(active))
