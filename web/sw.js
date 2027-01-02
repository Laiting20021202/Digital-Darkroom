// pack.py fills these from the files actually shipped, including the engine.
const version='__BUILD__'
const release='__RELEASE__'
const scope=self.registration.scope
const base=new URL(scope).pathname
const prefix='digital-darkroom:'+scope+':'
const cacheName=prefix+version
const assets=__PRECACHE__

async function verified(path){
  const response=await fetch(scope+path+'?build='+version,{cache:'no-store'})
  if(!response.ok)throw new Error('Failed to fetch '+path)
  const digest=await crypto.subtle.digest('SHA-256',await response.clone().arrayBuffer())
  const hex=Array.from(new Uint8Array(digest),v=>v.toString(16).padStart(2,'0')).join('')
  if(hex!==assets[path])throw new Error('Build mismatch: '+path)
  return response
}
self.addEventListener('install',event=>event.waitUntil((async()=>{
  // A CDN can serve the previous build for individual files during deployment.
  const paths=Object.keys(assets)
  const responses=await Promise.all(paths.map(verified))
  const cache=await caches.open(cacheName)
  await Promise.all(paths.map((path,i)=>cache.put(scope+path,responses[i])))
})()))
// Activate early only when the user explicitly opens the update page.
self.addEventListener('message',event=>{
  if(event.data==='get-version')event.waitUntil((async()=>{
    const windows=await self.clients.matchAll({type:'window',includeUncontrolled:true})
    const otherEditors=windows.filter(client=>{
      const url=new URL(client.url)
      return client.id!==event.source.id&&url.href.startsWith(scope)&&
        (url.pathname===base||url.pathname===base+'index.html')
    }).length
    event.ports[0]?.postMessage({version:release,build:version,otherEditors})
  })())
  if(event.data!=='apply-update'||!event.source?.url)return
  const url=new URL(event.source.url)
  if(url.href.startsWith(scope)&&/^update(-\d+\.\d+\.\d+)?\.html$/.test(url.pathname.slice(base.length)))
    event.waitUntil(self.skipWaiting())
})
self.addEventListener('activate',event=>event.waitUntil((async()=>{
  for(const k of await caches.keys()) if(k.startsWith(prefix)&&k!==cacheName) await caches.delete(k)
  await self.clients.claim()
})()))
self.addEventListener('fetch',event=>{
  const url=new URL(event.request.url)
  if(event.request.method!=='GET'||!url.href.startsWith(scope)) return
  const path=url.pathname.slice(base.length)||'index.html'
  if(!Object.hasOwn(assets,path))return
  event.respondWith((async()=>{
    const cache=await caches.open(cacheName)
    return await cache.match(scope+path) || verified(path)
  })())
})
