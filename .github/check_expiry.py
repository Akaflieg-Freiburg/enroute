#!/usr/bin/env python3

"""Check the provisioning profiles and certificates in this repository for expiry.

Checks all files under version control, without submodules:

- provisioning profiles of Apple, and the certificates that they accept
- X.509 certificates, in files of their own or embedded in text files

Key stores with a password (.p12, .jks) cannot be checked. Needs openssl.

Exit code 0 if everything is valid for long enough. Otherwise, the exit code is 1
and the problems are written to the report, in Markdown.
"""

import argparse
import plistlib
import re
import subprocess
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path

PROFILES = {".provisionprofile", ".mobileprovision"}
CERTIFICATES = {".cer", ".crt", ".der"}
PEM = re.compile(rb"-----BEGIN (?:TRUSTED )?CERTIFICATE-----\s.+?-----END (?:TRUSTED )?CERTIFICATE-----", re.DOTALL)


def openssl(*args, data):
    return subprocess.run(["openssl", *args], input=data, capture_output=True, check=True).stdout


def certificate(data, form):
    """Returns name and expiry date of a certificate."""
    text = openssl("x509", "-inform", form, "-noout", "-subject", "-enddate", "-nameopt", "multiline,utf8,-esc_msb",
                   data=data).decode()
    name = re.search(r"commonName\s*=\s*(.+)", text)
    end = re.search(r"notAfter=(.+)", text)[1].strip()
    expiry = datetime.strptime(end, "%b %d %H:%M:%S %Y GMT").replace(tzinfo=timezone.utc)
    return f"Certificate “{name[1].strip() if name else 'without name'}”", expiry


def items(path):
    """Yields name and expiry date of everything in the file that can expire."""
    data = path.read_bytes()
    suffix = path.suffix.lower()
    if suffix in PROFILES:
        profile = plistlib.loads(openssl("smime", "-verify", "-noverify", "-inform", "DER", data=data))
        yield f"Provisioning profile “{profile['Name']}”", profile["ExpirationDate"].replace(tzinfo=timezone.utc)
        for der in profile["DeveloperCertificates"]:
            yield certificate(der, "DER")
        return
    pems = PEM.findall(data)
    for pem in pems:
        yield certificate(pem, "PEM")
    if suffix in CERTIFICATES and not pems:
        yield certificate(data, "DER")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--days", type=int, default=45, help="report what expires within this many days (default: 45)")
    parser.add_argument("--report", type=Path, help="write the problems to this file")
    args = parser.parse_args()

    now = datetime.now(timezone.utc)
    files = subprocess.run(["git", "ls-files", "-z"], capture_output=True, check=True).stdout.decode().split("\0")
    checked = 0
    problems = []
    for file in filter(None, files):
        path = Path(file)
        if path.is_symlink() or not path.is_file():  # submodules are directories
            continue
        try:
            for name, expiry in items(path):
                checked += 1
                if expiry <= now:
                    status = "**expired**"
                elif expiry <= now + timedelta(days=args.days):
                    status = f"expires in {(expiry - now).days} days"
                else:
                    status = "ok"
                print(f"{file}: {name}, {expiry:%Y-%m-%d}: {status}")
                if status != "ok":
                    problems.append(f"| `{file}` | {name} | {expiry:%Y-%m-%d} | {status} |")
        except Exception as error:  # an unreadable file must not hide the others
            print(f"{file}: cannot be read: {error!r}")
            problems.append(f"| `{file}` | cannot be read, see the log | | **unknown** |")

    # The repository contains at least the profile for the Mac App Store
    if checked == 0 and not problems:
        sys.exit("Found nothing to check. Is this the right directory?")
    if not problems:
        return
    report = "\n".join([
        "These files have expired or will expire soon, or could not be checked:",
        "",
        "| File | Content | Expiry date | Status |",
        "| --- | --- | --- | --- |",
        *problems,
        "",
        "A provisioning profile only accepts the certificates it was made with. If a certificate "
        "expires, renew the certificate first and then create a new profile.",
        "",
        "For the Mac App Store, also renew the certificate “3rd Party Mac Developer Installer” (in Xcode: "
        "“Mac Installer Distribution”). It is not part of this repository and is not checked here.",
        ""])
    print("\n" + report)
    if args.report:
        args.report.write_text(report, encoding="utf-8")
    sys.exit(1)


if __name__ == "__main__":
    main()
