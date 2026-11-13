#!/usr/bin/env python3
"""Runs web_net_probe in headless Chromium against a game server (docs/WEB.md
"Online play"): the engine's online client, compiled to WebAssembly, joins
over WebSocket and reports back.

    build/bin/tools/kke_server --port 27960 &         # any desktop host or server
    python3 tools/web_net_probe/run_probe.py build-web [--url ws://127.0.0.1:27960/]
    python3 tools/web_net_probe/run_probe.py build-web --directory ws://127.0.0.1:27950/   # list, then join

Prints the probe's line (PROBE OK players=N id=N, or PROBE FAIL why)
and exits 0 only on OK. Serves build-web/bin with the cross-origin isolation
headers threads need (as tools/packaging/web/serve.py does) on 127.0.0.1, so
Chrome's local network check lets the page reach a server on this machine.
"""
import argparse
import functools
import glob
import http.server
import os
import queue
import shutil
import subprocess
import sys
import tempfile
import threading
import urllib.parse

results = queue.Queue()


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      '.wasm': 'application/wasm', '.js': 'text/javascript'}

    def end_headers(self):
        self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
        self.send_header('Cache-Control', 'no-cache')
        super().end_headers()

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get('Content-Length', 0))).decode('utf-8', 'replace')
        self.send_response(204)
        self.end_headers()
        if self.path.endswith('/result'):
            results.put(body)

    def log_message(self, *args):
        pass


def find_chrome(given):
    if given:
        return given
    for name in ('chromium', 'chromium-browser', 'google-chrome', 'google-chrome-stable', 'chrome'):
        if shutil.which(name):
            return shutil.which(name)
    found = sorted(glob.glob('/opt/pw-browsers/chromium-*/chrome-linux*/chrome'))
    return found[-1] if found else None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('build', help='the web build folder (has bin/web_net_probe.html)')
    parser.add_argument('--url', default='ws://127.0.0.1:27960/', help='where the probe joins')
    parser.add_argument('--voice', choices=['send', 'listen'], help='voice chat: send the (fake) microphone, or listen for others')
    parser.add_argument('--name', default='Browser', help="the player's name")
    parser.add_argument('--directory', help='ask this directory (ws://host:27950/) for the server list first, then join from it')
    parser.add_argument('--game', default='kke', help="the server's game id")
    parser.add_argument('--chrome', help='a Chrome or Chromium binary (default: the first one found)')
    parser.add_argument('--port', type=int, default=8095, help='port this script serves the page on')
    parser.add_argument('--timeout', type=float, default=40.0)
    args = parser.parse_args()

    folder = os.path.join(args.build, 'bin')
    if not os.path.exists(os.path.join(folder, 'web_net_probe.html')):
        sys.exit(f'{folder}/web_net_probe.html is missing: cmake --build {args.build} --target web_net_probe')
    chrome = find_chrome(args.chrome)
    if not chrome:
        sys.exit('no Chrome or Chromium found: pass --chrome PATH')

    server = http.server.ThreadingHTTPServer(('127.0.0.1', args.port), functools.partial(Handler, directory=folder))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    params = {'url': args.url, 'game': args.game, 'name': args.name}
    if args.voice:
        params['voice'] = args.voice
    if args.directory:
        params['directory'] = args.directory
    query = urllib.parse.urlencode(params)
    page = f'http://127.0.0.1:{args.port}/web_net_probe.html?{query}'
    profile = tempfile.mkdtemp(prefix='kke-probe-')
    browser = subprocess.Popen([chrome, '--headless=new', '--no-sandbox', '--no-first-run', '--no-proxy-server',
                                '--disable-gpu', f'--user-data-dir={profile}',
                                # voice: a fake microphone (a beep), allowed without asking, sound without a click
                                '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream',
                                '--autoplay-policy=no-user-gesture-required', page],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        line = results.get(timeout=args.timeout)
    except queue.Empty:
        line = f'PROBE FAIL no answer from the page in {args.timeout:.0f} s'
    finally:
        browser.terminate()
        try:
            browser.wait(timeout=5)
        except subprocess.TimeoutExpired:
            browser.kill()
        server.shutdown()
        shutil.rmtree(profile, ignore_errors=True)
    print(line)
    sys.exit(0 if line.startswith('PROBE OK') else 1)


if __name__ == '__main__':
    main()
