// Keys and defaults follow ipad/Engine/Bridge.cpp and core/image.hpp.
const defaults = {
  film_paper: 1, paper_ev: -.15, film_grain: 24, film_halo: 25, recover: 1, look_amount: 100,
  scale: 100, right: 1, bottom: 1, constrain: 1, optics: 1, blend: 50, radius: 1, headroom: 2,
  'splits.0': 25, 'splits.1': 50, 'splits.2': 75, sharpen_detail: 25, luma_detail: 50,
  color_detail: 50, vig_mid: 50, vig_feather: 50, grain_size: 25, grain_rough: 50,
  glow_threshold: 70, glow_radius: 25
}
const maskDefaults = {radius: .06, feather: .5, flow: 1, range: .18, opacity: 1, enabled: 1, 'color.0': 1, 'color.1': .5}
const tools = {
  light: ['光線', 'M12 1v3m0 16v3M1 12h3m16 0h3M4 4l2 2m12 12 2 2M4 20l2-2M18 6l2-2M17 12a5 5 0 1 1-10 0 5 5 0 1 1 10 0Z'],
  profile: ['底片', 'M4 6h16v15H4ZM8 6V3h8v3M4 9h16M4 18h16M8 11v5m3-5v3'],
  color: ['顏色', 'M17 8A5 5 0 1 1 7 8a5 5 0 1 1 10 0ZM13 15a5 5 0 1 1-10 0 5 5 0 1 1 10 0Zm8 0a5 5 0 1 1-10 0 5 5 0 1 1 10 0Z'],
  curve: ['曲線', 'M3 3v18h18M6 17C16 17 8 6 21 5'],
  effects: ['效果', 'M10 4Q10 13 2 13 10 13 10 22 10 13 18 13 10 13 10 4ZM18 2v6m-3-3h6'],
  details: ['細節', 'M12 3 2 20h20L12 3ZM12 10v7h4Z'],
  optics: ['光學', 'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0ZM7 4l5 8 10 0M7 20l5-8'],
  crop: ['裁切與幾何', 'M6 2v16h16M2 6h16v16M10 14l4-4'],
  mask: ['遮色片', 'M4 6a10 10 0 1 1-2 6m0-4v1M12 7a5 5 0 1 1-5 5 5 5 0 0 1 5-5Z'],
  remove: ['移除', 'M4 13 14 3a2 2 0 0 1 3 0l4 4a2 2 0 0 1 0 3L10 21H7l-4-4a3 3 0 0 1 1-4ZM8 9l7 7M10 21h11'],
  styles: ['精選', 'm2 8 10-5 10 5-10 5ZM2 12l10 5 10-5M2 16l10 5 10-5']
}
const profiles = ['中性','彩色','單色']
const stocks = [
  ['柔光人像 160', 'Portra', '160', 'f7e4cb', 'f9a372', '713d34'],
  ['暖調人像 400', 'Portra', '400', 'ffdfae', 'e96554', '702737'],
  ['暮色人像 800', 'Portra', '800', '4c2f58', 'f29b81', 'ffedce'],
  ['清透人像 400H', 'Pro', '400H', 'e4f0ce', '58cfa0', '174c42'],
  ['金色時光 200', 'Gold', '200', 'ffdc4d', 'f26632', '6b2825'],
  ['活力日常 400', 'UltraMax', '400', '163e82', 'ffad42', 'fff6d8'],
  ['翠綠日常 400', 'Superia', '400', '008465', '8de8b5', 'ffffff'],
  ['清新日光 200', 'C200', '200', 'e3f2d0', '8ccb66', '17493f'],
  ['鮮明風景 100', 'Ektar', '100', '9e192c', 'ff9460', 'fff3d8'],
  ['濃彩風景 50', 'Velvia', '50', '4a1d63', 'e8519a', 'ffe6fd'],
  ['晴空風景 100F', 'Provia', '100F', '184ca1', '41d0d4', 'f3fafb'],
  ['柔和風景 100F', 'Astia', '100F', 'f6e0f1', 'bca5de', '493953'],
  ['霓虹夜色 800T', '800T', '800', '092e40', 'e75e4a', 'bdfaf5'],
  ['日光電影 250D', 'Vision 3', '250D', '112a39', 'fbbb5d', 'ffe4b0'],
  ['鎢絲電影 500T', 'Vision 3', '500T', '182137', '7ad2dc', 'cbe8fc'],
  ['復古電影 64', 'Kodachrome', '64', '78272d', 'ffb347', 'fbe4ac'],
  ['經典銀鹽 400', 'Tri-X', '400', '282928', 'bfc2bf', 'ffedc2'],
  ['街頭黑白 400', 'HP5 Plus', '400', 'f2eee4', '7da68b', '181e20'],
  ['細緻黑白 100', 'Acros', '100', '294044', '95b5b7', 'e3efee'],
  ['高感黑白 3200', 'Delta', '3200', '202028', 'ae9acd', 'e8e4f2'],
]
const profileName = id => profiles[id] || stocks[id - 3]?.[0] || profiles[0]
const maskNames = ['線性漸層','放射狀漸層','筆刷','仿製','修復','顏色範圍','明度範圍']
const lights = [['曝光度','exposure',-5,5,.01],['對比','contrast'],['亮部','highlights'],
  ['陰影','shadows'],['白色','whites'],['黑色','blacks']]
const effects = [['紋理','texture'],['清晰度','clarity'],['去朦朧','dehaze']]
const clamp = (x,lo=0,hi=1) => Math.min(hi,Math.max(lo,x))
function el(parent,tag,cls,text) {
  const node = document.createElement(tag)
  if (cls) node.className = cls
  if (text != null) node.textContent = text
  parent.append(node)
  return node
}
function button(parent,text,click,cls='dc-btn') {
  const b = el(parent,'button',cls,text)
  b.type = 'button'
  b.onclick = click
  return b
}
function icon(parent,key) {
  // Drawn from the fixed path table above, never from photo metadata.
  parent.insertAdjacentHTML('afterbegin','<svg aria-hidden="true" viewBox="0 0 24 24"><path d="'+tools[key][1]+'"/></svg>')
}
function select(parent,title,items,current,pick) {
  const input = el(parent,'select','dc-menu')
  input.setAttribute('aria-label',title)
  for (const [id,label] of items) input.add(new Option(label,id))
  input.value = current
  input.onchange = () => pick(input.value)
  return input
}
function pref(key,fallback) {
  try { return JSON.parse(localStorage.getItem('dd.web.'+key)) ?? fallback } catch { return fallback }
}
function remember(key,val) {
  try { localStorage.setItem('dd.web.'+key,JSON.stringify(val)) } catch { /* Private browsing may limit persistence. */ }
}
function gesture(node,start,move,end) {
  let active = null
  node.onpointerdown = event => {
    if (active !== null || event.button !== 0) return
    event.preventDefault()
    active = event.pointerId
    node.setPointerCapture(active)
    start(event)
  }
  node.onpointermove = event => { if (event.pointerId === active) move(event) }
  node.onpointerup = node.onpointercancel = node.onlostpointercapture = event => {
    if (event.pointerId !== active) return
    active = null
    end()
  }
}

// Same monotone cubic interpolation as core/tone.hpp. Each segment maps
// directly to a cubic Bézier with control points one third of the span in.
function curvePath(points) {
  const slope = []
  for (let i=1; i<points.length; i++) {
    const dx = points[i][0]-points[i-1][0]
    const next = (points[i][1]-points[i-1][1])/dx
    if (i === 1) slope[0] = next
    else {
      const prev = slope[i-1], width = points[i-1][0]-points[i-2][0]
      slope[i-1] = prev*next <= 0 ? 0 : 3*(dx+width)/((2*dx+width)/prev+(dx+2*width)/next)
    }
    slope[i] = next
  }
  const pos = (x,y) => (10+280*x)+' '+(210-200*y)
  let d = 'M'+pos(...points[0])
  for (let i=1; i<points.length; i++) {
    const [a,b] = points[i-1], [x,y] = points[i], h = (x-a)/3
    d += ' C'+pos(a+h,b+slope[i-1]*h)+' '+pos(x-h,y-slope[i]*h)+' '+pos(x,y)
  }
  return d
}

export function createControls(host,{change,action,aspect,isRaw,rawInfo,compareBase}) {
  host.classList.add('dc-host')
  const nav = el(host,'div','dc-nav')
  nav.setAttribute('role','group')
  nav.setAttribute('aria-label','編輯工具')
  const tabs = ['light','color','effects','profile'].map(key=>{
    const b=button(nav,tools[key][0],()=>open(key),'dc-tab')
    icon(b,key)
    b.dataset.page=key
    return b
  })
  const heading=el(nav,'div','dc-heading')
  heading.insertAdjacentHTML('afterbegin','<svg aria-hidden="true" viewBox="0 0 24 24"><path d="M3 6h8m4 0h6M3 12h2m4 0h12M3 18h11m4 0h3M15 6a2 2 0 1 1-4 0 2 2 0 1 1 4 0ZM9 12a2 2 0 1 1-4 0 2 2 0 1 1 4 0ZM18 18a2 2 0 1 1-4 0 2 2 0 1 1 4 0Z"/></svg>')
  el(heading,'span',null,'更多')
  const menu=select(heading,'更多編輯工具',Object.entries(tools).map(([key,[name]])=>[key,name]),'light',open)
  const pane = el(host,'div','dc-pane')
  let baseShown=false, advanced=false
  let page = 'light', recipe = {}, structure, refreshers, maskCount=0
  let channel=0, node=0, parametric=0, colorMode=0, band=0, grade=0
  let group=0, favorites=Number(pref('stars',0)), amount=100
  let tool='', layer=-1, part=0, operation='new', kind=2
  const brush = {radius:.06,feather:.5,flow:1}
  const value = key => recipe[key] ?? defaults[key] ?? 0
  const masks = () => recipe.masks || []
  const isRepair = k => k===3 || k===4
  const layerIDs = () => masks().flatMap((m,i) => isRepair(m.kind)===(page==='remove') ? [i] : [])
  const lightLink = (label,click) => {
    const b=button(pane,label,click,'dc-link')
    el(b,'span','dc-arrow','›').setAttribute('aria-hidden','true')
    return b
  }
  const section = name => el(pane,'h3','dc-subtitle',name)
  const note = text => el(pane,'p','dc-note',text)
  const row = () => el(pane,'div','dc-row')
  const run = (parent,label,name) => button(parent,label,() => action(name,{amount:page==='styles' ? amount : 100}))
  const sliders = specs => specs.forEach(args => dial(...args))
  const globalAccess = {get:value, set(key,v,done) {
    const patch={[key]:v}
    // Switching curves while returning to zero could reverse the first step.
    if(key==='highlights' && isRaw?.() && value('raw_base') &&
       (v*value(key)<=0 || Math.abs(v)>Math.abs(value(key)))) patch.highlight_curve=1
    change(patch,done)
  }, defaults}
  function finishTool() {
    tool=''
    action('tool',{name:''})
    render()
  }
  function resetTool() {
    layer=-1
    part=0
    operation='new'
    finishTool()
  }
  function sendTool() {
    if(tool.startsWith('target.')) action('tool',{name:'target',key:tool.slice(7)})
    else action('tool',{name:tool,kind,index:layer,part:operation,...brush})
  }
  function pickTool(name) {
    tool=tool===name?'':name
    sendTool()
    render()
  }
  function open(key) {
    if (!Object.hasOwn(tools,key)) return
    page=key
    baseShown=false
    advanced=false
    node=0
    resetTool()
    pane.scrollTop=0
    menu.value=page
    for(const b of tabs) b.setAttribute('aria-pressed',b.dataset.page===page)
    heading.classList.toggle('dc-selected',!tabs.some(b=>b.dataset.page===page))
  }
  function mode(parent,label,name) {
    const b=button(parent,label,()=>pickTool(name))
    b.setAttribute('aria-pressed',tool===name)
    return b
  }
  function choices(labels,get,pick,cls='') {
    const parent = el(pane,'div','dc-segments '+cls)
    const items = labels.map((s,i)=>button(parent,s,()=>pick(i),'dc-segment'))
    refreshers.push(()=>items.forEach((b,i)=>b.setAttribute('aria-pressed',get()===i)))
    return items
  }
  function flag(label,key,access=globalAccess,parent=pane) {
    const b=button(parent,label,()=>access.set(key,+!access.get(key),true),'dc-flag')
    b.setAttribute('role','switch')
    el(b,'i').setAttribute('aria-hidden','true')
    refreshers.push(()=>b.setAttribute('aria-checked',!!access.get(key)))
    return b
  }
  // Keep DOM nodes stable during gestures. Only changes to the visible set
  // of controls cause a pane rebuild, never the value of a moving slider.
  function dial(label,key,lo=-100,hi=100,step=1,access=globalAccess,factor=1) {
    const box=el(pane,'div','dc-dial')
    const line=el(box,'div','dc-label')
    el(line,'span',null,label)
    const values=el(box,'div','dc-adjust')
    const read=()=>access.get(key)*factor
    const put=(v,done=true)=>access.set(key,+clamp(v,+range.min,+range.max).toFixed(5)/factor,done)
    const reset=button(line,'',()=>put((access.defaults[key]??0)*factor),'dc-value')
    reset.title='重設'+label
    const minus=button(values,'−',()=>put(read()-step),'dc-step')
    const range=el(values,'input','dc-track')
    const plus=button(values,'＋',()=>put(read()+step),'dc-step')
    minus.setAttribute('aria-label','減少'+label)
    plus.setAttribute('aria-label','增加'+label)
    range.type='range'
    range.step=step
    range.setAttribute('aria-label',label)
    range.dataset.key=key
    range.oninput=()=>put(range.valueAsNumber,false)
    range.onchange=()=>put(range.valueAsNumber)
    const digits=(String(step).split('.')[1]||'').length
    refreshers.push(()=>{
      const min=typeof lo==='function'?lo():lo, max=typeof hi==='function'?hi():hi
      const v=read()
      range.min=min
      range.max=max
      range.value=v
      const pct=x=>100*clamp((x-min)/(max-min||1))+'%'
      const center=clamp(0,min,max)
      range.style.setProperty('--from',pct(Math.min(center,v)))
      range.style.setProperty('--to',pct(Math.max(center,v)))
      reset.textContent=(min<0&&v>0?'+':'')+v.toFixed(digits)
      reset.setAttribute('aria-label',label+' '+reset.textContent+'，點一下重設')
      minus.disabled=v<=min
      plus.disabled=v>=max
    })
    return box
  }
  function drawLight() {
    run(pane,'自動','auto')
    if(isRaw?.()){
      const hint=note('亮部復原已關閉。若燈光偏粉紅，點「自動」可開啟復原並重新測光。')
      refreshers.push(()=>hint.hidden=!!value('recover'))
    }
    sliders(lights)
    icon(lightLink('曲線',()=>open('curve')),'curve')
    const more=lightLink('進階',()=>{
      advanced=!advanced
      render()
      if(advanced) pane.querySelector('[aria-expanded]').scrollIntoView({block:'start'})
    })
    more.prepend(heading.querySelector('svg').cloneNode(true))
    more.setAttribute('aria-expanded',advanced)
    if(!advanced) return
    if(isRaw?.()) {
      flag('RAW 亮部復原','recover')
    }
    flag('HDR','hdr')
    if (value('hdr')) dial('亮部餘裕（EV）','headroom',1,4,.1)
    if(isRaw?.()) {
      flag('RAW 自然顯色','raw_base')
      const info=rawInfo()
      const source=['相機矩陣','DNG 單光源矩陣','DNG 雙光源矩陣'][info.dngProfile||0]
      const wb=['估算白平衡','拍攝白平衡','已套用白平衡'][info.rawWB||0]
      if(value('raw_base')) {
        if(!value('hdr'))
          choices(info.reference?['標準顯色','中性校正','機內顯色']:['標準顯色','中性校正'],
            ()=>info.reference && value('camera_match')?2:value('raw_standard')?0:1,
            i=>change({raw_standard:+(i===0),camera_match:+(i===2)}))
        else section('中性校正')
        note(source+' · '+wb)
      } else note(source+' · '+wb+'。開啟自然顯色可選擇 RAW 底色。')
    }
  }
  function drawProfiles() {
    const current=el(pane,'div','dc-profile-head'), title=el(current,'strong')
    const starCurrent=star(current,()=>value('look'))
    select(current,'底片分類',['全部底片','人像','日常','風景','電影','黑白','最愛'].map((s,i)=>[i,s]),group,v=>{
      group=+v;render();pane.scrollTop=0
    })
    flag('沖印','film_print',globalAccess,current).setAttribute('aria-label','Film Print · 底片沖印')
    const actions=el(pane,'div','dc-row dc-film-actions')
    const compare=button(actions,'比較基礎調色',compareBase)
    button(actions,'移除底片與沖印',()=>{change({look:0,look_amount:100,film_print:0});pane.scrollTop=0})
    const strength=dial('總量','look_amount',0,200)
    refreshers.push(()=>{
      const look=value('look'), printing=value('film_print')
      title.textContent=look?profileName(look):printing?'僅沖印':'無底片'
      starCurrent.hidden=!look
      strength.hidden=look===0||look===2
      actions.hidden=!look&&!printing
      compare.setAttribute('aria-pressed',baseShown)
      compare.textContent=baseShown?'恢復底片效果':'比較基礎調色'
    })
    if(value('film_print')) {
      section('負片調性')
      choices(['柔和日光','暖色日光'],()=>value('film_stock'),film_stock=>change({film_stock}))
      section('相紙')
      choices(['柔調','高反差'],()=>value('film_paper'),film_paper=>change({film_paper}))
      sliders([['底片曝光（EV）','film_ev',-2,2,.05],['相紙曝光（EV）','paper_ev',-1,1,.05],['顆粒','film_grain',0],['光暈','film_halo',0]])
      note('相紙曝光越多，印出的照片越暗。選「中性」可單獨試印。')
    }
    function star(parent,getId) {
      const b=button(parent,'',()=>{
        favorites^=1<<getId()
        remember('stars',favorites)
        if(group===6) render()
        else refresh()
      },'dc-star')
      refreshers.push(()=>{
        const id=getId(), on=!!(favorites & (1<<id))
        b.setAttribute('aria-label',(on?'取消收藏':'收藏')+profileName(id))
        b.setAttribute('aria-pressed',on)
        b.textContent=on?'★':'☆'
      })
      return b
    }
    const setLook=look=>{
      const top=grid.getBoundingClientRect().top
      const amount=value('look_amount')
      change({look,look_amount:!look||(!amount&&look!==value('look'))?100:amount})
      // Do not lose the current row when browsing further down the collection.
      if(pane.scrollTop) pane.scrollTop+=grid.getBoundingClientRect().top-top
    }
    const grid=el(pane,'div','dc-films')
    for(let id=group===6?0:3; id<stocks.length+3; id++) {
      if(group===6?!(favorites & (1<<id)):group&&group!==Math.floor((id-3)/4)+1) continue
      const tile=el(grid,'div','dc-tile')
      const pick=button(tile,'',()=>setLook(id),'dc-stock')
      pick.setAttribute('aria-label',profileName(id))
      refreshers.push(()=>pick.setAttribute('aria-pressed',value('look')===id))
      if(id>=3) {
        const [,name,speed,base,accent,ink]=stocks[id-3]
        const roll=el(pick,'span','dc-roll')
        roll.setAttribute('aria-hidden','true')
        for(const [k,v] of Object.entries({base,accent,ink})) roll.style.setProperty('--film-'+k,'#'+v)
        const paper=el(roll,'span','dc-paper')
        el(paper,'small',null,'DIGITAL DARKROOM')
        el(paper,'b',null,name)
        el(paper,'strong',null,speed)
      }
      el(pick,'span','dc-caption',profileName(id))
      star(tile,()=>id)
    }
    if(!grid.childElementCount) note('點選星號收藏常用描述檔。')
    section('基本描述檔')
    choices(profiles,()=>value('look'),setLook)
    note('選「中性」可保留沖印，移除底片與沖印會保留基礎調色。')
  }
  function drawColors() {
    choices(['基本','混合','分級'],()=>colorMode,i=>{colorMode=i;resetTool()})
    if(colorMode===0) {
      const white=row()
      run(white,'自動白平衡','wb')
      mode(white,'白平衡選擇器','sample')
      if(tool==='sample') note(isRaw?.()?'點選均勻的中性灰區域，避開邊緣和過曝處。':'在相片上點選中性的灰色區域。')
      sliders([['色溫','temperature'],['色調','tint'],['自然飽和度','vibrance'],['飽和度','saturation']])
      flag('黑白','monochrome')
    } else if(colorMode===1) {
      flag('黑白','monochrome')
      const colors=['#fa5d53','#ff9b37','#ffd644','#57b878','#46d2db','#3e81f5','#9965f4','#ed64a6']
      const labels=['紅色','橙色','黃色','綠色','青色','藍色','紫色','洋紅']
      const swatches=choices(labels,()=>band,i=>{band=i;render()},'dc-swatches')
      swatches.forEach((b,i)=>b.style.setProperty('--tone',colors[i]))
      const key='hsl.'+band+'.'
      section(labels[band])
      const names=value('monochrome')?[['明度','luminance']]:[['色相','hue'],['飽和度','saturation'],['明度','luminance']]
      names.forEach(([title,id])=>dial(title,key+id).style.setProperty('--track',colors[band]))
      section('目標調整')
      const targets=row()
      names.forEach(([label,id])=>mode(targets,label,'target.'+id))
      if(tool.startsWith('target.')) note('按住相片中的色彩區域並拖曳。')
      button(pane,'重設此色系',()=>change(Object.fromEntries(names.map(([,k])=>[key+k,0]))))
    } else {
      choices(['陰影','中間調','亮部','全域'],()=>grade,i=>{grade=i;render()})
      const key='grades.'+grade+'.', hue=key+'hue', sat=key+'saturation'
      const wheel=el(pane,'div','dc-wheel'), dot=el(wheel,'i')
      let patch
      const pick=e=>{
        const bounds=wheel.getBoundingClientRect()
        const x=(e.clientX-bounds.left)*2/bounds.width-1, y=1-(e.clientY-bounds.top)*2/bounds.height
        patch={[hue]:Math.round((Math.atan2(y,x)*180/Math.PI+360)%360),[sat]:Math.round(100*clamp(Math.hypot(x,y)))}
        change(patch,false)
      }
      gesture(wheel,pick,pick,()=>change(patch))
      refreshers.push(()=>{
        const a=value(hue)*Math.PI/180, r=value(sat)/2
        dot.style.left=(50+r*Math.cos(a))+'%'
        dot.style.top=(50-r*Math.sin(a))+'%'
      })
      sliders([['色相 °',hue,0,360],['飽和度',sat,0],['明度',key+'luminance']])
      if(grade!==3) sliders([['混合','blend',0],['平衡','balance']])
    }
  }
  function drawCurves() {
    choices(['點曲線','參數型曲線'],()=>parametric,i=>{parametric=i;render()})
    const colors=['var(--ink)','var(--dc-red)','var(--dc-green)','var(--dc-blue)','var(--muted)']
    if(!parametric) choices(['RGB','紅','綠','藍','明度'],()=>channel,i=>{channel=i;node=0;render()})
      .forEach((b,i)=>b.style.color=colors[i])
    const chart=el(pane,'div','dc-chart')
    chart.style.color=colors[parametric?0:channel]
    const points=()=>recipe.points?.[channel]?.length>=2?recipe.points[channel]:[[0,0],[1,1]]
    const breaks=()=>[0,...[0,1,2].map(i=>value('splits.'+i)/100),1]
    function save(p,done=true) {
      const all=Array.from({length:5},(_,i)=>i===channel?p:recipe.points?.[i]||[])
      change({points:all},done)
    }
    const draw=()=>{
      const p=points(), edges=breaks()
      node=Math.min(node,p.length-1)
      const vertical=parametric?edges:[0,.25,.5,.75,1]
      let grid=vertical.map(x=>'M'+(10+280*x)+' 10v200').join('')
      for(let i=0;i<5;i++) grid+='M10 '+(10+50*i)+'h280'
      let d='',dots=''
      if(parametric) {
        for(let x=0;x<=280;x++) {
          let y=x/280
          for(let i=0;i<4;i++) {
            const a=i?(edges[i]+edges[i-1])/2:0, b=i<3?(edges[i+1]+edges[i+2])/2:1
            const t=clamp((y-a)/(b-a))
            y+=.026*value('parametric.'+i)*(b-a)*(t*(1-t))**2
          }
          d+=(x?'L':'M')+(x+10)+' '+(210-200*clamp(y))
        }
      } else {
        d=curvePath(p)
        dots=p.map(([x,y],i)=>'<circle cx="'+(10+280*x)+'" cy="'+(210-200*y)+'" r="'+(i===node?7:4.5)+'"/>').join('')
      }
      chart.innerHTML='<svg viewBox="0 0 300 220" preserveAspectRatio="none" aria-hidden="true"><path class="dc-grid" d="'+grid+'M10 210 290 10"/><path d="'+d+'"/>'+dots+'</svg>'
    }
    refreshers.push(draw)
    const move=(x,y,done)=>{
      const p=points().slice()
      p[node]=[node>0&&node<p.length-1?clamp(x,p[node-1][0]+.004,p[node+1][0]-.004):p[node][0],clamp(y)]
      save(p,done)
    }
    let drag
    gesture(chart,e=>{
      const rect=chart.getBoundingClientRect(), w=rect.width*280/300, h=rect.height*200/220
      const u=clamp((e.clientX-rect.left-rect.width/30)/w), v=clamp(1-(e.clientY-rect.top-rect.height/22)/h)
      const p=points().slice()
      drag={x:e.clientX,y:e.clientY,w,h}
      if(parametric) {
        const zone=breaks().slice(1,4).filter(x=>x<=u).length
        drag.key='parametric.'+zone
        drag.origin=value(drag.key)
        return
      }
      let i=-1, nearest=18
      p.forEach(([a,b],j)=>{
        const d=Math.hypot((a-u)*w,(b-v)*h)
        if(d<nearest) { i=j;nearest=d }
      })
      if(i<0) {
        i=p.findIndex(([x])=>x>=u)
        if(p.length>=16||i<1||u-p[i-1][0]<.004||p[i][0]-u<.004) { drag=null;return }
        p.splice(i,0,[u,v])
        node=i
        drag.dirty=true
        save(p,false)
      }
      node=i
      drag.origin=p[node]
      refresh()
    },e=>{
      if(!drag) return
      const {x,y,w,h,key,origin}=drag
      drag.dirty=true
      if(key) change({[key]:clamp(Math.round(origin+y-e.clientY),-100,100)},false)
      else move(origin[0]+(e.clientX-x)/w,origin[1]+(y-e.clientY)/h,false)
    },()=>{
      if(!drag?.dirty) return
      if(drag.key) change({[drag.key]:value(drag.key)})
      else save(points())
    })
    if(parametric) {
      note('上下拖曳調整四個區域的明暗。')
      ;['陰影','暗部','光線','亮部'].forEach((s,i)=>dial(s,'parametric.'+i))
      ;['陰影分界','中間調分界','亮部分界'].forEach((s,i)=>dial(s,'splits.'+i,()=>breaks()[i]*100+1,()=>breaks()[i+2]*100-1))
    } else {
      note('點一下新增控制點，拖曳可調整位置。')
      const bar=row()
      const del=button(bar,'刪除點',()=>{
        const p=points().slice()
        p.splice(node,1)
        node--
        save(p)
      })
      button(bar,'重設此色版',()=>{node=0;save([])})
      const access={
        get:k=>points()[node][k],
        set:(k,v,done)=>{const [x,y]=points()[node];move(k?x:v,k?v:y,done)},
        get defaults(){return {0:points()[node][0],1:points()[node][0]}}
      }
      const pos=dial('輸入 %',0,0,100,.1,access,100)
      dial('輸出 %',1,0,100,.1,access,100)
      refreshers.push(()=>{del.disabled=pos.hidden=node===0||node===points().length-1})
    }
  }
  function drawEffects() {
    sliders(effects)
    section('暈映')
    sliders([['總量','vignette'],['中點','vig_mid',0],['圓度','vig_round'],['羽化','vig_feather',0],['亮部保護','vig_protect',0]])
    section('顆粒')
    sliders([['總量','grain',0],['大小','grain_size',0],['粗糙度','grain_rough',0]])
    section('光暈')
    sliders([['總量','glow',0],['亮度門檻','glow_threshold',0],['擴散範圍','glow_radius',0],['暖度','glow_warmth'],['方向性','glow_direction']])
  }
  function drawDetails() {
    sliders([['銳化','sharpening',0],['半徑','radius',.5,3,.1],['銳化細節','sharpen_detail',0],['遮色片','masking',0]])
    section('明度')
    sliders([['雜訊減少','denoise',0],['明度細節','luma_detail',0],['明度對比','luma_contrast',0]])
    section('色彩')
    sliders([['色彩雜訊減少','color_noise',0],['色彩細節','color_detail',0],['色彩平滑度','color_smooth',0]])
  }
  function drawOptics() {
    flag('啟用鏡頭校正','optics')
    run(pane,'分析並移除色差','aberration')
    sliders([['紅色通道位移','ca_red'],['藍色通道位移','ca_blue'],['移除紫綠邊','defringe',0],['扭曲','distortion'],['鏡頭邊緣亮度','shading']])
    const saved=pref('lenses',[])
    const keys=['optics','ca_red','ca_blue','defringe','distortion','shading']
    const store=()=>{remember('lenses',saved);render()}
    button(pane,'儲存鏡頭校正檔',()=>{saved.push(Object.fromEntries(keys.map(k=>[k,value(k)])));store()})
    saved.forEach((lens,i)=>{
      const bar=row()
      button(bar,'鏡頭校正檔 '+(i+1),()=>change(Object.fromEntries(keys.map(k=>[k,lens[k]]))))
      button(bar,'刪除',()=>{saved.splice(i,1);store()})
    })
  }
  function drawCrop() {
    const rotate=row()
    run(rotate,'向左旋轉','rotateLeft')
    run(rotate,'向右旋轉','rotateRight')
    flag('水平翻轉','flip_x')
    flag('垂直翻轉','flip_y')
    mode(pane,'在相片上拖曳裁切','crop')
    if(aspect?.()>0) {
      const sizes=['1 × 1','3 × 2','2 × 3','4 × 5','5 × 4','16 × 9','9 × 16']
      const selector=select(pane,'置中裁切',[['','依比例置中裁切'],...sizes.map(s=>[s,s])],'',s=>{
        if(!s) return
        const [w,h]=s.split(' × ').map(Number)
        const r=(w/h)/(value('turns')%2 ? 1/aspect() : aspect())
        const left=(1-Math.min(1,r))/2, top=(1-Math.min(1,1/r))/2
        selector.value=''
        change({left,top,right:1-left,bottom:1-top})
      })
    }
    for(const [a,b,x,y] of [['左緣','右緣','left','right'],['上緣','下緣','top','bottom']]) {
      dial(a+' %',x,0,()=>Math.max(0,Math.floor(1000*value(y)-1)/10),.1,globalAccess,100)
      dial(b+' %',y,()=>Math.min(100,Math.ceil(1000*value(x)+1)/10),100,.1,globalAccess,100)
    }
    button(pane,'重設裁切',()=>change({left:0,top:0,right:1,bottom:1}))
    section('幾何')
    const bar=row()
    for(const [name,id] of [['自動','upright'],['水平','level'],['垂直','vertical'],['完整','full']]) run(bar,name,id)
    mode(pane,'引導式','guide')
    const n=recipe.guides?.length||0
    if(n||tool==='guide') {
      note('沿建物邊緣畫 2 至 4 條線。已畫 '+n+' 條。')
      const guide=row()
      button(guide,'清除參考線',()=>change({guides:[]}))
      run(guide,'套用','guided').disabled=n<2||n>4
    }
    sliders([['拉直 °','angle',-45,45,.1],['垂直','vertical'],['水平','horizontal'],['外觀比例','aspect'],['縮放','scale',50,200],['水平位移','shift_x'],['垂直位移','shift_y']])
    flag('限制裁切','constrain')
  }
  function drawMasks() {
    const repair=page==='remove', ids=layerIDs(), has=ids.includes(layer)
    const bar=row()
    function choose(i) {
      layer=i
      part=0
      operation=i===-1?'new':'add'
      kind=repair?4:2
      tool=i===-1?'mask':''
      sendTool()
      render()
      pane.scrollTop=0
    }
    button(bar,'新增',()=>choose(-1)).disabled=masks().length>=32
    button(bar,'檢視相片',()=>{tool='';sendTool();render()})
    if(ids.length) {
      select(pane,'圖層',[[-1,'新增圖層'],...ids.map(i=>[i,(i+1)+' · '+maskNames[masks()[i].kind]])],layer,v=>choose(+v))
    }
    if(has&&!repair) choices(['新增至','減去'],()=>+(operation==='subtract'),i=>{
      operation=i?'subtract':'add'
      tool='mask'
      sendTool()
      render()
    })
    const buttons=el(pane,'div','dc-tools')
    for(const k of repair?[4,3]:[2,0,1,5,6]) {
      const selected=tool==='mask'&&operation!=='source'&&kind===k
      const b=button(buttons,maskNames[k],()=>{
        tool=selected?'':'mask'
        kind=k
        if(!has||repair) operation='new'
        sendTool()
        render()
      })
      b.disabled=(!has||repair)&&masks().length>=32
      b.setAttribute('aria-pressed',selected)
    }
    if(repair&&has) {
      const b=button(pane,'指定來源',()=>{
        tool=tool==='mask'&&operation==='source'?'':'mask'
        operation='source'
        sendTool()
        render()
      })
      b.setAttribute('aria-pressed',tool==='mask'&&operation==='source')
    }
    if(tool==='mask') {
      note(operation==='source'?'點一下相片設定取樣來源。':kind>=5?'點選要調整的區域，再微調範圍。':'在相片上拖曳繪製，完成後可調整參數。')
      if([2,3,4].includes(kind)&&operation!=='source') {
        const editBrush={get:k=>brush[k],set:(k,v)=>{brush[k]=v;sendTool();refresh()},defaults:maskDefaults}
        dial('筆刷大小 %','radius',.2,50,.1,editBrush,100)
        dial('筆刷羽化 %','feather',0,100,1,editBrush,100)
        if(kind===2) dial('筆刷流量 %','flow',0,100,1,editBrush,100)
      }
    }
    if(!has) return
    const current=()=>masks()[layer]
    function patchLayer(patch,done=true) {
      const all=masks().slice()
      all[layer]={...all[layer],...patch}
      change({masks:all},done)
    }
    const access={
      defaults:maskDefaults,
      get:k=>current()[k]??maskDefaults[k]??0,
      set:(k,v,done)=>patchLayer({[k]:v},done)
    }
    section('圖層 '+(layer+1)+' · '+maskNames[current().kind])
    flag('啟用','enabled',access)
    if(!repair) flag('反轉','invert',access)
    const children=()=>current().parts||[]
    const shape=()=>children()[part-1]||current()
    if(children().length) {
      select(pane,'遮色片元件',[[0,'主元件'],...children().map((p,i)=>[i+1,(p.subtract?'減去':'新增')+' · '+maskNames[p.kind]+' '+(i+1)])],part,v=>{part=+v;render()})
      if(part) button(pane,'刪除此元件',()=>{
        const parts=children().slice()
        parts.splice(part-1,1)
        part=0
        patchLayer({parts})
      })
    }
    const shapeAccess={
      defaults:maskDefaults,
      get:k=>shape()[k]??maskDefaults[k]??0,
      set:(k,v,done)=>{
        if(!part) return access.set(k,v,done)
        const parts=children().slice()
        parts[part-1]={...shape(),[k]:v}
        patchLayer({parts},done)
      }
    }
    const pct=(label,key,min=0,max=100,step=.1)=>dial(label+' %',key,min,max,step,shapeAccess,100)
    const k=shape().kind
    if([2,3,4].includes(k)) pct('大小（半徑）','radius',.2,50)
    pct('羽化','feather',0,100,1)
    if(k===2) pct('流量','flow',0,100,1)
    if(k===1) dial('旋轉 °','angle',-180,180,1,shapeAccess)
    if(k>=5) pct('範圍','range',.1)
    if(repair) { pct('來源 X','sx');pct('來源 Y','sy') }
    if(k===0||k===1) {
      pct('位置 X','x');pct('位置 Y','y')
      pct('終點 X','bx');pct('終點 Y','by')
    }
    dial('不透明度 %','opacity',0,100,1,access,100)
    if(!repair) {
      const local=specs=>specs.forEach(([label,key,lo,hi,step])=>dial(label,key,lo,hi,step,access))
      section('光線')
      local(lights)
      section('顏色')
      local([['色溫','temperature'],['色調','tint'],['飽和度','saturation'],['色相 °','hue',-180,180]])
      const line=el(pane,'label','dc-label','顏色')
      const color=el(line,'input','dc-color')
      color.type='color'
      refreshers.push(()=>{
        color.value='#'+[0,1,2].map(i=>Math.round(255*access.get('color.'+i)).toString(16).padStart(2,'0')).join('')
      })
      color.onchange=()=>{
        const rgb={'color_amount':access.get('color_amount')||20}
        for(let i=0;i<3;i++) rgb['color.'+i]=parseInt(color.value.slice(1+i*2,3+i*2),16)/255
        patchLayer(rgb)
      }
      local([['顏色總量','color_amount',0]])
      section('效果')
      local(effects)
      section('細節')
      local([['銳利度','sharpness'],['雜訊','noise',0],['摩爾紋','moire',0],['修飾外緣','fringe',0]])
    }
    button(pane,'刪除圖層',()=>{
      const all=masks().slice()
      all.splice(layer,1)
      resetTool()
      change({masks:all})
    },'dc-btn dc-delete')
  }
  function drawStyles() {
    dial('套用總量','amount',0,100,1,{get:()=>amount,set:(_,v)=>{amount=v;refresh()},defaults:{amount:100}})
    run(pane,'自然增強','natural')
    const list=['清透日光','暖調底片','青橙暮色','薄霧森林','柔光人像','銀鹽黑白']
    list.forEach((s,i)=>run(pane,s,'style'+i))
  }
  const panels={light:drawLight,profile:drawProfiles,color:drawColors,curve:drawCurves,effects:drawEffects,
    details:drawDetails,optics:drawOptics,crop:drawCrop,mask:drawMasks,remove:drawMasks,styles:drawStyles}
  function layout() {
    if(page==='profile') return value('film_print')
    if(page==='light') return [!!isRaw?.(),rawInfo?.()?.reference,rawInfo?.()?.dngProfile,rawInfo?.()?.rawWB,value('raw_base'),value('hdr')].join('/')
    if(page==='color') return value('monochrome')
    if(page==='crop') return (recipe.guides?.length||0)+'/'+!!aspect?.()
    if(page==='mask'||page==='remove') return masks().map(m=>m.kind+':'+(m.parts||[]).map(p=>p.kind+(p.subtract?'-':'+')).join('')).join('/')
    return ''
  }
  function refresh() {
    tabs[3].classList.toggle('dc-applied',!!(value('look')||value('film_print')))
    refreshers.forEach(f=>f())
  }
  function render() {
    const scroll=pane.scrollTop
    const active=document.activeElement
    const restoreFocus=pane.contains(active)&&active.matches(':focus-visible')
    structure=layout()
    pane.dataset.page=page
    refreshers=[]
    pane.replaceChildren()
    if(!tabs.some(b=>b.dataset.page===page)) section(tools[page][0])
    panels[page]()
    refresh()
    if(restoreFocus) {
      const replacement=[...pane.querySelectorAll('button,select,input')].find(e=>
        e.tagName===active.tagName&&e.getAttribute('aria-label')===active.getAttribute('aria-label')&&e.textContent===active.textContent)
      ;(replacement||menu).focus({preventScroll:true})
    }
    pane.scrollTop=scroll
  }
  function setBand(i) {
    if(Number.isInteger(i)&&i>=0&&i<8&&i!==band) {
      band=i
      if(page==='color'&&colorMode===1) render()
    }
  }
  function update(next) {
    const oldCount=maskCount
    recipe=next||{}
    maskCount=masks().length
    if(value('monochrome')&&['target.hue','target.saturation'].includes(tool)) {
      tool=''
      sendTool()
    }
    if(page==='mask'||page==='remove') {
      const ids=layerIDs()
      if(masks().length>oldCount&&ids.includes(masks().length-1)) {
        layer=masks().length-1
        operation=page==='remove'?'new':'add'
        part=0
        sendTool()
      } else if(layer!==-1&&!ids.includes(layer)) {
        return resetTool()
      }
      if(part>(masks()[layer]?.parts?.length||0)) part=0
    }
    if(layout()!==structure) render()
    else refresh()
  }
  tabs.forEach(b=>b.setAttribute('aria-pressed',b.dataset.page==='light'))
  render()
  function comparingBase(on) {
    if(baseShown!==on) {baseShown=on;refresh()}
  }
  return {update,open,resetTool,finishTool,setBand,comparingBase}
}
