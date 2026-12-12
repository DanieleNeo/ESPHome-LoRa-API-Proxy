"""Compile the actual checkpoint expression with both unsigned base types.

Xtensa uses unsigned long for uint32_t, unlike the Linux host's unsigned int.
On LP64 the long is wider; this test models template deduction, not the ABI.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
header = (root / 'components/lora_api_wire/durable_transport.h').read_text()
statements = re.findall(r'const uint32_t ceiling=std::min[^;]+;', header)
assert len(statements) == 1, 'Expected exactly one capped checkpoint expression'
source = '''#include <algorithm>
template<typename U> constexpr U checkpoint(U need) {
    using uint32_t = U;
    STATEMENT
    return ceiling;
}
template<typename U> constexpr bool boundaries() {
    return checkpoint(U{0}) == 0 && checkpoint(U{1}) == 1000 &&
        checkpoint(U{1000}) == 1000 && checkpoint(U{1001}) == 2000 &&
        checkpoint(U{3599999}) == 3600000 &&
        checkpoint(U{3600000}) == 3600000 &&
        checkpoint(U{3600001}) == 3600000;
}
static_assert(boundaries<unsigned int>());
static_assert(boundaries<unsigned long>());
int main() {}
'''.replace('STATEMENT', statements[0])
with tempfile.TemporaryDirectory() as d:
    cpp = Path(d) / 'checkpoint.cpp'
    cpp.write_text(source)
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsyntax-only', str(cpp)], check=True)
print('PASS: actual durable checkpoint expression, unsigned int and unsigned long, rounding and cap boundaries (host type model)')
