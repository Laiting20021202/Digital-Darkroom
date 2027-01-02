// pack.py fills these from the files actually shipped, including the engine.
const version='6666a6bdd61c30c23ba8'
const release='0.24.2'
const scope=self.registration.scope
const base=new URL(scope).pathname
const prefix='digital-darkroom:'+scope+':'
const cacheName=prefix+version
const assets={"index.html": "9f20378e8016c14fe3cfbb28451ccff8f724717e5e1a7bddfa7be848620865d7", "update.html": "10bd28147489bf60ecc58e2f83e5478569075151f8a762e60f4ed68fb9221e6b", "update.js": "59bf1796f5beca3725daaf958e04926719c9c1d79603f7251dd9a8f7805f0f84", "manifest.webmanifest": "daa3ca6958f62057c36bc07f54c757b13e89718545c89ceceaf08df144418df2", "app.css": "59e7d313879f37f3675fc0af60ffc0b8c7707ead70dfc2eca082caf149ba979a", "controls.css": "1c57e6b6a8b12f1819f17a918ba65f3a6ce6b56e42307e72c625f479c568ecf1", "worker.js": "96de2e39a092f4a9191760c295c19c34d8276ca001590fb9efc2f0e36b6fd8f0", "codec.js": "4409f7a2bf178071e19ed10484176eb1632b11f6f69b58342c8eaaee0c031305", "app.js": "f7116688dd5da70abcb9a336bc738e0547433967f7af6674652af671c0f613a4", "controls.js": "f38593d90a89252f1d55350dc9798ea7dea40d69f78d4374b58be9917843f383", "library.js": "c04db4d2ae3397f7772c92843be3ee789bb114c89563aaff637a92e18d522c4d", "canvas.js": "00a8d0c9dc55d5634c400720cdb24791e75adf3c4190576b81fbe2302849f618", "export.js": "ecb4832043127d67d7331839ee35f9c35b3b283bff07d829e1a01655d5b72fee", "licenses.txt": "8146abe1645d0c54676fdb768e51b4bfbe4811190800f3ed92e21ad23f89e76a", "icon-180.png": "eedd1aeb39b449c2b9bfc01e497dd14a6b9f7b4027f66927d5bf32a14d233c3d", "icon-192.png": "21fb0f3b7469197382888981a39407432feb7901b9d3645ab5fdd9aade6f2a75", "icon-512.png": "e872ab32272bffe7fcdf5895507de9fff6f34e8c9f8dc92161946120b2e6302c", "assets/Allura-OFL.txt": "eea1157c41ebcbb7bb6732328f2a804a56b3f2744e456a116311aa2eb8cafce4", "assets/Allura.woff2": "e50e7320da1bbfcfde2ed61f5851ab4c5da0f3074a1fd0717534e829394abb9f", "assets/riviera.webp": "eb7c1637fc151c32973cc99376e569702ccdc64953ccf888ede00cf9e4718187", "update-0.24.2.html": "10bd28147489bf60ecc58e2f83e5478569075151f8a762e60f4ed68fb9221e6b", "update-0.24.2.js": "59bf1796f5beca3725daaf958e04926719c9c1d79603f7251dd9a8f7805f0f84", "engine.js": "6ba0b16e2ab0c84a2ca3c1c67e8d15e08d82948ac8a6d20a6beb633553aa7dcb", "engine.wasm": "f7acd1706dfd1535028503292d83448ce08e1a0087b3fb7f93e596a9f6bc38c4"}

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
