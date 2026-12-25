"""Rebuild certs/x509_crt_bundle.bin from Mozilla's root certificates.

Usage: python scripts/update_ca_bundle.py [cacert.pem]

Without an argument the current list is downloaded from curl.se. Behind a proxy that intercepts
HTTPS, point SSL_CERT_FILE to a file with its root certificate; it is not added to the bundle.

The output is what WiFiClientSecure::setCACertBundle() reads, the same format as gen_crt_bundle.py
in ESP-IDF v4.4 (big endian): the number of certificates, then for each one, sorted by subject:
subject length, key length, subject (DER), public key (DER SubjectPublicKeyInfo).
"""
import re
import ssl
import struct
import sys
import urllib.request
from pathlib import Path

SOURCE = "https://curl.se/ca/cacert.pem"
OUTPUT = Path(__file__).resolve().parent.parent / "certs" / "x509_crt_bundle.bin"
MIN_CERTIFICATES = 50  # Mozilla ships well over 100, fewer means a broken download
CONTEXT_VERSION = 0xA0  # tag of the optional version field in a certificate


def split(der):
    """Return the content of the first DER element, its full encoding and what follows it."""
    length, header = der[1], 2
    if length & 0x80:
        size = length & 0x7F
        length, header = int.from_bytes(der[2 : 2 + size], "big"), 2 + size
    end = header + length
    if end > len(der):
        raise ValueError("truncated certificate")
    return der[header:end], der[:end], der[end:]


def subject_and_key(certificate):
    fields = split(split(certificate)[0])[0]  # Certificate -> tbsCertificate
    if fields[0] == CONTEXT_VERSION:
        fields = split(fields)[2]
    for _ in ("serialNumber", "signature", "issuer", "validity"):
        fields = split(fields)[2]
    _, subject, fields = split(fields)
    return subject, split(fields)[1]


def main():
    if len(sys.argv) > 1:
        pem = Path(sys.argv[1]).read_text(encoding="utf-8")
    else:
        with urllib.request.urlopen(SOURCE, timeout=30) as response:
            pem = response.read().decode("utf-8")

    blocks = re.findall(r"-----BEGIN CERTIFICATE-----.+?-----END CERTIFICATE-----", pem, re.S)
    entries = sorted(subject_and_key(ssl.PEM_cert_to_DER_cert(block)) for block in blocks)
    if len(entries) < MIN_CERTIFICATES:
        sys.exit(f"Only {len(entries)} certificates found, keeping the old bundle")
    if len({subject for subject, _ in entries}) != len(entries):
        print("Warning: some certificates share a subject, only one of each is ever used")

    bundle = struct.pack(">H", len(entries))
    for subject, key in entries:
        bundle += struct.pack(">HH", len(subject), len(key)) + subject + key
    OUTPUT.parent.mkdir(exist_ok=True)
    OUTPUT.write_bytes(bundle)
    print(f"{OUTPUT}: {len(entries)} certificates, {len(bundle)} bytes")


if __name__ == "__main__":
    main()
