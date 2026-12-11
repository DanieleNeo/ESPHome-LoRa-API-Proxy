"""Structural checks only; these do not replace ESPHome config/compile."""
from pathlib import Path
import re
import sys
import yaml

ROOT = Path(__file__).resolve().parents[1]

class Loader(yaml.SafeLoader):
    pass

for tag in ('secret', 'include'):
    Loader.add_constructor('!' + tag, lambda loader, node, tag=tag: (tag, loader.construct_scalar(node)))

def load(path):
    return yaml.load(path.read_text(encoding='utf-8'), Loader=Loader)

for name, selected in [('proxy', ['lora_api_gateway', 'lora_api_wire']), ('tracker', ['lora_api_node', 'lora_api_wire'])]:
    remote = load(ROOT / f'{name}.yaml')
    local = load(ROOT / f'{name}.local.yaml')
    package_path = ROOT / 'packages' / f'{name}.yaml'
    package_text = package_path.read_text(encoding='utf-8')
    package = load(package_path)
    assert '!secret' not in package_text and 'external_components' not in package
    expected_vars = set(re.findall(r'\$\{(\w+)\}', package_text))
    assert set(remote['substitutions']) == expected_vars
    assert remote['substitutions'] == local['substitutions']
    assert all(v == ('secret', k) for k, v in remote['substitutions'].items())
    git_pkg = remote['packages']['firmware']
    git_comp = remote['external_components'][0]
    assert git_pkg['url'] == git_comp['source']['url'] == ('secret', 'lora_proxy_repository')
    assert git_pkg['ref'] == git_comp['source']['ref'] == ('secret', 'lora_proxy_ref')
    assert git_pkg['refresh'] == git_comp['refresh'] == '5min'
    assert git_pkg['files'] == [f'packages/{name}.yaml']
    assert local['packages']['firmware'] == ('include', f'packages/{name}.yaml')
    assert git_comp['source']['type'] == 'git'
    assert local['external_components'][0]['source'] == {'type': 'local', 'path': 'components'}
    assert git_comp['components'] == local['external_components'][0]['components'] == selected
    for component in selected:
        assert (ROOT / 'components' / component / '__init__.py').is_file()
    assert package['esphome']['min_version'] == '2026.11.0'
    if name == 'tracker':
        assert not ({'wifi', 'api', 'ota', 'mqtt'} & set(package))
    # Optional comparison against the exact previous release.
    if len(sys.argv) > 1:
        baseline = load(Path(sys.argv[1]) / f'{name}.yaml')
        baseline.pop('external_components')
        restored = yaml.load(re.sub(r'\$\{(\w+)\}', r'!secret \1', package_text), Loader=Loader)
        assert restored == baseline, f'{name}: baseline firmware changed'
    print(f'PASS: {name} remote/local entry points, package, secret mapping, component paths')
    if len(sys.argv) > 1:
        print(f'PASS: {name} firmware configuration unchanged from baseline')
proxy = load(ROOT / 'packages/proxy.yaml')
tracker = load(ROOT / 'packages/tracker.yaml')
for key in ('frequency', 'bandwidth', 'spreading_factor', 'coding_rate', 'preamble_size', 'sync_value', 'crc_enable'):
    assert proxy['sx126x'][key] == tracker['sx126x'][key]
print('PASS: matching radio settings; no network stack on tracker')
