// An old tab still runs its own editor after a new worker takes control.
// Only navigate the tab that explicitly requested the update.
const expected='__RELEASE__'
const sw=navigator.serviceWorker
const status=document.querySelector('p')
const actions=document.querySelector('form')
actions.hidden=true
let stopped=false
function fallback(){
  stopped=true
  status.textContent='尚未確認 '+expected+' 版。請連網後再試，圖庫和編輯記錄會保留。'
  actions.hidden=false
}
const timeout=setTimeout(fallback,45000)
async function update(){
  const r=await sw.register('./sw.js',{updateViaCache:'none'})
  if(!r.installing)await r.update()
  const next=r.installing||r.waiting||r.active
  if(!next)throw new Error()
  await new Promise((resolve,reject)=>{
    function check(){
      if(stopped||next.state==='redundant')return reject()
      if(next.state==='installed')next.postMessage('apply-update')
      if(next.state==='activated'&&sw.controller===next){
        sw.removeEventListener('controllerchange',check)
        resolve()
      }
    }
    sw.addEventListener('controllerchange',check)
    next.addEventListener('statechange',check)
    check()
  })
  const {port1,port2}=new MessageChannel()
  const info=await new Promise((resolve,reject)=>{
    const timer=setTimeout(reject,4000)
    port1.onmessage=e=>{clearTimeout(timer);resolve(e.data)}
    next.postMessage('get-version',[port2])
  })
  port1.close()
  if(stopped||sw.controller!==next||!info.build||
     expected.localeCompare(info.version,'en',{numeric:true})>0)throw new Error()
  clearTimeout(timeout)
  try{sessionStorage.setItem('darkroom-update',JSON.stringify(info))}catch{}
  location.replace('./')
}
status.textContent='正在驗證 '+expected+' 版。完成後請留在這個分頁，圖庫和編輯記錄會保留。'
update().catch(()=>{clearTimeout(timeout);fallback()})
