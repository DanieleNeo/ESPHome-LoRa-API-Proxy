"""Pure validation of static, per-device OTA credentials (no provisioning over RF)."""
import base64
import re

def key_bytes(value):
    raw=base64.b64decode(value,validate=True)
    if len(raw)!=32 or not any(raw):
        raise ValueError('OTA root must contain 32 nonzero-as-a-whole bytes')
    return raw

def mac_bytes(value):
    if not re.fullmatch(r'(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}',value):
        raise ValueError('Expected colon-separated node MAC')
    raw=bytes.fromhex(value.replace(':',''))
    if not any(raw) or raw[0]&1:
        raise ValueError('Expected nonzero unicast node MAC')
    return raw

def gateway_credentials_error(shared, credentials):
    if len(credentials)>8:
        return 'At most eight OTA credentials are supported'
    try:
        root=key_bytes(shared)
        macs=[mac_bytes(c['mac']) for c in credentials]
        keys=[key_bytes(c['key']) for c in credentials]
        if len(set(macs))!=len(macs) or len(set(keys))!=len(keys) or root in keys:
            return 'OTA credentials require unique node MACs and distinct roots, separate from the shared radio root'
    except (ValueError,TypeError,KeyError):
        return 'Invalid OTA credential format'
    return None

def node_credentials_error(shared, individual):
    try:
        if key_bytes(shared)==key_bytes(individual):
            return 'OTA root must differ from the shared radio root'
    except (ValueError,TypeError):
        return 'Invalid OTA credential format'
    return None
