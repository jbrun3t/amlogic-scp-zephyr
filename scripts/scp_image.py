#!/usr/bin/env python3
"""Wrap an SCP firmware binary in Amlogic's G12 image header (the form `aml_encrypt --bl30sig` makes).

Same layout as U-Boot's `mkimage -T amlimage` (tools/amlimage.c): 16-byte nonce, 64-byte header,
SHA-256 digest of header + data, padding to 4 KiB, payload. The payload is padded to a 512-byte
multiple instead of the fixed BL2 size, as in Amlogic's BL30 images (payload_size 0xd400).

usage: scp_image.py <zephyr.bin> <scp.img> [largest payload, in bytes; 0 for no limit]
"""
import hashlib
import struct
import sys

HEADER_OFFSET = 0x10
HEADER_SIZE = 0x40
PAYLOAD_OFFSET = 0x1000
DIGEST_SIZE = 512

fin, fout = sys.argv[1:3]
max_payload = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0
payload = open(fin, "rb").read()
if max_payload and len(payload) > max_payload:
    sys.exit(f"{fin}: {len(payload)} bytes, above the {max_payload} the SCP loader takes")
payload += b"\0" * (-len(payload) % 512)

total = HEADER_SIZE
digest_offset = total
total += DIGEST_SIZE
key_offset = total
key_size = PAYLOAD_OFFSET - HEADER_OFFSET - key_offset
total += key_size
payload_offset = total
total += len(payload)
data_offset = digest_offset + 32
data_size = total - data_offset

hdr = struct.pack("<IIBBBBIIIIIIIIIIIII", 0x4c4d4140, total, HEADER_SIZE, 0, 1, 1, 0,
                  0, digest_offset, DIGEST_SIZE, data_offset, 0, key_offset, key_size,
                  data_size, 0, payload_offset, len(payload), 0)
assert len(hdr) == HEADER_SIZE
body = bytearray(hdr + b"\0" * (payload_offset - HEADER_SIZE) + payload)
body[digest_offset:digest_offset + 32] = hashlib.sha256(
    bytes(body[:HEADER_SIZE]) + bytes(body[data_offset:data_offset + data_size])).digest()
open(fout, "wb").write(b"\0" * HEADER_OFFSET + bytes(body))
