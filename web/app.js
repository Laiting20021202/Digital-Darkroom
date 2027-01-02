import {attachCanvas} from './canvas.js'
import {createControls} from './controls.js'
import {setupExport} from './export.js'
import {rawLimit, readBytes, readFailure} from './codec.js'
import * as db from './library.js'

const $=id=>document.getElementById(id)
const release='__RELEASE__'
const paths={
  grid:'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
  install:'M12 2v12m-5-5 5 5 5-5M3 15v5h18v-5',
  add:'M5 12h14M12 5v14',minus:'M5 12h14',
  undo:'M9 4 3 10l6 6M3 10h11a6 6 0 0 1 6 6v3',redo:'M15 4l6 6-6 6M21 10H10a6 6 0 0 0-6 6v3',
  compare:'M12 2v20M9 5H3v14h6M15 5h6v14h-6M15 9h3v6h-3z',
  more:'M5 12h.1m6.9 0h.1m6.9 0h.1',close:'M6 6l12 12M6 18 18 6',
  share:'M12 15V2M7 7l5-5 5 5M5 10H3v11h18V10h-2',
  info:'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M12 11v6M12 7h.01',
  focus:'M3 9V3h6M15 3h6v6M21 15v6h-6M9 21H3v-6'
}
for(const b of document.querySelectorAll('[data-icon]')) {
  const key=b.dataset.icon
  b.insertAdjacentHTML('afterbegin','<svg aria-hidden="true" class="icon" viewBox="0 0 24 24"><path d="'+paths[key]+'"'+(key==='more'?' style="stroke-width:3.4"':'')+'/></svg>')
  if(b.ariaLabel)b.title=b.ariaLabel
}
document.querySelectorAll('.dismiss').forEach(b=>b.onclick=()=>b.closest('dialog').close())
const sheet=$('sheet'), content=sheet.querySelector('.content')
let timer, offline=false, writable=false, busy=true
function notify(text,ms=3400) {
  clearTimeout(timer)
  $('status').textContent=text
  $('status').hidden=!text
  if(ms)timer=setTimeout(()=>$('status').hidden=true,ms)
}
const error=e=>notify(e.message||String(e),6500)
const storageError=()=>notify('暫時無法儲存。請先匯出成品，並確認空間充足、已離開私密瀏覽。',9000)
function elem(tag,text,parent=content) {
  const e=document.createElement(tag)
  if(text)e.textContent=text
  parent.append(e)
  return e
}
function button(text,onclick,parent,cls) {
  const b=elem('button',text,parent)
  b.onclick=onclick
  if(cls)b.className=cls
  return b
}
function modal(title,cls='') {
  sheet.className=cls
  sheet.querySelector('h2').textContent=title
  content.replaceChildren()
  if(!sheet.open)sheet.showModal()
}
function lock(on) {
  busy=on
  if(on)clearDetail(true)
  $('controls').inert=on
  $('viewport').inert=on
  for(const id of ['library','options','import','export','compare','details'])$(id).disabled=on
  $('undo').disabled=on||!past.length
  $('redo').disabled=on||!future.length
}
function engine() {
  const worker=new Worker(new URL('worker.js',import.meta.url),{type:'module'})
  const jobs=new Map()
  let count=0
  worker.onmessage=({data:{id,result,error,code,progress}})=>{
    const task=jobs.get(id)
    if(!task)return
    if(progress!=null){task.progress?.(progress);return}
    jobs.delete(id)
    if(error)task.reject(Object.assign(new Error(error),{code}))
    else task.resolve(result)
  }
  function stop(reason=new Error('已取消')) {
    worker.terminate()
    for(const task of jobs.values())task.reject(reason)
    jobs.clear()
  }
  worker.onerror=()=>{stop(new Error('顯影引擎中斷，請確認記憶體與瀏覽器版本'));if(previewer===client)previewer=null}
  const client={
    stop,
    run:(args,progress)=>new Promise((resolve,reject)=>{
      const id=++count
      jobs.set(id,{resolve,reject,progress})
      try {worker.postMessage({...args,id})}
      catch(e) {
        jobs.delete(id)
        const unreadable=args.file&&['DataCloneError','NotReadableError','NotFoundError'].includes(e.name)
        reject(unreadable?readFailure():e)
      }
    })
  }
  return client
}
async function runExport(args,progress,signal) {
  clearDetail(true)
  if(!rendering&&!busy){previewer?.stop();previewer=null}
  const client=engine()
  const stop=()=>client.stop()
  signal.addEventListener('abort',stop,{once:true})
  try {return await client.run({...args,type:'export'},progress)}
  finally{signal.removeEventListener('abort',stop);stop()}
}

const photos=new Map(), transient=new Map()
let current, file, previewer, presets=[], copy, options={}, past=[], future=[], pendingEdit
let drawingEpoch=0
const newLayers=new WeakMap(), strokes=new Set()
let generation=0, needed=false, rendering=false, comparing=false, loadNumber=0
const framing=['turns','angle','left','right','top','bottom','vertical','horizontal','aspect','scale','shift_x','shift_y','flip_x','flip_y','constrain','guides']
const optical=['distortion','optics','ca_red','ca_blue','defringe','shading']
const keep=(r,keys)=>Object.fromEntries(Object.entries(r).filter(([k])=>keys.includes(k)))
const tone=r=>Object.fromEntries(Object.entries(r).filter(([k])=>![...framing,'masks'].includes(k)))
const original=async id=>{
  if(id===current?.id&&file)return file
  if(id==='demo') {
    const result=await fetch('./assets/riviera.webp')
    if(!result.ok)throw new Error('示範照片載入失敗')
    return new File([await result.blob()],'Riviera.webp',{type:'image/webp'})
  }
  const stored=transient.get(id)||await db.read('originals',id)
  if(!stored)throw new Error('找不到原檔，請重新匯入')
  return stored
}
const exporter=setupExport({original,notify,runExport})
const canvas=attachCanvas({stroke,compare,viewChanged:scheduleDetail,finish:()=>controls.finishTool()})
const controls=createControls($('controls'),{change,action,
  compareBase:()=>compare(comparing!=='base','base'),
  aspect:()=>current?.info?.fullWidth/current?.info?.fullHeight,
  isRaw:()=>!!current?.info?.raw, rawInfo:()=>current?.info})
function persist(p=current) {
  if(p && writable && !transient.has(p.id))db.save('photos',p.id,p).catch(storageError)
}
function setting(key,value) {
  if(writable)db.save('settings',key,value).catch(storageError)
}
function run(args) {
  return (previewer??=engine()).run({key:current.id,name:current.name,file,recipe:current.recipe,...args})
}
function compare(on,mode='original') {
  if(!current)return
  comparing=on&&mode
  $('compare').setAttribute('aria-pressed',comparing==='original')
  controls.comparingBase(comparing==='base')
  $('previewLabel').hidden=!on
  $('previewLabel').textContent=comparing==='base'?'基礎調色 · 已暫停底片與沖印':'調整前'
  requestPreview()
}
function previewRecipe(){
  const r=current.recipe
  if(!comparing)return r
  return comparing==='base'?{...r,look:0,film_print:0}:{...current.defaults,...keep(r,[...framing,...optical])}
}

// RAW uses the preview worker's unpacked mosaic. Other formats have a
// short-lived worker so the full bitmap can be freed at fit or export.
let detailWorker, detailTimer, detailRevision=0, detailRunning=false, detailPending=false
let detailFrame, detailView, detailEdit, coverage
function clearDetail(release=false) {
  ++detailRevision
  detailFrame=detailView=detailEdit=coverage=undefined
  clearTimeout(detailTimer)
  detailPending=false
  const detail=$('detailImage')
  detail.hidden=true
  $('viewport').removeAttribute('aria-busy')
  if(release) {
    detailWorker?.stop();detailWorker=null
    detail.width=detail.height=1
  }
}
function scheduleDetail(edit=false){
  if(!current||busy||$('exportDialog').open)return clearDetail()
  const region=canvas.visibleRegion()
  const {fullWidth:w,fullHeight:h}=current.info
  if(!region||Math.max(w,h)<=1440)return clearDetail(true)
  // The old pixels move with the photo during a pan. Only a change in
  // content or geometry invalidates their position in the frame.
  const frame=JSON.stringify([current.id,comparing,keep(current.recipe,[...framing,...optical])])
  if(frame!==detailFrame) {
    clearDetail()
    if(edit===true)return // wait for the new preview geometry
    detailFrame=frame
  }
  const view=JSON.stringify(region)
  if(view===detailView && detailEdit===generation)return
  if(view!==detailView) {
    ++detailRevision
    detailPending=false
    clearTimeout(detailTimer)
    detailView=view
  }
  detailEdit=generation
  if(coverage?.edit===generation && region.left>=coverage.left && region.top>=coverage.top &&
     region.right<=coverage.right && region.bottom<=coverage.bottom) {
    $('viewport').removeAttribute('aria-busy')
    return
  }
  $('viewport').setAttribute('aria-busy','true')
  clearTimeout(detailTimer)
  if(edit===true)renderDetail()
  else detailTimer=setTimeout(renderDetail,region.atNative?45:130)
}

// Work from the centre out. Returning between strips lets a gesture
// interrupt an expensive crop before it can stall the next touch.
async function sensorDetail(region,revision,recipe) {
  const {nativeWidth:columns,nativeHeight:rows}=region
  const x=Math.floor(columns*region.left), y=Math.floor(rows*region.top)
  const width=Math.ceil(columns*region.right)-x, height=Math.ceil(rows*region.bottom)-y
  const step=Math.max(1,Math.floor(320000/width))
  const slices=[]
  for(let i=0;i<height;i+=step)slices.push({x,y:y+i,width,height:Math.min(step,height-i)})
  const distance=b=>Math.abs(b.y+b.height/2-y-height/2)
  slices.sort((a,b)=>distance(a)-distance(b))
  const pixels=slices.length>1?new Uint8ClampedArray(width*height*4):null
  for(const box of slices) {
    const strip=await run({type:'detail',edge:0,recipe,box})
    if(revision!==detailRevision)return
    if(!pixels)return strip
    if($('detailImage').hidden)canvas.paintDetail(strip)
    pixels.set(strip.pixels,(strip.y-y)*width*4)
  }
  return {pixels,x,y,width,height,columns,rows}
}
async function renderDetail() {
  if(detailRunning){detailPending=true;return}
  const revision=detailRevision, edit=generation, region=canvas.visibleRegion()
  if(!region||!current||busy||$('exportDialog').open)return clearDetail()
  detailRunning=true
  try {
    const dx=region.right-region.left,dy=region.bottom-region.top
    const visible=region.nativeWidth*region.nativeHeight*dx*dy
    const edge=!region.atNative && visible>8e6?3072:0
    // Reserve a narrow border for panning without allocating an entire image.
    const pad=edge?0:Math.max(0,Math.min(.13,(Math.sqrt(10e6/visible)-1)/2))
    const area={...region,left:Math.max(0,region.left-pad*dx),right:Math.min(1,region.right+pad*dx),
                top:Math.max(0,region.top-pad*dy),bottom:Math.min(1,region.bottom+pad*dy)}
    const recipe=previewRecipe()
    const job={type:'detail',key:current.id,file,name:current.name,recipe,region:area,edge}
    const result=current.info.raw
      ? edge?await run(job):await sensorDetail(area,revision,recipe)
      : await (detailWorker??=engine()).run(job)
    if(revision===detailRevision) {
      canvas.paintDetail(result)
      coverage=edge?null:{...area,edit}
    }
  } catch(e) {
    if(revision===detailRevision) {
      clearDetail(true)
      notify('無法載入放大細節，已保留預覽。'+e.message,5000)
    }
  } finally {
    if(revision===detailRevision&&!detailPending)$('viewport').removeAttribute('aria-busy')
    detailRunning=false
    if(detailPending){detailPending=false;renderDetail()}
  }
}
$('exportDialog').addEventListener('close',scheduleDetail)
function requestPreview(){
  generation++
  scheduleDetail(true)
  needed=true
  if(!rendering)renderLatest()
}
async function renderLatest(){
  rendering=true
  while(needed) {
    needed=false
    const revision=generation
    const recipe=previewRecipe()
    try {
      const result=await run({type:'preview',recipe})
      if(revision===generation || (needed && result.info.key===current.id && !busy))canvas.paint(result)
    } catch(e){if(revision===generation)error(e)}
  }
  rendering=false
  scheduleDetail()
}
function change(patch,commit=true,replace=false) {
  if(!current||busy)return
  if(replace || patch.masks?.length < (current.recipe.masks?.length||0))drawingEpoch++
  if(!pendingEdit)pendingEdit=current.recipe
  current.recipe=replace?patch:{...current.recipe,...patch}
  if(commit){
    if(JSON.stringify(current.recipe)!==JSON.stringify(pendingEdit)) {
      past.push(pendingEdit)
      if(past.length>64)past.shift()
      future=[]
      persist()
    }
    pendingEdit=null
  }
  controls.update(current.recipe)
  lock(false)
  compare(false)
}
function undo(from,to) {
  if(!from.length||busy)return
  if($('status').textContent.includes('自動'))notify('')
  pendingEdit=null
  drawingEpoch++
  to.push(current.recipe)
  current.recipe=from.pop()
  controls.update(current.recipe)
  compare(false)
  persist()
  lock(false)
}
async function action(name,params={}) {
  if(name==='tool'){canvas.tool(params);if(comparing)compare(false);return}
  if(!current||busy)return
  const base=current.recipe
  try {
    const patch=await run({type:'adjust',action:name,...params})
    if(current.recipe!==base||busy)return
    if(name==='auto'&&!Object.keys(patch).length)return notify('目前已是這組自動設定',1400)
    if(name==='natural'&&!Object.keys(patch).length)return notify('自然增強沒有額外調整',1400)
    change(patch)
    if(name==='auto') {
      const ev=current.recipe.exposure||0
      notify('自動調整完成　曝光度 '+(ev>0?'+':'')+ev.toFixed(2)+' EV',1400)
    }
  } catch(e){error(e)}
}
function stroke(t,path){
  const job=applyStroke(t,path)
  strokes.add(job)
  job.finally(()=>strokes.delete(job))
}
async function applyStroke(t,path) {
  if(!current||busy)return
  const epoch=drawingEpoch,r=current.recipe, [u,v]=path[0], [a,b]=path.at(-1)
  if(t.name==='sample'){controls.resetTool();return action('sample',{x:u,y:v})}
  if(t.name==='crop') {
    if(Math.abs(u-a)<.015||Math.abs(v-b)<.015)return
    const l=r.left??0,top=r.top??0,w=(r.right??1)-l,h=(r.bottom??1)-top
    canvas.reset()
    return change({left:l+w*Math.min(u,a),top:top+h*Math.min(v,b),right:l+w*Math.max(u,a),bottom:top+h*Math.max(v,b)})
  }
  try {
    if(t.name==='target'){
      const weights=await run({type:'weights',x:u,y:v})
      if(epoch!==drawingEpoch||busy||current.recipe!==r)return
      const peak=Math.max(...weights)
      if(!peak)return notify('此處接近灰色，請選擇有顏色的區域。',2200)
      controls.setBand(weights.indexOf(peak))
      const dx=(a-u)*$('frame').clientWidth,dy=(v-b)*$('frame').clientHeight
      const delta=(Math.abs(dx)>Math.abs(dy)?dx:dy)/1.5
      const patch={}
      weights.forEach((weight,i)=>{
        if(!weight)return
        const key='hsl.'+i+'.'+t.key, before=r[key]||0
        const value=Math.round(Math.max(-100,Math.min(100,before+delta*weight/peak)))
        if(value!==before)patch[key]=value
      })
      if(Object.keys(patch).length)change(patch)
      return
    }
    const {points,color}=await run({type:'map',path,sample:t.name==='mask'&&t.kind>=5})
    // The worker returns paths in input order. Merge with all earlier strokes
    // and slider edits, but never resurrect a layer after undo or a photo switch.
    if(epoch!==drawingEpoch||busy)return
    const latest=current.recipe
    const [x,y]=points[0],[bx,by]=points.at(-1)
    if(t.name==='guide'){
      if(latest.guides?.length>=4)return notify('最多可加入四條參考線')
      if(x!==bx||y!==by)change({guides:[...latest.guides||[],[[x,y],[bx,by]]]})
      return
    }
    const {kind,radius,feather,flow}=t
    const index=newLayers.get(t)??t.index
    const part=newLayers.has(t)?'add':t.part
    const masks=[...latest.masks||[]], target=masks[index]
    if(part==='source'&&target)masks[index]={...target,sx:bx,sy:by}
    else {
      if((kind===0&&x===bx&&y===by)||(kind===1&&(x===bx||y===by)))return notify('請拖曳較大的範圍')
      const m={kind,x,y,bx,by,radius,feather,flow,sx:x+(x>.5?-.15:.15),sy:y}
      if(kind>=2&&kind<=4)m.path=points
      color?.forEach((c,i)=>m['sample.'+i]=c)
      if(target&&part!=='new'&&![3,4].includes(kind)){
        if(target.parts?.length>=128)return notify('這個圖層已達 128 個元件')
        masks[index]={...target,parts:[...target.parts||[],{...m,subtract:+(part==='subtract')}]}
      } else {
        if(masks.length>=32)return notify('已達 32 個圖層')
        if(![3,4].includes(kind))newLayers.set(t,masks.length)
        masks.push(m)
      }
    }
    change({masks})
    if(!target&&![3,4].includes(kind))notify('已選取範圍，向下捲動調整圖層光線與顏色',2000)
  }catch(e){error(e)}
}
function thumbnail({pixels,width,height}){
  const raw=document.createElement('canvas')
  raw.width=width;raw.height=height
  raw.getContext('2d').putImageData(new ImageData(pixels,width,height),0,0)
  const tile=document.createElement('canvas'),s=Math.min(1,280/Math.max(width,height))
  tile.width=Math.max(1,Math.round(width*s));tile.height=Math.max(1,Math.round(height*s))
  tile.getContext('2d').drawImage(raw,0,0,tile.width,tile.height)
  const url=tile.toDataURL('image/jpeg',.83)
  raw.width=tile.width=1
  return url
}
function display(p,f,result){
  drawingEpoch++
  current=p;file=f
  p.info=result.info
  p.thumb??=thumbnail(result)
  past=[];future=[];pendingEdit=null;comparing=false
  $('compare').setAttribute('aria-pressed',false)
  $('previewLabel').hidden=true
  $('filename').textContent=p.title||p.name
  const {fullWidth:w,fullHeight:h,raw,iso}=p.info
  const type=raw?'RAW':p.info.format||'影像'
  $('sourceType').textContent=type
  $('sourceType').classList.toggle('raw',!!raw)
  $('dimensions').textContent=[type,p.info.inputSpace,w+' × '+h,iso?'ISO '+iso:''].filter(Boolean).join('　·　')
  canvas.paint(result);canvas.reset()
  controls.open('light');controls.update(p.recipe)
  if(!transient.has(p.id))setting('recent',p.id)
}
const record=(id,name)=>({id,name,recipe:{},versions:[],rating:0,flag:0,album:'',keywords:'',created:Date.now()})
async function openPhoto(p) {
  const n=++loadNumber
  lock(true);generation++;needed=false
  notify('正在讀取 '+p.name+'…',0)
  try {
    const f=await original(p.id)
    const result=await runFor(p,f)
    if(n!==loadNumber)return
    display(p,f,result)
    notify('')
  } catch(e){error(e)}
  finally{if(n===loadNumber)lock(false)}
}
function runFor(p,f) {
  return (previewer??=engine()).run({type:'preview',key:p.id,name:p.name,file:f,recipe:p.recipe,initial:!p.info})
}
// Open synchronously from the tap. An accept filter can grey out RAW files
// when an iPad file provider returns an unknown type.
function pickFiles() {
  sheet.close()
  $('files').click()
}
// Some temporary file-provider handles are readable only on the page. Retry
// I/O once, in chunks, and store the readable copy. Never retry invalid RAW.
async function readLocalCopy(f,reason) {
  if(reason.code!=='READ_FAILED'||!f.size||f.size>rawLimit)throw reason
  const parts=[],step=4*1024*1024
  try {
    for(let i=0;i<f.size;i+=step){
      const bytes=await readBytes(f,i,Math.min(f.size,i+step))
      parts.push(new Blob([bytes]))
    }
    return new File(parts,f.name,{type:f.type,lastModified:f.lastModified})
  }catch{throw reason}
}
async function importFiles(files) {
  if(!files.length||busy)return
  sheet.close()
  const n=++loadNumber
  lock(true);generation++;needed=false
  navigator.storage?.persist?.().catch(()=>{})
  let ok=0,temporary=false
  const importReport=[]
  for(const [i,input] of files.entries()){
    let f=input
    if(n!==loadNumber)return
    const p=record(crypto.randomUUID(),f.name||'未命名相片')
    notify('開啟 '+(i+1)+' / '+files.length+'　'+p.name,0)
    try {
      let result
      try {result=await runFor(p,f)}
      catch(e){f=await readLocalCopy(f,e);result=await runFor(p,f)}
      if(n!==loadNumber)return
      if(result.info.raw){
        p.defaults=result.defaults
        const camera=options.cameras?.[result.info.model]
        p.recipe=camera?{...p.defaults,raw_standard:0,...camera}:{...p.defaults}
        if(camera)result=await runFor(p,f)
      }
      if(result.info.warning)importReport.push(p.name+' · '+result.info.warning)
      p.info=result.info
      p.thumb=thumbnail(result)
      try {
        if(!writable)throw new Error()
        await db.addPhoto(p,f)
      } catch {
        temporary=true
        transient.set(p.id,f)
      }
      photos.set(p.id,p)
      display(p,f,result)
      ok++
    }catch(e){importReport.push(p.name+' · '+(e.message||'無法讀取檔案'))}
  }
  if(n!==loadNumber)return
  lock(false)
  if(!ok) {
    notify('')
    modal('無法匯入相片','importSheet')
    for(const line of importReport)elem('small',line)
    elem('p','若要顯影 RAW，請從「檔案」選擇已下載的 .ARW、.DNG 等原始檔。')
    button('重新選取',pickFiles,content,'primary')
  } else if(temporary)storageError()
  else if(importReport.length)notify('匯入 '+ok+' / '+files.length+'　'+importReport[0],9000)
  else notify('')
}
$('import').onclick=pickFiles
$('files').onchange=async e=>{
  const picker=e.target
  try {await importFiles([...picker.files])}
  finally {picker.value=''}
}
$('undo').onclick=()=>undo(past,future)
$('redo').onclick=()=>undo(future,past)
$('compare').onclick=()=>compare(comparing!=='original')
$('export').onclick=async()=>{await Promise.all([...strokes]);if(current&&!busy)exporter([current])}
const view=$('viewport')
view.ondragover=e=>{e.preventDefault();view.classList.add('dragging')}
view.ondragleave=()=>view.classList.remove('dragging')
view.ondrop=e=>{e.preventDefault();view.classList.remove('dragging');if(!busy)importFiles([...e.dataTransfer.files])}
function theme(name){
  document.documentElement.dataset.theme=name
  document.querySelector('meta[name="theme-color"]').content=name==='dark'?'#171719':'#e7e5e2'
}
function showUpdateResult(){
  let info
  try{
    info=JSON.parse(sessionStorage.getItem('darkroom-update'))
    sessionStorage.removeItem('darkroom-update')
  }catch{return}
  if(!info)return
  if(info.version!==release)return notify('目前分頁仍在使用 '+release+' 版，請重新檢查更新。',9000)
  if(!info.otherEditors)return notify('已開啟 '+release+' 版，請在此分頁編輯。',6500)
  const notice=$('updateNotice')
  notice.querySelector('span').textContent='已開啟 '+release+' 版。請先匯出其他暗房分頁中未儲存的作品，再關閉那些分頁，避免舊設定覆寫調整。'
  notice.hidden=false
  notice.querySelector('button').onclick=()=>notice.hidden=true
}
function offerUpdate(){
  if(transient.size||!writable)elem('p','請先匯出未儲存的相片，再關閉所有暗房視窗並重新開啟。')
  else button('更新並重新開啟',()=>location.assign('./update.html'),content,'primary')
}
function watchUpdates(r){
  const sw=navigator.serviceWorker
  let controller=sw.controller
  function available(){
    $('options').classList.add('has-update')
    $('options').title='有新版本 · 編輯與設定'
  }
  sw.addEventListener('controllerchange',()=>{
    if(controller)available()
    controller=sw.controller
  })
  function check(){
    const next=r.installing
    if(r.waiting)available()
    if(next&&r.active)next.addEventListener('statechange',()=>{
      if(next.state==='installed')available()
    })
  }
  r.addEventListener('updatefound',check)
  check()
}
async function start(){
  $('install').hidden=!!navigator.standalone||matchMedia('(display-mode: standalone)').matches
  $('install').onclick=showHelp
  lock(true)
  if(!isSecureContext){notify('需要 HTTPS 或本機 localhost 才能安裝與離線使用。',0);return}
  if('serviceWorker' in navigator) {
    navigator.serviceWorker.register('./sw.js',{updateViaCache:'none'})
      .then(()=>navigator.serviceWorker.ready)
      .then(r=>{offline=true;document.body.dataset.offline='ready';if($('offlineStatus'))$('offlineStatus').textContent='離線就緒';$('options').title='離線就緒 · 編輯與設定';watchUpdates(r)})
      .catch(()=>notify('離線檔案尚未下載完成，請檢查網路或儲存空間。',6000))
  }
  const demo=record('demo','蔚藍海岸 · 示範照.webp')
  photos.set('demo',demo)
  let recent
  try {
    await db.connect()
    const [list,config,last,stored]=await Promise.all([db.read('photos'),db.read('settings','options'),db.read('settings','recent'),db.read('settings','presets')])
    for(const p of list)photos.set(p.id,p)
    options=config||{};recent=last;presets=stored||[]
    writable=true
  }catch{storageError()}
  theme(options.theme||'dark')
  if(!loadNumber)await openPhoto(photos.get(recent)||photos.get('demo'))
  if(!current&&!busy&&recent&&recent!=='demo'){
    await openPhoto(photos.get('demo'))
    notify('無法還原上一張相片。已保留圖庫記錄，請選取其他相片。',6000)
  }
  if(!writable)storageError()
  else if(current&&(!recent||current.id===recent))showUpdateResult()
}
start().catch(error)

function field(label,value,save,placeholder='') {
  const container=elem('label',label)
  const input=elem('input','',container)
  input.value=value||''
  input.maxLength=100
  input.placeholder=placeholder
  input.onchange=()=>save(input.value.trim())
  return input
}
function select(label,choices,value,onchange){
  const container=elem('label',label)
  const input=elem('select','',container)
  for(const [v,name] of choices)input.add(new Option(name,v))
  input.value=String(value)
  input.onchange=()=>onchange(input.value)
  return input
}
function details(){
  const p=current
  if(!p)return
  modal('相片資訊')
  const {make,model,lens,iso,shutter,focal,aperture,fullWidth,fullHeight}=p.info
  elem('strong',p.name)
  elem('span',p.info.raw?'RAW 原檔 · 感光資料顯影':(p.info.format||'一般相片')+' · 一般影像')
  if(p.info.inputSpace)elem('p','輸入色域為 '+p.info.inputSpace+'。預覽使用 sRGB，匯出時選擇相同色域可保留原本的廣色域。')
  elem('p',[fullWidth+' × '+fullHeight,(file.size/1048576).toFixed(2)+' MiB',
    make,model,lens,iso&&'ISO '+iso,shutter&&(shutter<1?'1/'+Math.round(1/shutter):shutter)+' s',
    focal&&focal+' mm',aperture&&'ƒ/'+aperture].filter(Boolean).join(' · '))
  if(transient.has(p.id))elem('p','儲存空間不足，這張相片只保留在本次工作階段。')
  field('標題',p.title,v=>{p.title=v;$('filename').textContent=v||p.name;persist()},p.name)
  field('相簿',p.album,v=>{p.album=v;persist()},'輸入或建立相簿')
  field('關鍵字',p.keywords,v=>{p.keywords=v;persist()})
  select('評等',Array.from({length:6},(_,i)=>[i,'★'.repeat(i)||'未評等']),p.rating,v=>{p.rating=+v;persist()})
  select('旗標',[[0,'無旗標'],[1,'留用'],[-1,'排除']],p.flag,v=>{p.flag=+v;persist()})
  button('版本記錄',()=>versions(false))
  if(p.id==='demo')elem('p','這張示範照由 AI 生成，可自由試用修圖功能。')
  else button('從圖庫移除',()=>{
    modal('移除這張相片？')
    elem('p','會刪除「'+p.name+'」在這個圖庫中的複本、所有調整及版本。裝置上另外保存的原始檔不受影響。')
    button('取消',details)
    button('移除相片與版本',async()=>{
      try{
        if(!transient.has(p.id))await db.removePhoto(p.id)
        photos.delete(p.id);transient.delete(p.id)
        sheet.close();await openPhoto(photos.get('demo'))
      }catch{elem('p','無法移除，請檢查裝置空間再試。')}
    },content,'danger')
  },content,'danger')
}
function versions(global){
  const p=current,list=global?presets:p.versions
  const save=()=>global?setting('presets',presets):persist()
  modal(global?'我的預設集':'版本記錄')
  elem('p',global?'保留調色、描述檔、曲線與細節。套用時保留目標相片的構圖和局部修圖。':'在本機保留這張相片的編輯版本。套用後仍可復原。')
  const suggested=(global?'預設集 ':'版本 ')+(list.length+1)
  const input=field('名稱','',()=>{},suggested)
  button(global?'新增預設集':'儲存目前版本',()=>{
    list.unshift({name:input.value.trim()||suggested,recipe:global?tone(p.recipe):p.recipe})
    save();versions(global)
  },content,'primary')
  for(const [i,v] of list.entries()){
    const row=elem('div')
    row.className='item'
    button(v.name,()=>{
      sheet.close()
      change(global?{...v.recipe,...keep(p.recipe,[...framing,'masks'])}:v.recipe,true,true)
    },row)
    button('刪除',()=>{
      modal('刪除「'+v.name+'」？')
      button('取消',()=>versions(global))
      button('確認刪除',()=>{list.splice(i,1);save();versions(global)},content,'danger')
    },row,'danger')
  }
}
function showOptions(){
  modal('編輯與設定')
  if($('options').classList.contains('has-update'))offerUpdate()
  const row=elem('div');row.className='row'
  button('儲存版本',()=>versions(false),row)
  button('我的預設集',()=>versions(true),row)
  const clipboard=elem('div');clipboard.className='row'
  button('複製設定',()=>{
    copy=current.recipe;sheet.close();notify('已複製，可到圖庫選取多張套用')
  },clipboard)
  button('貼上設定',()=>{sheet.close();change(copy,true,true)},clipboard).disabled=!copy
  button('重設所有調整',()=>{sheet.close();change(current.defaults||{},true,true)})
  if(current.info?.raw&&current.info.model) {
    const model=current.info.model
    button('將顯色、描述檔與沖印設為 '+model+' 預設',()=>{
      options.cameras??={}
      options.cameras[model]=keep(current.recipe,['raw_standard','camera_match','look','look_amount','film_print','film_stock','film_paper','film_ev','paper_ev','film_grain','film_halo'])
      setting('options',options);sheet.close();notify('已套用至之後匯入的 '+model+' RAW')
    })
    if(options.cameras?.[model])button('清除這台相機的預設',()=>{
      delete options.cameras[model];setting('options',options);showOptions()
    })
  }
  select('外觀',[['dark','石墨深色'],['light','霧面淺色']],options.theme||'dark',v=>{
    theme(v);options.theme=v;setting('options',options);requestPreview()
  })
  button('安裝與離線使用',showHelp)
  elem('small','Digital Darkroom　'+release+'　·　'+(offline?'離線就緒':'尚未確認離線快取'))
}
function showHelp(){
  modal('安裝與離線使用')
  elem('strong',offline?'離線就緒':'尚未確認離線快取').id='offlineStatus'
  elem('p','在 iPad 的 Safari 點「分享」→「檢視更多內容」→「加入主畫面」。若有「打開為網頁 App」，請開啟後點「加入」。')
  elem('p','從主畫面連網開啟一次，等這裡顯示「離線就緒」再匯入到主畫面版。Safari 分頁與主畫面版的圖庫可能分開。')
  elem('p','點「匯入」直接從系統選取照片或檔案。匯入 RAW 建議從「檔案」選原檔。左下角會標出實際收到的格式，例如 RAW 或 JPEG。')
  elem('p','向下捲動工具面板可調整更多參數。按住相片比較，雙指縮放或平移。點兩下在符合畫面與 100% 原圖之間切換。')
  elem('p','相片與編輯記錄保存在本機。清除網站資料、移除 App 或裝置儲存空間不足可能使圖庫消失，請另存原檔並定期匯出。')
  button('重新檢查',async()=>{
    try {
      const r=await navigator.serviceWorker.getRegistration()
      if(!r)throw new Error()
      await r.update()
      if(r.waiting||r.installing||$('options').classList.contains('has-update'))offerUpdate()
      else elem('p','已完成檢查。')
    }
    catch{elem('p','目前無法連線。已下載的版本仍可繼續使用。')}
  })
  for(const [s,href] of [['LibRaw 與 JPEG 授權','./licenses.txt'],['Allura 字體授權','./assets/Allura-OFL.txt']]){
    const a=elem('a',s);a.href=href;a.target='_blank';a.rel='noopener'
  }
}
function library(){
  modal('本機圖庫','library')
  const selected=new Set()
  const list=Array.from(photos.values()).reverse()
  const search=elem('input')
  search.type='search';search.placeholder='搜尋檔名、關鍵字、相機或相簿';search.setAttribute('aria-label',search.placeholder)
  const albums=Array.from(new Set(list.map(p=>p.album).filter(Boolean)))
  const album=select('相簿',[['','所有相片'],...albums.map(a=>[a,a])],'',draw)
  const rating=select('篩選',[['all','全部'],['pick','留用'],['reject','排除'],...[1,2,3,4,5].map(v=>[v,'★'.repeat(v)+' 以上'])],'all',draw)
  const row=elem('div');row.className='row'
  const paste=button('貼上調色',()=>{
    if(!copy)return
    for(const p of chosen()){
      p.versions.unshift({name:'貼上前',recipe:p.recipe})
      const next={...tone(copy),...keep(p.recipe,[...framing,'masks'])}
      if(p===current)change(next,true,true)
      else p.recipe=next
      persist(p)
    }
    sheet.close();notify('已套用至 '+selected.size+' 張，並儲存貼上前版本')
  },row)
  const batch=button('匯出所選',()=>{sheet.close();exporter(chosen())},row,'primary')
  const tiles=elem('div');tiles.className='tiles'
  const chosen=()=>list.filter(p=>selected.has(p.id))
  function update(){
    paste.disabled=!copy||!selected.size;batch.disabled=!selected.size
    batch.textContent=selected.size?'匯出 '+selected.size+' 張':'匯出所選'
  }
  function draw(){
    tiles.replaceChildren()
    const q=search.value.trim().toLowerCase()
    for(const p of list){
      if(album.value&&album.value!==p.album)continue
      if(rating.value==='pick'?p.flag!==1:rating.value==='reject'?p.flag!==-1:p.rating<+rating.value)continue
      if(![p.name,p.title,p.keywords,p.album,p.info?.model,p.info?.lens].join(' ').toLowerCase().includes(q))continue
      const card=elem('div','',tiles);card.className='card'
      const item=button('',()=>{sheet.close();openPhoto(p)},card,'tile'+(p===current?' current':''))
      const img=elem('img','',item);img.alt='';img.src=p.thumb||'./assets/riviera.webp'
      elem('span',p.title||p.name,item)
      if(p.rating||p.flag)elem('span','★'.repeat(p.rating)+(p.flag===1?' 留用':p.flag===-1?' 排除':''),item)
      const label=elem('label','',card)
      const box=elem('input','',label);box.type='checkbox';box.className='select';box.checked=selected.has(p.id)
      box.setAttribute('aria-label','選取 '+p.name)
      box.onchange=()=>{if(box.checked)selected.add(p.id);else selected.delete(p.id);update()}
    }
    if(!tiles.childElementCount)elem('p','找不到符合的相片',tiles)
    update()
  }
  search.oninput=draw;draw()
  elem('p','點縮圖開啟，勾選左上角可批次匯出或貼上調色。縮圖顯示匯入時的相片。')
}
$('library').onclick=library
$('details').onclick=details
$('options').onclick=showOptions
