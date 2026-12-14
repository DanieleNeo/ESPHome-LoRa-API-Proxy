"""Optional Linux host simulation; requires g++ and OpenSSL development headers."""
from pathlib import Path
import os, subprocess, tempfile, argparse
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--backend',choices=['both','legacy','async'],default='both')
args=parser.parse_args()
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d)
    # The firmware's include layout is normally created by ESPHome codegen.
    wire=tmp/'esphome'/'components'/'lora_api_wire';wire.parent.mkdir(parents=True)
    wire.symlink_to(root/'components'/'lora_api_wire',target_is_directory=True)
    (wire.parent/"lora_api_gateway").symlink_to(root/"components"/"lora_api_gateway",target_is_directory=True)
    cxx=os.environ.get('CXX','g++')
    flags=[cxx,'-std=c++17','-Wall','-Wextra','-Werror','-O2','-DUSE_SENSOR','-DUSE_BINARY_SENSOR','-DUSE_TEXT_SENSOR','-DUSE_SWITCH','-DUSE_NUMBER','-DUSE_BUTTON','-DUSE_SELECT','-DUSE_LIGHT','-DUSE_COVER','-I'+str(root/'tests/sim/stubs'),'-I'+str(tmp)]
    sources=['tests/sim/transport.cpp','components/lora_api_gateway/lora_api_gateway.cpp','components/lora_api_node/lora_api_node.cpp','components/lora_radio/lora_radio.cpp','components/lora_gateway_survey/lora_gateway_survey.cpp']
    for backend in ('legacy','async') if args.backend=='both' else (args.backend,):
        extra=['-I'+str(root/'tests/sim/async_stubs')] if backend=='async' else []
        for rel in ('components/lora_radio/lora_radio.cpp','components/lora_api_gateway/mdns_registry.cpp'):
            subprocess.run(flags+extra+['-fsyntax-only',str(root/rel)],check=True)
        exe=tmp/('transport_sim_'+backend)
        subprocess.run(flags+extra+[str(root/s) for s in sources]+['-lcrypto','-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
