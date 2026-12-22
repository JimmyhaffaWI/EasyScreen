"""Self-signed HTTPS for the installer, so recovery passphrases never cross the network in clear.

Optional: if a certificate cannot be made the plain installer keeps working and
passphrase actions remain limited to the local (SSH tunnel) connection.
"""
import logging
import os
import ssl
import subprocess
import tempfile

log = logging.getLogger("tls")
PORT = 8443
PEM = "/etc/easyscreen-pi-tls.pem"     # certificate and private key, root only


def _generate():
    with tempfile.TemporaryDirectory(dir="/run") as work:
        key, cert = os.path.join(work, "key"), os.path.join(work, "cert")
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
                        "-nodes", "-days", "3650", "-subj", "/CN=easyscreen-pi.local",
                        "-addext", "subjectAltName=DNS:easyscreen-pi.local,DNS:easyscreen-pi",
                        "-keyout", key, "-out", cert], check=True, capture_output=True, timeout=60)
        with open(key, "rb") as k, open(cert, "rb") as c:
            return k.read() + c.read()


def context(persist, path=PEM):
    """A server context, or None when HTTPS cannot be offered."""
    try:
        if not os.path.exists(path):
            persist.write(path, _generate(), 0o600)
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.minimum_version = ssl.TLSVersion.TLSv1_2
        ctx.load_cert_chain(path)
        return ctx
    except (OSError, ssl.SSLError, subprocess.SubprocessError) as exc:
        log.warning("secure setup page unavailable: %s", exc)
        return None


def fingerprint(path=PEM):
    """SHA-256 of the certificate, to compare with what the browser shows."""
    import hashlib
    try:
        with open(path, encoding="ascii") as stream:
            text = stream.read()
        start = text.index("-----BEGIN CERTIFICATE-----")
        der = ssl.PEM_cert_to_DER_cert(text[start:].strip() + "\n")
        value = hashlib.sha256(der).hexdigest().upper()
        return ":".join(value[i:i + 2] for i in range(0, len(value), 2))
    except (OSError, ValueError):
        return ""
