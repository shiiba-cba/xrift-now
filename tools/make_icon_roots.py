"""Build a bounded icon HTTPS trust store from certifi's Mozilla roots."""
from pathlib import Path

import certifi
from cryptography import x509
from cryptography.hazmat.primitives.serialization import Encoding
from cryptography.x509.oid import NameOID

# Roots used by common image hosts and CDNs. Keeping the store small avoids
# exhausting the ESP32's internal heap when the TLS library parses it.
prefixes = (
    "GTS Root ", "ISRG Root ", "Amazon Root CA ", "DigiCert Global Root ",
    "GlobalSign Root CA", "GlobalSign ", "USERTrust ", "Sectigo Public ",
    "Starfield Services Root Certificate Authority",
    "Microsoft RSA Root Certificate Authority", "Microsoft ECC Root Certificate Authority",
)
source = x509.load_pem_x509_certificates(Path(certifi.where()).read_bytes())
roots = []
for cert in source:
    name = cert.subject.get_attributes_for_oid(NameOID.COMMON_NAME)
    if name and name[0].value.startswith(prefixes):
        roots.append(cert.public_bytes(Encoding.PEM))
if not roots:
    raise RuntimeError("No icon CA roots found")
Path("assets/icon_roots.pem").write_bytes(b"".join(roots))
print(f"Icon trust store: {len(roots)} roots")
