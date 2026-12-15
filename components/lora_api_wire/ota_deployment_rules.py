"""Pure checks for opt-in target composition, independent of ESPHome imports."""
import re


def signing_key_bytes(value):
    if not isinstance(value, str) or not re.fullmatch(r'04[0-9a-fA-F]{128}', value):
        raise ValueError('Expected a 65-byte uncompressed P-256 public key in hex')
    raw = bytes.fromhex(value)
    if not any(raw[1:]):
        raise ValueError('Invalid P-256 point')
    return raw


def node_deployment_error(full_config, config):
    if 'ota_deployment' not in config:
        return None
    if not config.get('ota_radio_key') or not config.get('radio_discovery'):
        return 'OTA deployment requires individual credentials and authenticated discovery'
    # Reject even disabled-looking safe_mode entries: do not depend on implicit
    # ESPHome semantics or on whether a platform auto-loads it.
    if any(key in full_config for key in ('safe_mode', 'ota', 'web_server')):
        return 'LoRa OTA node cannot coexist with safe_mode, native OTA or web_server'
    try:
        signing_key_bytes(config['ota_deployment']['public_key'])
    except (ValueError, KeyError):
        return 'Invalid OTA signing public key'
    return None


def gateway_deployment_error(config):
    import ipaddress
    from .ota_credentials_rules import mac_bytes
    d = config.get('ota_deployment')
    if d is None:
        return None
    if not config.get('radio_discovery') or not config.get('require_association') or 'radio_id' not in config:
        return 'Gateway OTA requires strict authenticated discovery and a radio_id'
    try:
        target = mac_bytes(d['target'])
        if target not in [mac_bytes(c['mac']) for c in config.get('ota_node_credentials', [])]:
            return 'OTA upload target must have an individual radio credential'
        signing_key_bytes(d['public_key'])
        if not re.fullmatch(r'[a-z0-9_-]{1,31}', d['board']):
            return 'Invalid manifest board identifier'
        ip = ipaddress.IPv4Address(d['bind_ip'])
        if ip.is_unspecified or ip.is_multicast or ip.is_loopback or ip.is_reserved or ip.is_link_local or ip.packed[0] == 0:
            return 'Use an explicit gateway LAN IPv4 address'
        port = d['port']
        base = config.get('port', 6054)
        if port == 6053 or base <= port < base + 8:
            return 'OTA upload port conflicts with a native or virtual API listener'
    except (ValueError, KeyError, TypeError):
        return 'Invalid gateway OTA deployment configuration'
    return None


def embedded_upload_key_error(config, full_config):
    """Reject key reuse across all known gateway trust domains; never echo keys."""
    from .ota_credentials_rules import key_bytes
    d = config.get('ota_deployment', {})
    if 'embedded_upload_key' not in d:
        return None
    try:
        upload = key_bytes(d['embedded_upload_key'])
        others = [key_bytes(config['radio_key']), key_bytes(config['encryption_key'])]
        others.extend(key_bytes(c['key']) for c in config.get('ota_node_credentials', []))
        native = full_config.get('api', {})
        encryption = native.get('encryption') if isinstance(native, dict) else None
        if encryption is not None:
            others.append(key_bytes(encryption['key']))
        if upload in others:
            return 'OTA upload key must differ from native/virtual API and radio keys'
    except (ValueError, KeyError, TypeError, AttributeError):
        return 'Invalid or unverifiable OTA upload key configuration'
    return None
