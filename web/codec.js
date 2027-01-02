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
    if(e instanceof RangeError)throw new Error('可用記憶體不足，請關閉其他分頁再試')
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

async function copyFile(M,file,header,ptr) {
  M.HEAPU8.set(header,ptr)
  const step=4*1024*1024
  for(let pos=header.length;pos<file.size;pos+=step) {
    const chunk=await readBytes(file,pos,Math.min(file.size,pos+step))
    M.HEAPU8.set(chunk,ptr+pos)
  }
}

// Identify the RGB primaries and all three tone curves. A name or primaries
// alone could also describe linear, cinema, HLG or PQ content.
function wideSpace(bytes) {
  if(bytes.length<132)return false
  const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.length)
  const u32=i=>v.getUint32(i), fixed=i=>v.getInt32(i)/65536
  const tag=i=>String.fromCharCode(...bytes.subarray(i,i+4))
  const count=u32(128), tags=new Map()
  if(u32(0)!==bytes.length || tag(36)!=='acsp' || tag(16)!=='RGB ' ||
     tag(20)!=='XYZ ' || count>(bytes.length-132)/12)return false
  for(let i=0,k=132;i<count;i++,k+=12) {
    const key=tag(k), p=u32(k+4), n=u32(k+8)
    if(p<132+12*count || p+n>bytes.length || tags.has(key) || /^(A2B|D2B)/.test(key))return false
    tags.set(key,{p,n})
  }
  const match=(p,values,tolerance)=>values.every((a,i)=>Math.abs(a-fixed(p+i*4))<tolerance)
  function transfer(adobe,{p,n}={}) {
    if(!(n>=12))return false
    if(tag(p)==='para') {
      const type=v.getUint16(p+8)
      if(adobe)return type===0 && n>=16 && match(p+12,[563/256],.0002)
      if(type!==3 && type!==4)return false
      const curve=[2.4,1/1.055,.055/1.055,1/12.92,.04045]
      if(type===4)curve.push(0,0)
      return n>=12+curve.length*4 && match(p+12,curve,.0002)
    }
    const size=u32(p+8)
    if(tag(p)!=='curv' || 12+2*size>n)return false
    if(adobe && size===1)return v.getUint16(p+12)===563
    if(size<16)return false
    for(let i=0;i<size;i++) {
      const s=i/(size-1), y=adobe?s**(563/256):s<=.04045?s/12.92:((s+.055)/1.055)**2.4
      if(Math.abs(v.getUint16(p+12+2*i)/65535-y)>.0003)return false
    }
    return true
  }
  // ICC XYZ colorants are chromatically adapted to D50.
  const p3=[[.51512,.24120,-.00105],[.29198,.69225,.04189],[.15710,.06657,.78407]]
  const adobe=[[.60974,.31111,.01947],[.20528,.62567,.06087],[.14919,.06322,.74455]]
  for(const [space,xyz] of [[1,p3],[2,adobe]]) {
    if(['r','g','b'].every((key,i)=>{
      const t=tags.get(key+'XYZ')
      return t?.n>=20 && tag(t.p)==='XYZ ' && match(t.p+8,xyz[i],.0006) &&
             transfer(space===2,tags.get(key+'TRC'))
    }))return space
  }
}

function orientation(bytes) {
  if(bytes.length<14 || String.fromCharCode(...bytes.subarray(0,6))!=='Exif\0\0')return
  const v=new DataView(bytes.buffer,bytes.byteOffset+6,bytes.length-6)
  const le=v.getUint16(0)===0x4949, word=i=>v.getUint16(i,le), long=i=>v.getUint32(i,le)
  if((!le && word(0)!==0x4d4d) || word(2)!==42)return
  const dir=long(4)
  if(dir<8 || dir+2>v.byteLength)return
  for(let i=0,k=dir+2;i<word(dir) && k+12<=v.byteLength;i++,k+=12) {
    if(word(k)===274 && word(k+2)===3 && long(k+4)===1 && word(k+8)>=1 && word(k+8)<=8)
      return word(k+8)
  }
}

// APP1 may precede the first ICC chunk by tens of kilobytes. Walk markers,
// not arbitrary byte strings, and stop before entropy-coded scan data.
async function wideJpegInfo(file,header) {
  let rotate=1,count=0,total=0
  const parts=[]
  const read=(i,end)=>end<=header.length?header.subarray(i,end):readBytes(file,i,end)
  for(let k=2,segments=0;k+4<=file.size && segments<512;segments++) {
    const m=await read(k,k+4)
    if(m[0]!==255)return
    if(m[1]===255){k++;continue}
    if(m[1]===218 || m[1]===217) {
      if(!count || parts.filter(Boolean).length!==count)return
      const icc=new Uint8Array(total)
      let pos=0
      for(const part of parts){icc.set(part,pos);pos+=part.length}
      const space=wideSpace(icc)
      return space?{rotate,space}:undefined
    }
    const end=k+2+m[2]*256+m[3]
    if(end<k+4 || end>file.size)return
    if(m[1]===225)rotate=orientation(await read(k+4,end))??rotate
    if(m[1]===226) {
      const data=await read(k+4,end)
      if(data.length>=14 && String.fromCharCode(...data.subarray(0,12))==='ICC_PROFILE\0') {
        const seq=data[12],n=data[13]
        total+=data.length-14
        if(!seq || seq>n || (count && n!==count) || parts[seq-1] || total>1048576)return
        count=n
        parts[seq-1]=data.subarray(14)
      }
    }
    k=end
  }
}

export async function decodeWideJpeg(M,file,header,edge) {
  const info=await wideJpegInfo(file,header)
  if(!info)return
  const {rotate,space}=info
  const inputSpace=space===1?'Display P3':'Adobe RGB (1998)'
  if(file.size>256*1024*1024)throw new Error(inputSpace+' JPEG 超過 256 MiB，請改用桌面版')
  const ptr=M._malloc(file.size+16)
  if(!ptr)throw new Error('解碼 '+inputSpace+' JPEG 的記憶體不足')
  try {
    await copyFile(M,file,header,ptr+16)
    const photo=M._dd_web_wide_jpeg(ptr+16,file.size,edge,rotate,space,ptr)
    if(!photo)throw new Error('無法解碼 '+inputSpace+' JPEG。請確認檔案完整且未超過 1 億 2 千萬像素。大型漸進式 JPEG 也可能超出記憶體限制。')
    const [width,height,fullWidth,fullHeight]=M.HEAP32.subarray(ptr/4,ptr/4+4)
    return {photo,width,height,fullWidth,fullHeight,inputSpace}
  } finally { M._free(ptr) }
}

// Do not retain a second whole-file ArrayBuffer alongside LibRaw's Wasm input.
export async function decodeRawFile(M,file,header,maxEdge=0,recover=true) {
  const ptr=rawBuffer(M,file.size,maxEdge)
  try {
    await copyFile(M,file,header,ptr)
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
