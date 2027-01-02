// Reserve names for the entire selection, including later batches. Default
// iPad and Windows filesystems may treat case and Unicode variants as equal.
function outputNames(records,format) {
  const reserved=new Set()
  const sequence=new Map()
  return records.map(({name})=>{
    const clean=name.normalize('NFC').replace(/[\\/:*?"<>|\x00-\x1f]/g,'_').replace(/[. ]+$/,'') || 'Photo'
    const dot=clean.lastIndexOf('.')
    let stem=dot>0 ? clean.slice(0,dot) : clean
    let ext=dot>0 ? clean.slice(dot) : ''
    if (format!=='original') {
      stem+='-Darkroom'
      ext=format==='jpeg'?'.jpg':'.tif'
    }
    if (/^(con|prn|aux|nul|com[1-9¹²³]|lpt[1-9¹²³]) *(\.|$)/i.test(stem)) stem='_'+stem
    const key=(stem+ext).toLowerCase()
    let i=sequence.get(key)||1, fileName
    do {
      fileName=stem+(i===1?'':' ('+i+')')+ext
      i++
    } while (reserved.has(fileName.toLowerCase()))
    reserved.add(fileName.toLowerCase())
    sequence.set(key,i)
    return fileName
  })
}

// Each finished file requires a user gesture to download or share on iPad.
// Do not queue automatic downloads or keep every full-size blob in memory.
export function setupExport({original,notify,runExport}) {
  const get = id=>document.getElementById(id)
  const dialog=get('exportDialog'), format=get('format'), space=get('space'), quality=get('quality')
  const save=get('saveExport'), note=get('exportNote'), state=get('exportState')
  const download=get('download'), share=get('share'), row=download.parentElement
  const results=document.createElement('div')
  row.before(results)
  const fields=[format,space,quality]
  let records=[], names=[], next=0, job=null
  const urls=[]

  function clearResults() {
    for (const url of urls) URL.revokeObjectURL(url)
    urls.length=0
    results.after(row)
    results.replaceChildren()
    row.hidden=download.hidden=share.hidden=true
    download.removeAttribute('href')
    share.onclick=null
    state.textContent=''
  }
  function configure() {
    clearResults()
    next=0
    names=outputNames(records,format.value)
    const raw=format.value==='original'
    space.parentElement.hidden=raw
    quality.parentElement.hidden=format.value!=='jpeg'
    note.textContent=raw ? '保留原檔和所有中繼資料，包含原有的位置資訊。不套用調整。' :
      (format.value==='tiff32' ? '以線性 RGB 輸出浮點 TIFF，檔案較大。' : '')+
      '依原圖及裁切範圍輸出，不含 GPS。全程在裝置上處理。'
    if (records.length>1) note.textContent+=' 請逐張儲存後，再產生下一批。'
    save.classList.add('primary')
    save.textContent=raw?'準備原始檔複本':'產生全尺寸相片'
  }
  function present(blob,name,width,height) {
    const url=URL.createObjectURL(blob)
    const first=urls.length===0
    urls.push(url)
    const line=first ? row : row.cloneNode(true)
    const link=line.querySelector('a'), button=line.querySelector('button')
    if (!first) { link.removeAttribute('id'); button.removeAttribute('id') }
    const label=document.createElement('small')
    const size=width && height ? width+' × '+height+' · ' : ''
    const amount=blob.size<1048576 ? Math.ceil(blob.size/1024)+' KiB' : (blob.size/1048576).toFixed(2)+' MiB'
    label.textContent=name+' · '+size+amount
    label.style.display='block'
    if (!first) label.style.marginTop='12px'
    results.append(label,line)
    line.hidden=link.hidden=false
    link.href=url
    link.download=name
    link.setAttribute('aria-label','下載相片 '+name)
    button.hidden=true
    if (navigator.share && navigator.canShare) {
      const file=new File([blob],name,{type:blob.type})
      if (navigator.canShare({files:[file]})) {
        button.hidden=false
        button.setAttribute('aria-label','分享或儲存 '+name)
        button.onclick=async()=>{
          try { await navigator.share({files:[file]}) }
          catch (e) {
            if (e.name!=='AbortError' && link.href===url && dialog.open)
              state.textContent='系統無法分享這個格式，請點「下載相片」。'
          }
        }
      }
    }
  }
  function cancel() {
    job?.abort()
    job=null
    for (const field of fields) field.disabled=false
    save.textContent=next>0 && next<records.length?'繼續產生剩餘相片':'重新產生'
  }
  save.onclick=async()=>{
    if (job) {
      cancel()
      state.textContent='已取消。先前完成的相片仍可儲存。'
      return
    }
    if (next===records.length) next=0
    clearResults()
    for (const field of fields) field.disabled=true
    job=new AbortController()
    const {signal}=job
    save.textContent='取消匯出'
    let total=0, errors=0
    const options={format:format.value,space:+space.value,quality:+quality.value}
    const limit=options.format.startsWith('tiff') ? 1 : 4
    for (let n=0;next<records.length && n<limit && total<32*1024*1024;n++,next++) {
      const {id,name,recipe}=records[next]
      const prefix=(next+1)+' / '+records.length+' · '+name
      state.textContent=prefix+' · 準備中…'
      const progress=value=>{
        if (!signal.aborted) state.textContent=prefix+' · '+value+'%'
      }
      try {
        const file=await original(id)
        if (signal.aborted) return
        if (!file) throw new Error('找不到本機原始檔')
        const copy=options.format==='original'
        const out=copy ? {blob:file} :
          await runExport({file,key:id,name,recipe,...options},progress,signal)
        if (signal.aborted) return
        present(out.blob,names[next],out.width,out.height)
        total+=out.blob.size
      } catch (e) {
        if (signal.aborted) return
        const p=document.createElement('p')
        p.textContent=name+' · '+(e.message||'匯出失敗，請釋放記憶體再試')
        results.append(p)
        errors++
      }
    }
    job=null
    for (const field of fields) field.disabled=false
    const more=next<records.length
    save.classList.toggle('primary',urls.length===0)
    save.textContent=more?'產生下一批（剩 '+(records.length-next)+' 張）':'重新產生'
    state.textContent=(urls.length?'已完成 '+urls.length+' 張，請下載或儲存。':'')+
      (errors?errors+' 張失敗。':'')+(more?' 下一批會清除本批連結。':'')
  }
  for (const field of fields) field.onchange=configure
  dialog.addEventListener('close',()=>{
    cancel()
    clearResults()
    records=names=[]
  })
  return function open(items) {
    if (!items.length) return notify('請先選擇相片')
    records=items
    dialog.querySelector('h2').textContent=items.length===1?'匯出為':'匯出 '+items.length+' 張相片'
    configure()
    dialog.showModal()
    dialog.scrollTop=0
  }
}
