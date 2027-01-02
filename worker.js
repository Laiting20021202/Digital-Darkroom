// The dedicated worker owns all linear pixels. Only display pixels and finished
// files cross to the UI. A separate, short-lived worker frees the export heap.
import init from './engine.js'
import {decodeRawFile, decodeWideJpeg, readBytes, readFailure, createEncoder} from './codec.js'

const ready = init()
let M, source
const rawPattern = /\.(dng|nef|nrw|cr[23w]|arw|orf|raf|rw2|pef|srw|sr[2f]|rwl|3fr|fff|iiq|x3f|mef|mos|mrw|raw)$/i
const check = (value,msg='無法套用這組調整') => {
  if (!value) throw new Error(msg)
  return value
}
const alloc = size => check(M._malloc(size),'可用記憶體不足，請關閉其他分頁再試')
// TIFF-based RAW often puts a tiny rendered preview in IFD0. Never hand those
// bytes to createImageBitmap, even when Photos supplies a JPEG name or MIME.
async function tiffFormat(file,bytes,little) {
  if(bytes.length<8)return 'RAW'
  let ifd=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength).getUint32(4,little)
  if(ifd<8||ifd+2>file.size)return 'RAW'
  // Some TIFF writers put the image directory after all pixel strips.
  if(ifd+2>bytes.length) {
    bytes=await readBytes(file,ifd,Math.min(ifd+8192,file.size))
    ifd=0
  }
  const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength)
  const u16=at=>view.getUint16(at,little)
  const u32=at=>view.getUint32(at,little)
  const count=u16(ifd)
  let raw=ifd+2+count*12>bytes.length
  for(let i=0,pos=ifd+2;i<count&&pos+12<=bytes.length;i++,pos+=12) {
    const tag=u16(pos)
    if(tag===50706)return 'DNG' // DNGVersion
    if(tag===33421 || tag===33422 || // CFA pattern
        (tag===262&&[32803,34892].includes(u16(pos+8))) || // CFA or LinearRaw
        (tag===254&&(u32(pos+8)&1)) || tag===330) raw=true // reduced image or SubIFDs
  }
  return raw?'RAW':'TIFF'
}

function identify(file,bytes,rawHint) {
  const sig=String.fromCharCode(...bytes.subarray(0,32))
  if(sig.startsWith('\xff\xd8\xff'))return 'JPEG'
  if(sig.startsWith('\x89PNG\r\n\x1a\n'))return 'PNG'
  if(sig.startsWith('RIFF')&&sig.slice(8,12)==='WEBP')return 'WebP'
  if(sig.startsWith('GIF8'))return 'GIF'
  if(sig.startsWith('II*\0')||sig.startsWith('MM\0*')) {
    if(sig.slice(8,12)==='CR\x02\0')return 'CR2'
    return tiffFormat(file,bytes,sig.startsWith('II'))
  }
  if(sig.slice(4,8)==='ftyp') {
    const brand=sig.slice(8,12)
    if(brand==='crx ')return 'CR3'
    if(['avif','avis'].includes(brand))return 'AVIF'
    if(['heic','heix','hevc','hevx','mif1','msf1'].includes(brand))return 'HEIF'
  }
  if(/^(FUJIFILMCCD-RAW|IIRO|IIRS|MMOR|IIU\0|II\x1a\0\0\0HEAPCCDR|\0MRM|FOVb)/.test(sig))return 'RAW'
  return rawHint?'RAW':''
}

const mime={JPEG:'image/jpeg',PNG:'image/png',WebP:'image/webp',GIF:'image/gif',
            TIFF:'image/tiff',HEIF:'image/heic',AVIF:'image/avif'}
async function decode(file,name,edge,recover) {
  check(file?.size,'檔案為空。請先在「檔案」下載完整原檔，再重新匯入。')
  const rawHint=rawPattern.test(name.trim())||rawPattern.test('.'+(file.type||'').split(/[/-]/).pop())
  const header=await readBytes(file,0,Math.min(8192,file.size))
  const format=await identify(file,header,rawHint)
  if(format&&!mime[format]) {
    const photo=await decodeRawFile(M,file,header,0,recover)
    return {...photo,format,raw:true,recover}
  }
  const warning=rawHint?'收到的是 '+format+'，已按一般相片匯入。如要顯影 RAW，請從「檔案」選取未修改的原始檔。':''
  if(format==='JPEG') {
    const wide=await decodeWideJpeg(M,file,header,edge)
    if(wide)return {...wide,format,raw:false,warning}
  }
  let image
  try {
    const type=mime[format]
    image=await createImageBitmap(type&&type!==file.type?file.slice(0,file.size,type):file)
  } catch(e) {
    if(e.name==='NotReadableError'||e.name==='NotFoundError')
      throw readFailure()
    throw new Error('無法解碼'+(format?' '+format:'')+'。請確認檔案完整，並選擇瀏覽器支援的相片或相機 RAW 原檔。')
  }
  const fullWidth=image.width, fullHeight=image.height
  const scale=edge ? Math.min(1,edge/Math.max(fullWidth,fullHeight)) : 1
  const width=Math.max(1,Math.round(fullWidth*scale)),height=Math.max(1,Math.round(fullHeight*scale))
  let photo=0,buffer=0,canvas
  try {
    check(width*height<=120e6 && width<=16384,'相片超過顯影上限（1 億 2 千萬像素，寬度 16384）')
    photo=check(edge ? M._dd_photo(width,height) : M._bitmap_photo(width,height),
                '無法準備相片，請關閉其他分頁再試')
    // WebKit can convert the entire bitmap per drawImage. Read bands once,
    // bounded to about two megapixels, then serve tiles from packed RGB.
    const step=edge?height:Math.min(height,512,Math.floor(2097152/width))
    buffer=alloc(width*step*4)
    canvas=new OffscreenCanvas(width,step)
    const ctx=check(canvas.getContext('2d',{willReadFrequently:true,colorSpace:'srgb'}),'請使用支援 OffscreenCanvas 的瀏覽器')
    ctx.imageSmoothingQuality='high'
    for(let y=0;y<height;y+=step) {
      const n=Math.min(step,height-y)
      ctx.fillStyle='white'
      ctx.fillRect(0,0,width,n)
      ctx.drawImage(image,0,-y,width,height)
      M.HEAPU8.set(ctx.getImageData(0,0,width,n).data,buffer)
      check(M._load_srgb(photo,buffer,width,y,n))
    }
    return {photo,width,height,fullWidth,fullHeight,format,raw:false,warning}
  } catch(e) {
    M._dd_release_photo(photo)
    throw e
  } finally {
    if(canvas)canvas.width=canvas.height=1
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
function size(photo,r,native=false) {
  const ptr=alloc(8)
  try {
    if(native) {
      check(source.fullWidth*source.fullHeight<=120e6,'相片超過顯影上限（1 億 2 千萬像素）')
      check(M._dd_native_size(source.fullWidth,source.fullHeight,r,ptr,ptr+4),'原圖裁切範圍無效')
    } else check(M._dd_size(photo,r,ptr,ptr+4),'裁切範圍無效')
    return [M.HEAP32[ptr/4],M.HEAP32[ptr/4+1]]
  } finally { M._free(ptr) }
}
function preview(photo,r,region,box) {
  const [columns,rows]=size(photo,r)
  const [nativeWidth,nativeHeight]=size(photo,r,true)
  const x=box?box.x:region?Math.floor(columns*region.left):0
  const y=box?box.y:region?Math.floor(rows*region.top):0
  const width=box?box.width:region?Math.ceil(columns*region.right)-x:columns
  const height=box?box.height:region?Math.ceil(rows*region.bottom)-y:rows
  check(width>0&&height>0&&width*height<=12e6,'放大範圍過大')
  const buffer=alloc(width*height*4)
  try {
    check(M._dd_preview_region(photo,r,x,y,width,height,buffer),'無法顯影，請復原上一項調整')
    const pixels=new Uint8ClampedArray(M.HEAPU8.buffer,buffer,width*height*4).slice()
    const {photo:_,small,medium,...info}=source
    if(small && photo===small.photo) {
      info.width=small.width
      info.height=small.height
    }
    return {info,width,height,nativeWidth,nativeHeight,x,y,columns,rows,pixels}
  } finally { M._free(buffer) }
}
function adjust(photo,r,{action,amount=100,x=0,y=0}) {
  const name=M.stringToNewUTF8(action)
  M.patch={}
  try {
    check(M._adjust(photo,r,name,amount,x,y),action==='sample' && source.raw ?
        '請點選明暗均勻、沒有過曝的中性灰，避開邊緣。':'沒有合適的取樣或參考線，請換個位置試試。')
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
// Keep the unpacked sensor data in the photo worker. Native crops then
// reuse exactly the same mosaic, even after several preview scale changes.
function dropSource(){
  if(!source)return
  for(const p of [source.small,source.medium,source])if(p)M._dd_release_photo(p.photo)
  source=null
}
function rawView(edge,recover) {
  if(!edge) {
    if(source.medium){M._dd_release_photo(source.medium.photo);source.medium=null}
    return source.photo
  }
  const key=edge===1440?'small':'medium'
  const cached=source[key]
  if(cached?.recover===recover && cached.edge===edge)return cached.photo
  if(cached){M._dd_release_photo(cached.photo);source[key]=null}
  const dims=alloc(8)
  try {
    const photo=check(M._dd_web_raw_preview(source.photo,edge,+recover,dims),'無法顯影 RAW 預覽，請確認可用記憶體')
    const [width,height]=M.HEAP32.subarray(dims/4,dims/4+2)
    source[key]={photo,width,height,recover,edge}
    return photo
  } finally {M._free(dims)}
}
async function handle(job) {
  const {file,recipe={},type,key}=job
  M=await ready
  // Auto must measure the same recovered RAW pixels it will display. Keep
  // the input recipe intact so the returned patch also records undo/redo.
  const recover=(type==='adjust' && job.action==='auto') || !!(recipe.recover??1)
  const edge=type==='export'?0:type==='detail'?job.edge:1440
  if(!source || key==null || key!==source.key || (!source.raw && edge!==source.edge)) {
    dropSource()
    source={...await decode(file,job.name||file?.name||'',edge,recover),key,edge}
  }
  // Sample white balance from the native sensor patch at every zoom level.
  const sensor=type==='adjust' && job.action==='sample'
  const photo=source.raw && !sensor ? rawView(edge,recover) : source.photo
  let r=0
  try {
    r=recipeFor(photo,recipe)
    if(job.initial && source.raw) {
      const defaults=adjust(photo,r,{action:'rawDefaults'})
      M._dd_release_recipe(r)
      r=0
      r=recipeFor(photo,{...recipe,...defaults})
      return {...preview(photo,r),defaults}
    }
    if(type==='export') return renderFile(photo,r,job)
    if(type==='map') return mapPath(photo,r,job)
    if(type==='adjust') return adjust(photo,r,job)
    if(type==='band') return M._dd_band(photo,r,job.x,job.y)
    if(type==='weights') {
      const ptr=alloc(8*4)
      try {
        check(M._dd_band_weights(photo,r,job.x,job.y,ptr),'無法取樣，請點選相片內的顏色')
        return Array.from(M.HEAPF32.subarray(ptr/4,ptr/4+8))
      } finally { M._free(ptr) }
    }
    return preview(photo,r,job.region,job.box)
  } finally {
    M._dd_release_recipe(r)
    if(type==='export')dropSource()
  }
}
// Awaiting a file read must never allow a later job to replace its photo.
let queue=Promise.resolve()
onmessage=({data})=>{
  queue=queue.then(async()=>{
    try {
      const result=await handle(data)
      postMessage({id:data.id,result},result.pixels?[result.pixels.buffer]:[])
    } catch(e) {
      postMessage({id:data.id,code:e?.code==='READ_FAILED'?e.code:undefined,error:e?.message||'記憶體不足或無法解碼這張相片'})
    }
  })
}
