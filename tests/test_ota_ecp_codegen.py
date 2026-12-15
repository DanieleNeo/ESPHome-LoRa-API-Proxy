#!/usr/bin/env python3
"""Static check: retain ECDSA only for opt-in deployment, never request TLS."""
import ast
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
for role in ('node', 'gateway'):
    tree = ast.parse((ROOT / f'components/lora_api_{role}/__init__.py').read_text())
    assert any(isinstance(n, ast.ImportFrom) and n.module == 'esphome.components.esp32' and any(a.name == 'require_mbedtls_ecp' for a in n.names) for n in tree.body)
    codegen = next(n for n in tree.body if isinstance(n, ast.AsyncFunctionDef) and n.name == 'to_code')
    branch = next(n for n in codegen.body if isinstance(n, ast.If) and ast.unparse(n.test) == "'ota_deployment' in c")
    calls = [n for n in ast.walk(codegen) if isinstance(n, ast.Call) and isinstance(n.func, ast.Name) and n.func.id == 'require_mbedtls_ecp']
    assert len(calls) == 1 and calls[0] in list(ast.walk(branch))
    assert not any(isinstance(n, ast.Call) and isinstance(n.func, ast.Name) and n.func.id in ('request_tls', 'require_mbedtls_tls') for n in ast.walk(codegen))
    print(f'PASS: {role} OTA codegen requests ECP only inside deployment branch, no TLS request')
