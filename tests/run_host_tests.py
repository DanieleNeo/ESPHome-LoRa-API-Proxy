import pathlib, subprocess, tempfile, os
root=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    for source in ('test.cpp', 'test_mdns.cpp', 'test_radio.cpp', 'test_control.cpp', 'test_immediate.cpp', 'test_survey.cpp', 'test_alpha2.cpp', 'test_alpha3.cpp', 'test_alpha4.cpp', 'test_alpha5.cpp', 'test_alpha6.cpp', 'test_alpha7.cpp', 'test_alpha8.cpp', 'test_alpha9.cpp', 'test_alpha10.cpp', 'test_alpha11.cpp', 'test_alpha12.cpp', 'test_alpha13.cpp', 'test_alpha14.cpp', 'test_alpha15.cpp', 'test_link_survey.cpp', 'test_passive_survey.cpp', 'test_rf_aggregation.cpp', 'test_link_quality.cpp', 'test_channel_recommendation.cpp', 'test_power_recommendation.cpp', 'test_traffic_schedule.cpp', 'test_adaptive_network.cpp'):
        exe=pathlib.Path(d)/(pathlib.Path(source).stem+('.exe' if os.name=='nt' else ''))
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2',str(root/source),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)

    rc=pathlib.Path(d)/'test_rc1'
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-I'+str(root/'sim/stubs'),str(root/'test_rc1.cpp'),'-o',str(rc)],check=True)
    subprocess.run([str(rc)],check=True)

    fixture=pathlib.Path(d)/('entity_wire_fixture.exe' if os.name=='nt' else 'entity_wire_fixture')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-I'+str(root.parent),str(root/'entity_wire_fixture.cpp'),'-o',str(fixture)],check=True)
    actual=subprocess.check_output([str(fixture)],text=True)
    expected=(root/'entity-wire-alpha10.golden').read_text(encoding='ascii')
    # Alpha13 intentionally replaces delta and composite command layouts.
    old=dict(line.split() for line in expected.splitlines())
    new=dict(line.split() for line in actual.splitlines())
    assert old.keys()==new.keys()
    legacy=bytes.fromhex(old.pop('delta')); current=bytes.fromhex(new.pop('delta'))
    # Header + two-byte catalog mask; scalar section unchanged; then property
    # masks: Light brightness only, Cover all 3, Climate action/current/target.
    assert current==bytes((0,250))+legacy[2:12]+legacy[14:33]+bytes.fromhex('0400de070c41020e030000a8410000b841'), (legacy.hex(),current.hex())
    for key,suffix in [('command_19','0300010000003f'),('command_21','03030000b041')]:
        previous=bytes.fromhex(old.pop(key)); actual=bytes.fromhex(new.pop(key))
        assert actual==bytes((3,))+previous[1:28]+bytes.fromhex(suffix), key
    assert old==new, 'unintended change in other alpha10 records'
    print(f'PASS: {len(old)} unchanged golden records; explicit new delta and two command layouts')
