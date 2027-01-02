const el=id=>document.getElementById(id)
const clamp=(v,lo=0,hi=1)=>Math.max(lo,Math.min(hi,v))
const names={target:'在相片上拖曳調整選取色彩',sample:'點選中性灰或白色',crop:'拖曳框選裁切範圍',guide:'沿水平或垂直邊緣拖曳',mask:'在相片上繪製範圍'}
export function attachCanvas({stroke,compare,finish,viewChanged}) {
  const view=el('viewport'), frame=el('frame'), canvas=el('image'), overlay=el('overlay')
  const ctx=overlay.getContext('2d'), active=new Map()
  let tool={},start,points=[],hold,last,press=false,pinch=false
  // Store a point in the cropped photo and a physical pixel ratio. A zero
  // ratio means fit, which alone follows a changing viewport automatically.
  let nativeWidth=canvas.width,nativeHeight=canvas.height,zoom=0,fit=1,cx=.5,cy=.5
  const detail=el('detailImage')
  let patch
  // Keep the canvas at intrinsic size. Percentage dimensions make WebKit
  // resample or skip a row when the crop is an odd number of device pixels.
  function placeDetail(){
    const {x,y,columns,rows}=patch
    const scale=(zoom||fit)/(window.devicePixelRatio||1)
    detail.style.transform='scale('+scale*nativeWidth/columns+','+scale*nativeHeight/rows+') translate('+x+'px,'+y+'px)'
  }
  function layout(anchor,x,y) {
    const box=view.getBoundingClientRect(), dpr=window.devicePixelRatio||1
    const margin=box.width<650?12:24
    const availableW=Math.max(1,box.width-2*margin), availableH=Math.max(1,box.height-2*margin)
    fit=dpr*Math.min(availableW/nativeWidth,availableH/nativeHeight)
    const min=Math.min(fit,1), max=Math.max(8,8*fit)
    if(zoom)zoom=clamp(zoom,min,max)
    const scale=(zoom||fit)/dpr, w=nativeWidth*scale, h=nativeHeight*scale
    if(anchor) {
      cx=anchor[0]-(x-box.left-box.width/2)/w
      cy=anchor[1]-(y-box.top-box.height/2)/h
    }
    const edgeX=Math.min(.5,availableW/(2*w)), edgeY=Math.min(.5,availableH/(2*h))
    cx=clamp(cx,edgeX,1-edgeX); cy=clamp(cy,edgeY,1-edgeY)
    // Align the native-resolution detail layer to the device pixel grid.
    const left=Math.round((box.left+box.width/2-cx*w)*dpr)/dpr-box.left
    const top=Math.round((box.top+box.height/2-cy*h)*dpr)/dpr-box.top
    Object.assign(frame.style,{width:w+'px',height:h+'px',transform:'translate('+left+'px,'+top+'px)'})
    el('fit').textContent=zoom?Math.round(zoom*100)+'%':'符合'
    el('actualSize').setAttribute('aria-pressed',zoom===1)
    if(!detail.hidden)placeDetail()
    el('reduce').disabled=(zoom||fit)<=min
    el('enlarge').disabled=(zoom||fit)>=max
    viewChanged()
  }
  function scaleTo(ratio,anchor,x,y) {
    zoom=fit<=1 && ratio<=fit ? 0:ratio
    layout(anchor,x,y)
  }
  function relative(x,y) {
    const rect=frame.getBoundingClientRect()
    return [(x-rect.left)/rect.width,(y-rect.top)/rect.height]
  }
  const position=e=>relative(e.clientX,e.clientY).map(v=>clamp(v))
  function reset(){cx=cy=.5;zoom=0;last=null;layout()}
  new ResizeObserver(()=>layout()).observe(view)
  el('reduce').onclick=()=>scaleTo((zoom||fit)/1.5)
  el('enlarge').onclick=()=>scaleTo((zoom||fit)*1.5)
  el('fit').onclick=reset
  el('actualSize').onclick=()=>{zoom=1;layout()}
  el('focus').onclick=()=>el('focus').setAttribute('aria-pressed',document.body.classList.toggle('focus'))
  el('endTool').onclick=finish
  view.oncontextmenu=e=>e.preventDefault()
  const clear=()=>ctx.clearRect(0,0,overlay.width,overlay.height)
  function trace() {
    clear()
    if(!points.length)return
    const w=canvas.width,h=canvas.height
    const [x,y]=points[0], [u,v]=points.at(-1)
    ctx.lineWidth=2*w/frame.clientWidth;ctx.lineJoin=ctx.lineCap='round'
    ctx.strokeStyle='white';ctx.shadowBlur=3;ctx.shadowColor='black'
    ctx.beginPath()
    if(tool.name==='crop') {
      ctx.rect(x*w,y*h,(u-x)*w,(v-y)*h)
      for(const i of [1/3,2/3]){
        ctx.moveTo((x+(u-x)*i)*w,y*h);ctx.lineTo((x+(u-x)*i)*w,v*h)
        ctx.moveTo(x*w,(y+(v-y)*i)*h);ctx.lineTo(u*w,(y+(v-y)*i)*h)
      }
    } else if(tool.name==='mask' && tool.kind===1) {
      ctx.ellipse(x*w,y*h,Math.abs(u-x)*w,Math.abs(v-y)*h,0,0,Math.PI*2)
    } else if(tool.name==='mask' && [2,3,4].includes(tool.kind)) {
      ctx.lineWidth=2*tool.radius*Math.min(w,h)
      ctx.strokeStyle=tool.part==='subtract'?'#5fc4ff99':'#ff65417d'
      points.forEach(([i,j])=>ctx.lineTo(i*w,j*h))
      ctx.lineTo(u*w+.01,v*h)
    } else {
      ctx.moveTo(x*w,y*h);ctx.lineTo(u*w,v*h)
    }
    ctx.stroke()
  }
  function unpress(){
    clearTimeout(hold)
    if(press){press=false;compare(false)}
  }
  function fingers() {
    const [a,b]=active.values()
    return {x:(a.x+b.x)/2,y:(a.y+b.y)/2,d:Math.max(1,Math.hypot(a.x-b.x,a.y-b.y))}
  }
  view.onpointerdown=e=>{
    if(e.target.closest('button')||e.button!==0||active.size>=2)return
    view.setPointerCapture(e.pointerId)
    active.set(e.pointerId,e)
    if(active.size>1){
      unpress();points=[];clear();pinch=true;last=null
      const {x,y,d}=fingers()
      start={scale:zoom||fit,d,anchor:relative(x,y)}
      return
    }
    start={x:e.x,y:e.y,anchor:relative(e.x,e.y),time:Date.now()}
    if(tool.name) {points=[position(e)];trace()}
    else hold=setTimeout(()=>{press=true;compare(true)},380)
  }
  view.onpointermove=e=>{
    if(!active.has(e.pointerId))return
    active.set(e.pointerId,e)
    if(pinch){
      if(active.size>1){
        const {x,y,d}=fingers()
        scaleTo(start.scale*d/start.d,start.anchor,x,y)
      }
      return
    }
    if(points.length){
      if(points.length>=512)points=points.filter((_,i)=>i%2===0)
      points.push(position(e));trace()
    }else{
      if(!start.moved&&Math.hypot(e.x-start.x,e.y-start.y)<6)return
      start.moved=true;last=null;unpress()
      if(zoom)layout(start.anchor,e.x,e.y)
    }
  }
  function end(e,cancelled){
    if(!active.delete(e.pointerId))return
    unpress()
    if(pinch){if(!active.size)pinch=false;return}
    if(!cancelled && points.length) {
      if(points.length===512)points.pop()
      points.push(position(e))
      stroke(tool,points)
    } else if(!cancelled && !start.moved && Date.now()-start.time<250 && Math.hypot(e.x-start.x,e.y-start.y)<6) {
      if(last && Date.now()-last.time<320 && Math.hypot(e.x-last.x,e.y-last.y)<32){
        last=null
        if(zoom)reset()
        else {zoom=1;layout(position(e),e.x,e.y)}
      } else last={x:e.x,y:e.y,time:Date.now()}
    }
    points=[];clear()
  }
  view.onpointerup=e=>end(e,false)
  view.onpointercancel=view.onlostpointercapture=e=>end(e,true)
  return {
    reset,
    visibleRegion() {
      if(!zoom)return null
      const a=frame.getBoundingClientRect(), b=view.getBoundingClientRect()
      if(!a.width||!a.height)return null
      return {nativeWidth,nativeHeight,atNative:zoom>=1,
              left:clamp((b.left-a.left)/a.width),top:clamp((b.top-a.top)/a.height),
              right:clamp((b.right-a.left)/a.width),bottom:clamp((b.bottom-a.top)/a.height)}
    },
    paintDetail({pixels,width,height,x,y,columns,rows}) {
      detail.width=width;detail.height=height
      detail.getContext('2d').putImageData(new ImageData(pixels,width,height),0,0)
      patch={x,y,columns,rows}
      placeDetail()
      detail.hidden=false
    },
    tool(t){
      tool=t
      const hint=el('toolInfo')
      hint.hidden=!t.name
      hint.firstElementChild.textContent=t.part==='source'?'點選取樣位置':t.name==='mask'&&t.kind>=5?'點選取樣區域':names[t.name]
      view.style.cursor=t.name?'crosshair':'default'
      clear()
    },
    paint({pixels,width,height,nativeWidth:w=width,nativeHeight:h=height}) {
      if(canvas.width!==width||canvas.height!==height||w!==nativeWidth||h!==nativeHeight){
        nativeWidth=w;nativeHeight=h
        overlay.width=canvas.width=width
        overlay.height=canvas.height=height
        layout()
      }
      canvas.getContext('2d').putImageData(new ImageData(pixels,width,height),0,0)
      histogram(pixels)
    }
  }
}

function histogram(pixels) {
  const c=el('histogram'),ctx=c.getContext('2d')
  const bins=[new Uint32Array(256),new Uint32Array(256),new Uint32Array(256)]
  const stride=pixels.length>500000?28:4
  for(let i=0;i<pixels.length;i+=stride)for(let k=0;k<3;k++)bins[k][pixels[i+k]]++
  const max=Math.max(1,...bins.flatMap(h=>[...h].slice(2,254)))
  ctx.clearRect(0,0,512,116)
  ctx.globalCompositeOperation='source-over'
  ctx.fillStyle='#9994'
  for(let i=1;i<4;i++)ctx.fillRect(i*128,0,1,116)
  ctx.globalCompositeOperation=document.documentElement.dataset.theme==='light'?'multiply':'screen'
  bins.forEach((h,k)=>{
    ctx.beginPath();ctx.moveTo(0,116)
    h.forEach((v,i)=>ctx.lineTo(2*i,116-110*Math.sqrt(v/max)))
    ctx.lineTo(512,116);ctx.closePath()
    ctx.fillStyle=['#fa6f60b0','#77c696ad','#719fffb0'][k];ctx.fill()
  })
}
