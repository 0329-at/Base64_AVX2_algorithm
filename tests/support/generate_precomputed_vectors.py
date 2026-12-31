# SPDX-License-Identifier: LicenseRef-MITNC-1.1
# Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

"""Generate tests/support/precomputed_vectors.hpp from independent oracles.

Provenance: CPython 3.15.2 standard library only (base64, hashlib, random).
The generated header is checked into tests/support/ so the C++ test suite has
zero runtime dependency on Python. Regenerate from the repository root with:

    python tests/support/generate_precomputed_vectors.py

Oracles:
  * base64.b64encode / base64.urlsafe_b64encode for padded encodings;
    unpadded forms are obtained by stripping the trailing '=' characters.
  * hashlib.sha256 for digests of large deterministic inputs and their four
    encoded forms. The xorshift32 pattern below mirrors pattern_bytes() in
    tests/support/test_helpers.hpp exactly.
"""

from __future__ import annotations

import base64
import hashlib
import random
import sys
from pathlib import Path

MASK = 0xFFFFFFFF


def pattern_bytes(size: int, seed: int) -> bytes:
    """Mirror tests/support/test_helpers.hpp pattern_bytes() (xorshift32)."""
    state = seed if seed != 0 else 0x9E3779B9
    out = bytearray(size)
    for i in range(size):
        state = (state ^ ((state << 13) & MASK)) & MASK
        state = (state ^ (state >> 17)) & MASK
        state = (state ^ ((state << 5) & MASK)) & MASK
        out[i] = (state >> 16) & 0xFF
    return bytes(out)


def encodings(data: bytes) -> tuple[bytes, bytes, bytes, bytes]:
    std_padded = base64.b64encode(data)
    url_padded = base64.urlsafe_b64encode(data)
    return (
        std_padded,
        std_padded.rstrip(b"="),
        url_padded,
        url_padded.rstrip(b"="),
    )


def cxx(value: bytes | str) -> str:
    if isinstance(value, str):
        value = value.encode("ascii")
    text = value.decode("ascii")
    for bad in ("\\", '"'):
        assert bad not in text
    assert all(32 <= ord(ch) < 127 for ch in text)
    return '"' + text + '"'


def build_header() -> str:
    lines: list[str] = []
    lines += [
        "// SPDX-License-Identifier: LicenseRef-MITNC-1.1",
        "// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE",
        "",
        "#pragma once",
        "",
        "// GENERATED FILE - do not edit by hand.",
        "// Regenerate with: python tests/support/generate_precomputed_vectors.py",
        "// Oracle: CPython 3.15.2 standard library (base64, hashlib, random).",
        "// See the generator script for provenance and generation details.",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <string_view>",
        "",
        "namespace precomputed {",
        "",
        "struct PythonVector {",
        "    std::string_view hex_input;",
        "    std::string_view standard_padded;",
        "    std::string_view standard_unpadded;",
        "    std::string_view urlsafe_padded;",
        "    std::string_view urlsafe_unpadded;",
        "};",
        "",
        "// Inputs: hand-picked edge cases plus deterministic random bytes from",
        "// random.Random(0x5EED2026).randbytes(length). Encodings produced by",
        "// base64.b64encode / base64.urlsafe_b64encode.",
        "inline constexpr PythonVector kPythonVectors[] = {",
    ]

    special = [
        b"", b"f", b"fo", b"foo", b"foob", b"fooba", b"foobar",
        b"hello, world!", bytes(range(256)),
        b"\x00", b"\x00\x00", b"\x00\x00\x00",
        b"A\x00B", b"A\x00", b"AB\x00",
        b"\xfb\xef\xbe", b"\xff\xff\xfe", b"\xff\xff\xff",
        b"\xfb", b"\xff", b"\xfb\xef", b"\xff\xff",
        b"\x00\xff\x00\xff", b"\x80" * 7, b"\x7f" * 8,
        b"\xff" * 31, b"\xf0" * 32, b"\x0f" * 33,
    ]
    rng = random.Random(0x5EED2026)
    random_lengths = [
        *range(1, 71),
        95, 96, 97, 98, 99, 100, 127, 128, 129, 255, 256, 257, 511, 512, 513, 1024,
    ]
    vectors = list(special)
    for length in random_lengths:
        vectors.append(rng.randbytes(length))

    for data in vectors:
        forms = encodings(data)
        lines.append(
            "    {" + ", ".join([cxx(data.hex())] + [cxx(form) for form in forms]) + "},"
        )
    lines += [
        "};",
        "",
        "struct DigestVector {",
        "    std::size_t size;",
        "    std::uint32_t seed;",
        "    std::string_view sha256_input;",
        "    std::string_view sha256_standard_padded;",
        "    std::string_view sha256_standard_unpadded;",
        "    std::string_view sha256_urlsafe_padded;",
        "    std::string_view sha256_urlsafe_unpadded;",
        "};",
        "",
        "// Large deterministic inputs produced by pattern_bytes(size, seed) in",
        "// test_helpers.hpp, hashed with hashlib.sha256 (hex, lowercase).",
        "inline constexpr DigestVector kDigestVectors[] = {",
    ]
    digest_specs = [
        (1024, 0x5EED2026),
        (4096, 0x12345678),
        (65536, 0x0BADF00D),
        (262144, 0x64000001),
        (1048576, 0x00C0FFEE),
    ]
    for size, seed in digest_specs:
        data = pattern_bytes(size, seed)
        forms = encodings(data)
        digests = [hashlib.sha256(data).hexdigest()]
        digests += [hashlib.sha256(form).hexdigest() for form in forms]
        lines.append(
            "    {" + str(size) + "u, 0x" + format(seed, "08X") + "u, "
            + ", ".join(cxx(digest) for digest in digests) + "},"
        )
    lines += [
        "};",
        "",
        "} // namespace precomputed",
        "",
    ]
    return "\n".join(lines)


def main() -> int:
    output = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent / "precomputed_vectors.hpp"
    header = build_header()
    output.write_text(header, encoding="utf-8", newline="\n")
    vector_count = header.count('{"')  # informational only
    print(f"wrote {output} ({len(header)} bytes, {len(header.splitlines())} lines)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
