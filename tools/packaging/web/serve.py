#!/usr/bin/env python3
"""Serves an exported web game on this machine to try it (docs/WEB.md).

    python3 tools/packaging/web/serve.py dist/web/starter_game [--port 8080]

Then open http://localhost:8080/ in a browser. It sends the cross-origin
isolation headers the engine's threads need (SharedArrayBuffer), and the
right type for .wasm, so the page starts without the service worker.
Only for testing: it listens on localhost and serves one folder.
"""
import argparse
import functools
import http.server


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      '.wasm': 'application/wasm', '.js': 'text/javascript', '.data': 'application/octet-stream'}

    def end_headers(self):
        self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
        self.send_header('Cache-Control', 'no-cache')
        super().end_headers()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('folder', help='the exported game (the folder with index.html)')
    parser.add_argument('--port', type=int, default=8080)
    args = parser.parse_args()
    server = http.server.ThreadingHTTPServer(('127.0.0.1', args.port), functools.partial(Handler, directory=args.folder))
    print(f'Serving {args.folder} on http://localhost:{args.port}/ (Ctrl+C stops)')
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
