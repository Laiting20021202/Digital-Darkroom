// The dedicated worker owns all linear pixels. Only display pixels and finished
// files cross to the UI. A separate, short-lived worker frees the export heap.
import init from './engine.js'
import {decodeRaw, createEncoder} from './codec.js'

const ready = init()
let M, source
const rawPattern = /\.(dng|nef|nrw|cr[23w]|arw|orf|raf|rw2|pef|srw|sr[2f]|rwl|3fr|fff|iiq|x3f|mef|mos|mrw|raw)$/i
const check = (value,msg='無法套用這組調整') => {
  if (!value) throw new Error(msg)
  return value
}
const alloc = size => check(M._malloc(size),'可用記憶體不足，請關閉其他分頁再試')
async function decode(file,edge,recover) {
  if (rawPattern.test(file.name)) {
    check(file.size<=256*1024*1024,"RAW 超過 256 MiB，請改用桌面版")
    const bytes = await file.arrayBuffer()
    return {...decodeRaw(M,bytes,edge,recover),raw:true,recover}
  }
  let image
  try {
    image = await createImageBitmap(file)
  } catch {
    throw new Error('無法解碼「'+file.name+'」。請選擇支援的相機 RAW 或瀏覽器能讀取的相片。')
  }
  const fullWidth=image.width, fullHeight=image.height
  const scale=edge ? Math.min(1,edge/Math.max(fullWidth,fullHeight)) : 1
  const width=Math.max(1,Math.round(fullWidth*scale)),height=Math.max(1,Math.round(fullHeight*scale))
  let photo=0,buffer=0,canvas
  try {
    check(width*height<=54e6 && width<=16384,'相片超過本機全尺寸解碼上限')
    photo=check(M._dd_photo(width,height),'相片過大，記憶體不足')
    // Banded scratch surface avoids Safari's single-canvas area limit.
    const step=Math.min(height,edge?height:128)
    buffer=alloc(width*step*4)
    canvas=new OffscreenCanvas(width,step)
    const ctx=check(canvas.getContext('2d',{willReadFrequently:true,colorSpace:'srgb'}),'請使用支援 OffscreenCanvas 的瀏覽器')
    ctx.imageSmoothingQuality='high'
    for (let y=0;y<height;y+=step) {
      const n=Math.min(step,height-y)
      ctx.fillStyle='white'
      ctx.fillRect(0,0,width,n)
      ctx.drawImage(image,0,-y,width,height)
      M.HEAPU8.set(ctx.getImageData(0,0,width,n).data,buffer)
      check(M._load_srgb(photo,buffer,width,y,n))
    }
    return {photo,width,height,fullWidth,fullHeight}
  } catch(e) {
    M._dd_release_photo(photo)
    throw e
  } finally {
    if(canvas) canvas.width=canvas.height=1
    image.close()
    M._free(buffer)
  }
}

function withPoints(points,fn) {
  const ptr=points.length ? alloc(points.length*8) : 0
  try {
    if(ptr) M.HEAPF32.set(points.flat(),ptr/4)
    check(fn(ptr,points.length))
  } finally { M._free(ptr) }
}
function recipeFor(photo,recipe) {
  M.settings=recipe
  const r=check(M._recipe(),'調整數值超出範圍')
  try {
    recipe.points?.forEach((list,i)=>{
      if(list?.length) withPoints(list,(ptr,n)=>M._dd_curve(r,i,ptr,n))
    })
    for(const [a,b] of recipe.guides||[]) check(M._dd_guide(r,...a,...b))
    const mask=(m,child)=>{
      M.settings=m
      withPoints(m.path||[],(ptr,n)=>M._mask(photo,r,child,ptr,n))
    }
    for(const m of recipe.masks||[]) {
      mask(m,0)
      m.parts?.forEach(part=>mask(part,1))
    }
    return r
  } catch(e){ M._dd_release_recipe(r); throw e }
  finally { M.settings=null }
}
function size(photo,r) {
  const ptr=alloc(8)
  try {
    check(M._dd_size(photo,r,ptr,ptr+4),'裁切範圍無效')
    return [M.HEAP32[ptr/4],M.HEAP32[ptr/4+1]]
  } finally { M._free(ptr) }
}
function preview(photo,r) {
  const [width,height]=size(photo,r)
  const buffer=alloc(width*height*4)
  try {
    check(M._dd_preview(photo,r,0,height,buffer),'無法顯影，請復原上一項調整')
    const pixels=new Uint8ClampedArray(M.HEAPU8.buffer,buffer,width*height*4).slice()
    const {photo:_,...info}=source
    return {info,width,height,pixels}
  } finally { M._free(buffer) }
}
function adjust(photo,r,{action,amount=100,x=0,y=0}) {
  const name=M.stringToNewUTF8(action)
  M.patch={}
  try {
    check(M._adjust(photo,r,name,amount,x,y),'沒有合適的取樣或參考線，請換個位置試試')
    return M.patch
  } finally { M._free(name) }
}
function mapPath(photo,r,{path,toOutput=false,sample=false}) {
  const ptr=alloc(16)
  try {
    const points=path.map(([x,y])=>{
      check(M._dd_position(photo,r,+toOutput,x,y,ptr,ptr+8))
      return [M.HEAPF64[ptr/8],M.HEAPF64[ptr/8+1]].map(v=>Math.max(0,Math.min(1,v)))
    })
    let color
    if(sample) {
      check(M._dd_sample(photo,...points[0],ptr))
      color=Array.from(M.HEAPF32.subarray(ptr/4,ptr/4+3))
    }
    return {points,color}
  } finally { M._free(ptr) }
}
function renderFile(photo,r,{recipe,format,space,quality,id}) {
  const [width,height]=size(photo,r)
  const bits={jpeg:8,tiff16:16,tiff32:32}[format]
  const step=32, ceiling=2**(recipe.headroom??2)
  let rgba=0,encoded=0,writer
  try {
    rgba=alloc(width*step*16)
    encoded=alloc(width*step*3*bits/8)
    writer=createEncoder(M,{format:bits===8?'jpeg':'tiff',width,height,bits,space,quality})
    for(let y=0;y<height;y+=step) {
      const n=Math.min(step,height-y)
      check(M._dd_rows(photo,r,y,n,+(bits===32),rgba),'全尺寸顯影失敗')
      check(M._dd_encode(rgba,width*n,space,ceiling,bits,encoded),'色彩轉換失敗')
      writer.write(encoded,n)
      if (y%(step*4)===0) postMessage({id,progress:Math.round((y+n)/height*100)})
    }
    return {blob:writer.finish(),width,height}
  } finally { writer?.dispose(); M._free(encoded); M._free(rgba) }
}
async function handle(job) {
  const {file,recipe={},type,key}=job
  M=await ready
  const recover=!!(recipe.recover??1)
  if(!source || key!==source.key || (source.raw && recover!==source.recover)) {
    if(source) { M._dd_release_photo(source.photo); source=null }
    source={...await decode(file,type==='export'?0:1440,recover),key}
  }
  const {photo}=source
  const r=recipeFor(photo,recipe)
  try {
    if(type==='export') return renderFile(photo,r,job)
    if(type==='map') return mapPath(photo,r,job)
    if(type==='adjust') return adjust(photo,r,job)
    if(type==='band') return M._dd_band(photo,r,job.x,job.y)
    return preview(photo,r)
  } finally { M._dd_release_recipe(r) }
}
// Awaiting a file read must never allow a later job to replace its photo.
let queue=Promise.resolve()
onmessage=({data})=>{
  queue=queue.then(async()=>{
    try {
      const result=await handle(data)
      postMessage({id:data.id,result},result.pixels?[result.pixels.buffer]:[])
    } catch(e) {
      postMessage({id:data.id,error:e?.message||'記憶體不足或無法解碼這張相片'})
    }
  })
}
