export const rawLimit=256*1024*1024
const lowMemory='解碼 RAW 的記憶體不足，請關閉其他分頁或改用桌面版'
export function readFailure() {
  return Object.assign(new Error('無法讀取完整檔案。請在「檔案」中先從 iCloud 下載原檔至「我的 iPad」，再重新選取。'),{code:'READ_FAILED'})
}
export async function readBytes(file,start,end) {
  try {
    const buf=await file.slice(start,end).arrayBuffer()
    if(buf.byteLength===end-start)return new Uint8Array(buf)
  }catch(e){
    if(e instanceof RangeError)throw new Error(lowMemory)
  }
  throw readFailure()
}
function rawBuffer(M,size,maxEdge) {
  if (!size) throw new Error('RAW 檔案為空，請重新下載原檔')
  if (size>rawLimit) throw new Error('RAW 超過網頁版 256 MiB 上限，請改用桌面版')
  if (!Number.isInteger(maxEdge) || maxEdge<0 || maxEdge>4096) throw new Error('預覽尺寸無效')
  const ptr=M._malloc(size)
  if (!ptr) throw new Error(lowMemory)
  return ptr
}
function unpack(M,ptr,size,maxEdge,recover) {
  const photo=M._dd_web_raw(ptr,size,maxEdge,+recover)
  const {rawInfo,rawError}=M
  M.rawInfo=M.rawError=null
  if (photo) return {photo,...rawInfo}
  if (/memory|mempool|too big|bad_alloc/i.test(rawError)) throw new Error(lowMemory)
  if (/unexpected EOF|input\/output error|不完整/i.test(rawError))
    throw new Error('無法讀取 RAW 資料，請確認原檔已完整下載且沒有損壞。')
  if (/unsupported|not implemented|不支援|Bayer/i.test(rawError))
    throw new Error('目前無法解碼此 RAW 的相機或壓縮格式。請確認是原檔，或改用標準 Bayer RAW、三色整數 Linear DNG。')
  throw new Error(rawError || '無法開啟這張 RAW')
}

// The caller owns photo and releases it with _dd_release_photo. Max edge 0
// keeps the sensor mosaic for tiled export instead of allocating full RGB.
export function decodeRaw(M,bytes,maxEdge=0,recover=true) {
  const data=bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes)
  const ptr=rawBuffer(M,data.length,maxEdge)
  try {
    M.HEAPU8.set(data,ptr)
    return unpack(M,ptr,data.length,maxEdge,recover)
  } finally { M._free(ptr) }
}

// Do not retain a second whole-file ArrayBuffer alongside LibRaw's Wasm input.
export async function decodeRawFile(M,file,header,maxEdge=0,recover=true) {
  const ptr=rawBuffer(M,file.size,maxEdge)
  try {
    M.HEAPU8.set(header,ptr)
    const step=4*1024*1024
    for(let pos=header.length;pos<file.size;pos+=step) {
      const chunk=await readBytes(file,pos,Math.min(file.size,pos+step))
      M.HEAPU8.set(chunk,ptr+pos)
    }
    return unpack(M,ptr,file.size,maxEdge,recover)
  } finally { M._free(ptr) }
}

// One uncompressed, interleaved TIFF strip. The RGB rows can be appended
// incrementally in any band size. No canvas or full-frame copy is needed.
function tiffHeader(width,height,bits,icc) {
  const count = 15
  const samples = 8 + 2 + 12 * count + 4
  const formats = samples + 6, resolution = formats + 6, profile = resolution + 8
  const pixels = (profile + icc.byteLength + 3) & ~3
  const header = new Uint8Array(pixels)
  const view = new DataView(header.buffer)
  const short = (at,x)=>view.setUint16(at,x,true)
  const long = (at,x)=>view.setUint32(at,x,true)
  let entry = 10
  function tag(id,type,n,value) {
    short(entry,id); short(entry+2,type); long(entry+4,n); long(entry+8,value)
    entry += 12
  }
  short(0,0x4949); short(2,42); long(4,8); short(8,count)
  tag(256,4,1,width)
  tag(257,4,1,height)
  tag(258,3,3,samples)
  tag(259,3,1,1)
  tag(262,3,1,2)
  tag(273,4,1,pixels)
  tag(277,3,1,3)
  tag(278,4,1,height)
  tag(279,4,1,width*height*3*bits/8)
  tag(282,5,1,resolution)
  tag(283,5,1,resolution)
  tag(284,3,1,1)
  tag(296,3,1,2)
  tag(339,3,3,formats)
  tag(34675,7,icc.byteLength,profile)
  for (let i=0;i<6;i+=2) {
    short(samples+i,bits)
    short(formats+i,bits===32?3:1)
  }
  long(resolution,72); long(resolution+4,1)
  header.set(icc,profile)
  return header
}

export function createEncoder(M,{format,width,height,bits,space,quality=95}) {
  const jpeg = format === 'jpeg'
  if (![width,height].every(v=>Number.isInteger(v) && v>0) || width*height>120e6 ||
      ![0,1,2].includes(space) || !Number.isFinite(quality) ||
      !(jpeg ? bits===8 : format==='tiff' && [8,16,32].includes(bits)))
    throw new Error('匯出尺寸、格式或色彩空間無效')
  let handle = 0, written = 0, closed = false
  const chunks = []
  // Blob snapshots only this band before the next Wasm call reuses the memory.
  const append = bytes => chunks.push(new Blob([bytes]))
  if (jpeg) {
    if (M.jpegChunk) throw new Error('已有 JPEG 正在匯出')
    handle = M._dd_jpeg_open(width,height,Math.max(1,Math.min(100,Math.round(quality))),space)
    if (!handle) throw new Error('建立 JPEG 失敗')
    M.jpegChunk = append
  } else {
    const ptr = M._dd_web_icc(space,+(bits===32))
    const length = new DataView(M.HEAPU8.buffer,ptr,4).getUint32(0)
    chunks.push(tiffHeader(width,height,bits,M.HEAPU8.subarray(ptr,ptr+length)))
  }
  function dispose() {
    if (handle) {
      M._dd_jpeg_close(handle)
      M.jpegChunk = null
      handle = 0
    }
    chunks.length = 0
    closed = true
  }
  return {
    write(ptr,rows) {
      const end = ptr + width*rows*3*bits/8
      if (closed || !Number.isInteger(rows) || rows<=0 || written+rows>height ||
          !Number.isInteger(ptr) || ptr<=0 || end>M.HEAPU8.length)
        throw new Error('匯出影像範圍無效')
      if (jpeg) {
        if (!M._dd_jpeg_rows(handle,ptr,rows)) throw new Error('JPEG 編碼失敗')
      } else append(M.HEAPU8.subarray(ptr,end))
      written += rows
    },
    finish() {
      if (closed || written!==height) throw new Error('匯出影像不完整')
      try {
        if (jpeg && !M._dd_jpeg_finish(handle)) throw new Error('無法完成 JPEG')
        return new Blob(chunks,{type:jpeg?'image/jpeg':'image/tiff'})
      } finally { dispose() }
    },
    dispose
  }
}
