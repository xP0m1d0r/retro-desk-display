#!/usr/bin/env python3
"""Is a server's certificate chain covered by the root certificates in the firmware?

    python3 tools/check_certificates.py api.open-meteo.com

Needs the openssl command. Checks the names in the chain; the signature is checked by openssl
against the key from our list.
"""
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

BUNDLE = Path(__file__).resolve().parent.parent / "firmware/certs/x509_crt_bundle.bin"


def read_bundle():
    data = BUNDLE.read_bytes()
    count, position, entries = struct.unpack(">H", data[:2])[0], 2, []
    for _ in range(count):
        name, key = struct.unpack(">HH", data[position:position + 4])
        position += 4
        entries.append((data[position:position + name], data[position + name:position + name + key]))
        position += name + key
    assert position == len(data), "the bundle has a wrong length"
    assert entries == sorted(entries), "the bundle is not sorted, the device could not search in it"
    return dict(entries)


def openssl(*args, data=b""):
    return subprocess.run(["openssl", *args], input=data, capture_output=True)


def main():
    host, roots = sys.argv[1], read_bundle()
    output = openssl("s_client", "-connect", f"{host}:443", "-servername", host, "-showcerts").stdout
    chain = re.findall(rb"-----BEGIN CERTIFICATE-----.+?-----END CERTIFICATE-----", output, re.S)
    if not chain:
        sys.exit(f"FAILED {host}: no certificates received")
    # Same rule as on the device: the last certificate must be signed by a root in the list.
    with tempfile.TemporaryDirectory() as folder:
        last = Path(folder) / "last.der"
        last.write_bytes(openssl("x509", "-outform", "DER", data=chain[-1]).stdout)
        issuer = next(((n, k) for n, k in roots.items() if n in last.read_bytes()
                       and is_issuer(n, last.read_bytes())), None)
        if not issuer:
            sys.exit(f"FAILED {host}: the root certificate is not in the firmware")
        if not signature_ok(last.read_bytes(), issuer[1], folder):
            sys.exit(f"FAILED {host}: the root certificate in the firmware does not match")
    print(f"{host}: chain of {len(chain)}, its root is one of the {len(roots)} in the firmware, signature matches")


def der(data, position):
    """Start of the content and end of one DER element."""
    length, start = data[position + 1], position + 2
    if length & 0x80:
        size = length & 0x7F
        length, start = int.from_bytes(data[start:start + size], "big"), start + size
    return start, start + length


def parts(data, position):
    start, end = der(data, position)
    found = []
    while start < end:
        _, stop = der(data, start)
        found.append((start, stop))
        start = stop
    return found


def is_issuer(name, certificate):
    body = parts(certificate, parts(certificate, 0)[0][0])
    first = 1 if certificate[body[0][0]] == 0xA0 else 0  # skip the version
    issuer = body[first + 2]
    return certificate[issuer[0]:issuer[1]] == name


def signature_ok(certificate, key, folder):
    body, algorithm, signature = parts(certificate, 0)
    folder = Path(folder)
    (folder / "body").write_bytes(certificate[body[0]:body[1]])
    start, end = der(certificate, signature[0])
    (folder / "signature").write_bytes(certificate[start + 1:end])
    (folder / "key").write_bytes(key)
    name = certificate[algorithm[0]:algorithm[1]]
    # The last byte of the algorithm number: sha256 or sha384 with RSA or ECDSA
    digest = {b"\x01\x01\x0b": "sha256", b"\x01\x01\x0c": "sha384", b"\x04\x03\x02": "sha256",
              b"\x04\x03\x03": "sha384"}[next(name[i:i + 3] for i in range(len(name) - 2) if name[i:i + 3] in (
                  b"\x01\x01\x0b", b"\x01\x01\x0c", b"\x04\x03\x02", b"\x04\x03\x03"))]
    pem = openssl("pkey", "-pubin", "-inform", "DER", "-in", str(folder / "key"))
    (folder / "key.pem").write_bytes(pem.stdout)
    run = openssl("dgst", f"-{digest}", "-verify", str(folder / "key.pem"), "-signature", str(folder / "signature"),
                  str(folder / "body"))
    return b"Verified OK" in run.stdout


if __name__ == "__main__":
    main()
