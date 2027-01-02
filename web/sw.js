// pack.py fills these from the files actually shipped, including the engine.
const version='__BUILD__'
const prefix='digital-darkroom:'+self.registration.scope+':'
const cacheName=prefix+version
const assets=__PRECACHE__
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
