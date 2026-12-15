#!/usr/bin/env python3
from pathlib import Path
import sys
root = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'components'));sys.path.insert(0,str(root/'tools'))
from lora_api_wire.ota_deployment_rules import gateway_deployment_error
import copy
c={'radio_discovery':True,'require_association':True,'radio_id':'radio','port':6054,'ota_node_credentials':[{'mac':'02:00:00:00:00:01'}],'ota_deployment':{'target':'02:00:00:00:00:01','public_key':'04'+'01'*64,'board':'esp32-s3-devkitc-1','bind_ip':'192.168.1.10','port':8443}}
assert gateway_deployment_error(c) is None
assert gateway_deployment_error({}) is None
for key,value in [('target','02:00:00:00:00:02'),('public_key','invalid'),('board','INVALID'),('bind_ip','0.0.0.0'),('bind_ip','127.0.0.1'),('bind_ip','224.0.0.1'),('port',6053),('port',6061)]:
    t=copy.deepcopy(c);t['ota_deployment'][key]=value;assert gateway_deployment_error(t),(key,value)
for key in ('radio_discovery','require_association','radio_id','ota_node_credentials'):
    t=copy.deepcopy(c);t.pop(key);assert gateway_deployment_error(t),key
print('PASS: opt-in policy, individual MAC, signing key, explicit LAN bind, API port collision and authenticated discovery rules')
