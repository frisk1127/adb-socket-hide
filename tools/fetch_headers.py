#!/usr/bin/env python3
"""Fetch the pinned android16-6.12 DDK header layer without a container runtime."""
import hashlib
import json
from pathlib import Path
import sys
import urllib.request

REPOSITORY = "ylarod/ddk-min"
DIGEST = "00278a1d6b5bfe3356172f058f8fda6dc531eb2bc7a8af915e73dcf6ae958b82"


def main():
    destination = Path(sys.argv[1])
    destination.parent.mkdir(parents=True, exist_ok=True)
    token_url = f"https://ghcr.io/token?scope=repository:{REPOSITORY}:pull"
    with urllib.request.urlopen(token_url, timeout=30) as response:
        token = json.load(response)["token"]
    request = urllib.request.Request(
        f"https://ghcr.io/v2/{REPOSITORY}/blobs/sha256:{DIGEST}",
        headers={"Authorization": "Bearer " + token},
    )
    temporary = destination.with_suffix(destination.suffix + ".part")
    digest = hashlib.sha256()
    written = 0
    next_report = 64 * 1024 * 1024
    with urllib.request.urlopen(request, timeout=60) as response, temporary.open("wb") as output:
        while chunk := response.read(1024 * 1024):
            output.write(chunk)
            digest.update(chunk)
            written += len(chunk)
            if written >= next_report:
                print(f"Downloaded {written // (1024 * 1024)} MiB", flush=True)
                next_report += 64 * 1024 * 1024
    if digest.hexdigest() != DIGEST:
        raise SystemExit("DDK layer digest mismatch")
    temporary.replace(destination)
    print(f"Verified {written} bytes", flush=True)


if __name__ == "__main__":
    main()
