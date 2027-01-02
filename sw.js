// pack.py fills these from the files actually shipped, including the engine.
const version='e4c7f132aa272c83a459'
const prefix='digital-darkroom:'+self.registration.scope+':'
const cacheName=prefix+version
const assets=["index.html", "update.html", "update.js", "manifest.webmanifest", "app.css", "controls.css", "worker.js", "codec.js", "app.js", "controls.js", "library.js", "canvas.js", "export.js", "licenses.txt", "icon-180.png", "icon-192.png", "icon-512.png", "assets/Allura-OFL.txt", "assets/Allura.woff2", "assets/riviera.webp", "engine.js", "engine.wasm"]
const home=new URL('./index.html',self.registration.scope).href
self.addEventListener('install',event=>event.waitUntil((async()=>{
  const cache=await caches.open(cacheName)
  await cache.addAll(assets.map(path=>new Request(new URL(path,self.registration.scope),{cache:'reload'})))
})()))
// Activate early only when the user explicitly opens the update page.
self.addEventListener('message',event=>{
  if(event.data==='apply-update' && event.source?.url &&
     new URL(event.source.url).pathname===new URL('./update.html',self.registration.scope).pathname)
    event.waitUntil(self.skipWaiting())
})
self.addEventListener('activate',event=>event.waitUntil((async()=>{
  for(const k of await caches.keys()) if(k.startsWith(prefix)&&k!==cacheName) await caches.delete(k)
  await self.clients.claim()
})()))
self.addEventListener('fetch',event=>{
  const url=new URL(event.request.url)
  if(event.request.method!=='GET'||!url.href.startsWith(self.registration.scope)) return
  const target=url.pathname===new URL(self.registration.scope).pathname?home:url.href
  event.respondWith((async()=>{
    const cache=await caches.open(cacheName)
    const hit=await cache.match(target,{ignoreSearch:true})
    return hit || fetch(event.request)
  })())
})
