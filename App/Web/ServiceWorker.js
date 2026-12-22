// Makes the page cross-origin isolated on a host that cannot send the headers
// for it, GitHub Pages: threads share their memory, which browsers allow only
// on such a page. PageHead.html registers it. It covers its own folder.
//
// It keeps no copy of any file. Each is checked with the server, past the
// browser's cache, so a new version is seen at once and a page never runs one
// version's script with another's .wasm.
const isolation = {
    'Cross-Origin-Opener-Policy': 'same-origin',
    'Cross-Origin-Embedder-Policy': 'require-corp',
};

const answer = async request =>
{
    // The threads run the page's own script, which has just been checked.
    const isThread = ['worker', 'audioworklet'].includes(request.destination);
    const response = await fetch(request, {cache: isThread ? 'default' : 'no-cache'});

    // Only the page and its workers have to carry the headers: the rest is
    // from the same origin. A redirect, which the browser follows itself, has
    // status 0.
    if (response.status === 0 || !(isThread || request.mode === 'navigate'))
        return response;

    const headers = new Headers(response.headers);

    for (const [name, value] of Object.entries(isolation))
        headers.set(name, value);

    const {status, statusText} = response;
    return new Response(response.body, {status, statusText, headers});
};

self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', event => event.waitUntil(self.clients.claim()));

self.addEventListener('fetch', event =>
{
    const {request} = event;

    if (request.method === 'GET'
        && new URL(request.url).origin === self.location.origin)
        event.respondWith(answer(request));
});
