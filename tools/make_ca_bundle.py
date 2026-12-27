#!/usr/bin/env python3
"""Write firmware/certs/x509_crt_bundle.bin: all root certificates that browsers trust.

    pip install cryptography
    curl -o cacert.pem https://curl.se/ca/cacert.pem
    python3 tools/make_ca_bundle.py cacert.pem

cacert.pem is the list of Mozilla, published by the curl project (license: MPL 2.0).
Format, as the ESP32 core expects it: number of entries, then for each entry the length of the
name, the length of the key, the name, the key. Sorted by name, because the core searches by halves.
"""
import sys
from pathlib import Path
from struct import pack

from cryptography import x509
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

OUT = Path(__file__).resolve().parent.parent / "firmware/certs/x509_crt_bundle.bin"


def main():
    certificates = x509.load_pem_x509_certificates(Path(sys.argv[1]).read_bytes())
    entries = sorted((c.subject.public_bytes(), c.public_key().public_bytes(Encoding.DER, PublicFormat.SubjectPublicKeyInfo))
                     for c in certificates)
    data = pack(">H", len(entries)) + b"".join(pack(">HH", len(n), len(k)) + n + k for n, k in entries)
    OUT.write_bytes(data)
    print(f"wrote {len(entries)} certificates, {len(data)} bytes")


if __name__ == "__main__":
    main()
