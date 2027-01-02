const el=id=>document.getElementById(id)
const clamp=(v,lo=0,hi=1)=>Math.max(lo,Math.min(hi,v))
const names={target:'在相片上拖曳調整選取色彩',sample:'點選中性灰或白色',crop:'拖曳框選裁切範圍',guide:'沿水平或垂直邊緣拖曳',mask:'在相片上繪製範圍'}
export function attachCanvas({stroke,compare,finish,viewChanged}) {
  const view=el('viewport'), frame=el('frame'), canvas=el('image'), overlay=el('overlay')
  const ctx=overlay.getContext('2d'), active=new Map()
  let tool={}, zoom=1, dx=0,dy=0,start,points=[],hold,last=0,press=false,pinch=false
  const distance=()=>{
    const [a,b]=active.values()
    return Math.hypot(b.x-a.x,b.y-a.y)
  }
  function layout() {
    const margin=view.clientWidth<650?12:24
    const scale=Math.min((view.clientWidth-margin*2)/canvas.width,(view.clientHeight-margin*2)/canvas.height)
    const w=canvas.width*scale*zoom, h=canvas.height*scale*zoom
    const boundX=Math.max(0,(w-view.clientWidth)/2+margin)
    const boundY=Math.max(0,(h-view.clientHeight)/2+margin)
    dx=clamp(dx,-boundX,boundX); dy=clamp(dy,-boundY,boundY)
    Object.assign(frame.style,{width:w+'px',height:h+'px',transform:'translate('+dx+'px,'+dy+'px)'})
    el('fit').textContent=zoom===1?'符合':Math.round(zoom*100)+'%'
    el('reduce').disabled=zoom===1
    el('enlarge').disabled=zoom===8
    viewChanged()
  }
  function scaleTo(v){zoom=clamp(v,1,8);layout()}
  function position(e) {
    const rect=frame.getBoundingClientRect()
    return [clamp((e.clientX-rect.x)/rect.width),clamp((e.clientY-rect.y)/rect.height)]
  }
  function reset(){dx=dy=0;scaleTo(1)}
  new ResizeObserver(layout).observe(view)
  el('reduce').onclick=()=>scaleTo(zoom/1.5)
  el('enlarge').onclick=()=>scaleTo(zoom*1.5)
  el('fit').onclick=reset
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
  view.onpointerdown=e=>{
    if(e.target.closest('button')||e.button!==0)return
    view.setPointerCapture(e.pointerId)
    active.set(e.pointerId,e)
    if(active.size>1){
      unpress();points=[];clear();pinch=true
      start={scale:zoom,d:Math.max(1,distance())}
      return
    }
    start={x:e.x,y:e.y,dx,dy,time:Date.now()}
    if(tool.name) {points=[position(e)];trace()}
    else hold=setTimeout(()=>{press=true;compare(true)},380)
  }
  view.onpointermove=e=>{
    if(!active.has(e.pointerId))return
    active.set(e.pointerId,e)
    if(pinch){if(active.size>1)scaleTo(start.scale*distance()/start.d);return}
    if(points.length){
      if(points.length>=512)points=points.filter((_,i)=>i%2===0)
      points.push(position(e));trace()
    }else{
      if(Math.hypot(e.x-start.x,e.y-start.y)>6)unpress()
      dx=start.dx+e.x-start.x;dy=start.dy+e.y-start.y;layout()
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
    } else if(!cancelled && Date.now()-start.time<250 && Math.hypot(e.x-start.x,e.y-start.y)<6) {
      if(Date.now()-last<300){scaleTo(zoom===1?2:1);last=0}
      else last=Date.now()
    }
    points=[];clear()
  }
  view.onpointerup=e=>end(e,false)
  view.onpointercancel=e=>end(e,true)
  return {
    reset,
    visibleRegion() {
      if(zoom<=1)return null
      const a=frame.getBoundingClientRect(), b=view.getBoundingClientRect()
      if(!a.width||!a.height)return null
      return {left:clamp((b.left-a.left)/a.width),top:clamp((b.top-a.top)/a.height),
              right:clamp((b.right-a.left)/a.width),bottom:clamp((b.bottom-a.top)/a.height)}
    },
    paintDetail({pixels,width,height,x,y,columns,rows}) {
      const detail=el('detailImage')
      detail.width=width;detail.height=height
      detail.getContext('2d').putImageData(new ImageData(pixels,width,height),0,0)
      Object.assign(detail.style,{left:100*x/columns+'%',top:100*y/rows+'%',
                                  width:100*width/columns+'%',height:100*height/rows+'%'})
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
    paint({pixels,width,height}) {
      if(canvas.width!==width||canvas.height!==height){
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
