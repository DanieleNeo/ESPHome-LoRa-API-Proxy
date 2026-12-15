"""Offline validation of optional native OTA operator controls."""
import re
from .ota_credentials_rules import mac_bytes,key_bytes
from .ota_deployment_rules import signing_key_bytes

def controls_error(c,g,full):
    try:
        d=g['ota_deployment']
        if 'embedded_upload_key' not in d:
            return 'Native upload controls require an explicitly configured upload key'
        key_bytes(full['api']['encryption']['key'])
        if not 1<=len(c['targets'])<=8:
            return 'Configure one to eight OTA target policies'
        allowed={mac_bytes(x['mac']) for x in g['ota_node_credentials']}
        def policy(t):
            if not re.fullmatch(r'[a-z0-9_-]{1,31}',t['board']) or not 1<=t['minimum_release']<2**63 or not 4096<=t['inactive_capacity']<2**32:
                raise ValueError('invalid policy')
            return (t['board'],mac_bytes(t['target']),signing_key_bytes(t['public_key']),t['minimum_release'],t['inactive_capacity'])
        targets=[policy(t) for t in c['targets']]
        if targets[0]!=policy(d):
            return 'First OTA target policy must match the initial gateway deployment policy'
        macs=[t[1] for t in targets]
        if len(set(macs))!=len(macs) or not set(macs)<=allowed:
            return 'OTA target policies must be unique and individually credentialed'
    except (ValueError,TypeError,KeyError,AttributeError):
        return 'OTA controls require encrypted native API and valid gateway deployment/target policies'
    return None
