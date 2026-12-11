"""Read-only hardware integration test using the official ESPHome Python API client."""
import argparse
import asyncio
import base64
import getpass
from aioesphomeapi import APIClient, SensorInfo, SensorState

EXPECTED = {"latitude", "longitude", "altitude", "speed", "course", "satellites", "hdop", "battery_voltage"}

async def test(args, key):
    client = APIClient(args.host, args.port, None, noise_psk=key, client_info="LoRa Proxy qualification")
    try:
        await client.connect(login=True)
        info = await client.device_info()
        entities, services = await client.list_entities_services()
        assert info.name == args.name, info.name
        sensors = {e.object_id:e for e in entities if isinstance(e, SensorInfo)}
        assert EXPECTED <= sensors.keys() and len(entities)==len(sensors) and not services, entities
        print(f"PASS Noise / identity / registry: {info.name}, {info.mac_address}")
        events = asyncio.Queue()
        client.subscribe_states(events.put_nowait)
        names = {e.key:e.object_id for e in sensors.values()}
        received = {}
        async with asyncio.timeout(args.wait):
            while not EXPECTED <= received.keys():
                event = await events.get()
                if isinstance(event, SensorState) and event.key in names:
                    name = names[event.key]
                    received[name] = None if event.missing_state else event.state
        for name, value in received.items():
            print(f"{name}: {value if value is not None else 'MISSING'}")
        assert any(v is not None for v in received.values()), "No valid telemetry yet"
        print("PASS state subscription; compare values with gateway logs to verify provenance")
    finally:
        await client.disconnect()

if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("host")
    p.add_argument("--port",type=int,default=6054)
    p.add_argument("--name",default="loratracker866")
    p.add_argument("--wait",type=float,default=30)
    args=p.parse_args()
    key=getpass.getpass("Virtual Noise PSK (base64): ")
    if len(base64.b64decode(key,validate=True))!=32: p.error("Expected 32-byte base64 key")
    asyncio.run(test(args,key))
