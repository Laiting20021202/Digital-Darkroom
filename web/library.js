// Keep immutable originals apart from frequently updated, small edit records.
let database
export function connect() {
  return new Promise((resolve,reject)=>{
    const req=indexedDB.open('digital-darkroom:'+new URL('./',location.href).pathname,1)
    req.onupgradeneeded=()=>{
      for(const name of ['originals','photos','settings']) req.result.createObjectStore(name)
    }
    req.onsuccess=()=>{database=req.result; resolve()}
    req.onerror=()=>reject(req.error)
    req.onblocked=()=>reject(new Error('請關閉其他暗房分頁再重試'))
  })
}
function transaction(stores,mode,run) {
  return new Promise((resolve,reject)=>{
    const tx=database.transaction(stores,mode)
    const req=run(name=>tx.objectStore(name))
    tx.onabort=()=>reject(tx.error||new Error('寫入中斷'))
    tx.oncomplete=()=>resolve(req?.result)
    // All writes are already queued. Start committing before a fast tab close.
    if(mode==='readwrite')tx.commit?.()
  })
}
export const read=(store,key)=>transaction([store],'readonly',get=>
  key===undefined ? get(store).getAll() : get(store).get(key))
export const save=(store,key,value)=>transaction([store],'readwrite',get=>get(store).put(value,key))
export const addPhoto=(record,file)=>transaction(['photos','originals'],'readwrite',get=>{
  get('photos').add(record,record.id)
  get('originals').add(file,record.id)
})
export const removePhoto=id=>transaction(['photos','originals'],'readwrite',get=>{
  get('photos').delete(id)
  get('originals').delete(id)
})
