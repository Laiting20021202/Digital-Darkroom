// This separate URL can be reached through older, cache-first versions.
// Never clear browser data or reload an editor in another tab.
async function update(){
  const r=await navigator.serviceWorker.register('./sw.js',{updateViaCache:'none'})
  if(!r.installing)await r.update()
  const next=r.installing||r.waiting||r.active
  if(!next)throw new Error()
  await new Promise((resolve,reject)=>{
    function check(){
      if(next.state==='installed')next.postMessage('apply-update')
      if(next.state==='activated')resolve()
      if(next.state==='redundant')reject()
    }
    next.addEventListener('statechange',check)
    check()
  })
  location.replace('./')
}
function fallback() {
  document.querySelector('p').textContent='更新尚未完成。請確認網路連線，關閉其他暗房視窗後再試。已儲存的圖庫會保留。'
  document.querySelector('a').hidden=false
}
setTimeout(fallback,25000)
update().catch(fallback)
