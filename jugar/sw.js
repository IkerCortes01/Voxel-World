// Service worker: guarda el juego entero en el telefono para jugar sin red
// despues de la primera visita (la "descarga" de la version Android).
// Cambiar VERSION en cada publicacion para que los telefonos se actualicen.
// Movil 1.2 (2026-12-22): especies nuevas (JSON nuevos) y vida de los colibries.
// Movil 1.3 (2026-12-23): bloques, minerales, biomas, clima, horno, nado y aire del PC.
//   Atlas en tres hojas (atlas.png + atlas_b.png con alfa, atlas_c.jpg opaca).
const VERSION = 'vwm-1.3.0-1';
const ARCHIVOS = [
  './', './index.html', './juego.css?v=3', './manifest.webmanifest',
  './js/main.js?v=4', './js/main.js', './js/bloques.js', './js/capas.js', './js/clima.js', './js/ruido.js', './js/mundo.js', './js/malla.js',
  './js/render.js', './js/jugador.js', './js/controles.js', './js/audio.js', './js/barras.js', './js/recetas.js',
  './js/fauna/ia.js', './js/fauna/cuerpo.js', './js/fauna/fauna.js',
  './ia/pecari.json', './ia/pecari_labios.json', './ia/colibri.json', './ia/colibri_garganta_rubi.json', './ia/colibri_berilo.json',
  './texturas/atlas.png', './texturas/atlas_b.png', './texturas/atlas_c.jpg', './texturas/icono-192.png', './texturas/icono-512.png',
];

self.addEventListener('install', ev => {
  ev.waitUntil(caches.open(VERSION).then(c => c.addAll(ARCHIVOS)).then(() => self.skipWaiting()));
});

self.addEventListener('activate', ev => {
  ev.waitUntil(caches.keys().then(ks => Promise.all(ks.filter(k => k !== VERSION).map(k => caches.delete(k)))).then(() => self.clients.claim()));
});

// Red primero (asi una version nueva se ve en cuanto hay conexion) y, sin
// red, lo guardado.
self.addEventListener('fetch', ev => {
  const req = ev.request;
  if (req.method !== 'GET' || new URL(req.url).origin !== location.origin) return;
  ev.respondWith(
    fetch(req).then(r => {
      if (r.ok) { const copia = r.clone(); caches.open(VERSION).then(c => c.put(req, copia)); }
      return r;
    }).catch(() => caches.match(req, { ignoreSearch: true }).then(r => r || caches.match('./index.html')))
  );
});
