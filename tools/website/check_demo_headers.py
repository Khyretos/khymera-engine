#!/usr/bin/env python3
"""Checks, on a running website, the headers every browser demo needs, so a Play button can't ship blocked.

    python3 tools/website/check_demo_headers.py https://engine.example.org
    python3 tools/website/check_demo_headers.py http://127.0.0.1:8080

For the Play page and every demo page that has a player (data-player): the page may frame this site (CSP frame-src
'self') and is cross-origin isolated (COOP same-origin, COEP require-corp), which the game's threads need. For the
game it frames: only this site may frame it (frame-ancestors 'self', X-Frame-Options SAMEORIGIN), it is isolated
too, its folder serves no hidden files, and its locked packs open for this site's game and not for another site.
Exit 1 on any failure.
"""

import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request


def fetch(url, headers=None):
    request = urllib.request.Request(url, headers={"User-Agent": "kk-site-check", **(headers or {})})
    for attempt in range(8):
        try:
            with urllib.request.urlopen(request, timeout=30) as answer:
                return answer.status, {k.lower(): v for k, v in answer.headers.items()}, answer.read(200_000)
        except urllib.error.HTTPError as error:
            with error:
                # With every demo to check, this asks faster than the site lets one visitor (429): wait and ask again.
                if error.code != 429 or attempt == 7:
                    return error.code, {k.lower(): v for k, v in error.headers.items()}, b""
        time.sleep(1 + attempt)


def directive(policy, name):
    for part in policy.split(";"):
        words = part.split()
        if words and words[0] == name:
            return words[1:]
    return None


def check(base):
    """The failures found on the site at `base`, as lines; and how many demo pages were checked."""
    failures = []

    def need(ok, what):
        if not ok:
            failures.append(what)

    status, _, listing = fetch(base + "/demos/")
    need(status == 200, f"/demos/: {status}")
    pages = ["/play/"] + sorted(set(re.findall(r'href=["\']?[^"\' >]*?(/demos/[a-z0-9-]+/)', listing.decode(errors="replace"))))
    players = 0
    for page in pages:
        status, headers, body = fetch(base + page)
        if status != 200:
            need(False, f"{page}: {status}")
            continue
        found = re.search(r'data-player[^>]*?data-src=["\']?([^"\' >]+)', body.decode(errors="replace"))
        if not found:
            need(page != "/play/", f"{page}: no player")
            continue
        players += 1
        policy = headers.get("content-security-policy", "")
        need("'self'" in (directive(policy, "frame-src") or []), f"{page}: CSP does not allow its frame (frame-src 'self' missing)")
        need(headers.get("cross-origin-opener-policy") == "same-origin", f"{page}: COOP is not same-origin")
        need(headers.get("cross-origin-embedder-policy") == "require-corp", f"{page}: COEP is not require-corp")
        game = found.group(1)
        game = game if game.startswith("/") else page + game
        status, headers, body = fetch(base + game)
        need(status == 200, f"{game}: {status}")
        policy = headers.get("content-security-policy", "")
        need(directive(policy, "frame-ancestors") == ["'self'"], f"{game}: frame-ancestors is not 'self' alone")
        need(headers.get("x-frame-options", "").upper() == "SAMEORIGIN", f"{game}: X-Frame-Options is not SAMEORIGIN")
        need(headers.get("cross-origin-opener-policy") == "same-origin", f"{game}: COOP is not same-origin")
        need(headers.get("cross-origin-embedder-policy") == "require-corp", f"{game}: COEP is not require-corp")
        folder = game.rsplit("/", 1)[0] + "/"
        status, _, _ = fetch(base + folder + ".gitignore")
        need(status == 404, f"{folder}.gitignore: {status}, hidden files should not be served")
        script = re.search(r'src="(load-[0-9a-f]+\.js)"', body.decode(errors="replace"))
        if not script:
            continue  # an unlocked export
        status, _, code = fetch(base + folder + script.group(1))
        need(status == 200, f"{folder}{script.group(1)}: {status}")
        packs = re.findall(r'"u": "([^"]+)"', code.decode(errors="replace"))
        need(bool(packs), f"{folder}: no packs named")
        for pack in packs:
            url = urllib.parse.urljoin(base + folder, pack)
            own, _, _ = fetch(url, {"Sec-Fetch-Site": "same-origin", "Range": "bytes=0-99"})
            need(own in (200, 206), f"{folder}{pack}: {own} for this site's game")
            other, _, _ = fetch(url, {"Sec-Fetch-Site": "cross-site"})
            need(other == 403, f"{folder}{pack}: {other} for another site (expected 403)")
    return failures, players


def main(argv):
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    failures, players = check(argv[0].rstrip("/"))
    for line in failures:
        print("FAIL " + line)
    print(f"check_demo_headers: {players} players, {len(failures)} failures")
    return 1 if failures or not players else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
