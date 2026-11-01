// Cross-origin isolation for hosts that can't set headers (docs/WEB.md).
//
// The engine's threads are Web Workers sharing one memory (SharedArrayBuffer),
// which browsers allow only on a page sent with
//   Cross-Origin-Opener-Policy: same-origin
//   Cross-Origin-Embedder-Policy: require-corp
// A server that sends those (tools/packaging/web/serve.py, itch.io with its
// SharedArrayBuffer box ticked) needs nothing more. Elsewhere, such as GitHub
// Pages, this file installs itself as the page's service worker, adds the two
// headers to every response from the game's own folder, and reloads the page
// once so the browser sees them.
'use strict';

if (typeof window === 'undefined') {
    // The service worker.
    self.addEventListener('install', () => self.skipWaiting());
    self.addEventListener('activate', (event) => event.waitUntil(self.clients.claim()));
    self.addEventListener('fetch', (event) => {
        const request = event.request;
        if (request.cache === 'only-if-cached' && request.mode !== 'same-origin') return;
        event.respondWith(fetch(request).then((response) => {
            if (response.status === 0) return response; // opaque: can't be changed
            const headers = new Headers(response.headers);
            headers.set('Cross-Origin-Opener-Policy', 'same-origin');
            headers.set('Cross-Origin-Embedder-Policy', 'require-corp');
            headers.set('Cross-Origin-Resource-Policy', 'same-origin');
            return new Response(response.body, { status: response.status, statusText: response.statusText, headers });
        }));
    });
} else if (!window.crossOriginIsolated && window.isSecureContext && navigator.serviceWorker) {
    // The page: register this file, then reload once it controls the page.
    // A second reload is never tried (sessionStorage), so a host that blocks
    // service workers shows the page's own message instead of looping.
    const key = 'kke-isolation-reloaded';
    let tried = false;
    try { tried = sessionStorage.getItem(key) === '1'; } catch (e) { /* storage off: try once anyway */ }
    if (!tried) {
        navigator.serviceWorker.register(document.currentScript.src).then((registration) => {
            const reload = () => {
                try { sessionStorage.setItem(key, '1'); } catch (e) { /* see above */ }
                location.reload();
            };
            if (registration.active && !navigator.serviceWorker.controller) reload();
            else navigator.serviceWorker.addEventListener('controllerchange', reload);
        }, (err) => console.warn('kke-isolation: service worker refused:', err));
    }
}
