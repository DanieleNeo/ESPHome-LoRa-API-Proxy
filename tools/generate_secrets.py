import base64, secrets
for name in ('gateway_api_key','tracker_api_key','lora_radio_key'):
    print(f'{name}: "{base64.b64encode(secrets.token_bytes(32)).decode()}"')
print(f'gateway_ota_password: "{secrets.token_urlsafe(24)}"')
