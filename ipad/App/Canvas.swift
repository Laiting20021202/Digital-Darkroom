import SwiftUI

struct WorkCanvas: View {
    @ObservedObject var studio: Studio
    @Binding var zoom: CGFloat
    @State private var offset = CGSize.zero
    @GestureState private var pinch: CGFloat = 1
    @GestureState private var drag: CGSize = .zero
    @State private var stroke: [CGPoint] = []
    @State private var cancel = false
    @State private var targeting: (Int,Double)?
    @State private var holding = false
    private var inspect: Bool { studio.tool.isEmpty }
    private func bounded(_ offset: CGSize, _ frame: CGSize, _ container: CGSize) -> CGSize {
        let w = max(0,(frame.width-container.width)/2)
        let h = max(0,(frame.height-container.height)/2)
        return CGSize(width:min(w,max(-w,offset.width)),height:min(h,max(-h,offset.height)))
    }
    var body: some View {
        GeometryReader { geo in
            let area = geo.size
            ZStack {
                Color(white:0.075)
                if let image = studio.image {
                    let ratio = min(area.width/CGFloat(image.width),area.height/CGFloat(image.height))
                    let mag = min(8,max(1,zoom*pinch))
                    let size = CGSize(width:CGFloat(image.width)*ratio*mag,height:CGFloat(image.height)*ratio*mag)
                    let delta = CGSize(width:offset.width+drag.width,height:offset.height+drag.height)
                    let shift = bounded(delta,size,area)
                    let frame = CGRect(x:(area.width-size.width)/2+shift.width,
                                       y:(area.height-size.height)/2+shift.height,width:size.width,height:size.height)
                    Image(decorative:image,scale:1).resizable().interpolation(.high)
                        .frame(width:size.width,height:size.height).position(x:frame.midX,y:frame.midY)
                    trace(frame).allowsHitTesting(false)
                    if inspect {
                        Color.clear.contentShape(Rectangle())
                            .gesture(DragGesture(minimumDistance:6)
                                .updating($drag) { v,d,_ in d = v.translation }
                                .onEnded { v in
                                    let point = CGSize(width:offset.width+v.translation.width,height:offset.height+v.translation.height)
                                    offset = bounded(point,size,area)
                                })
                            .simultaneousGesture(MagnifyGesture().updating($pinch) { value,p,_ in p = value.magnification }
                                .onEnded { value in zoom = max(1,min(8,zoom*value.magnification)) })
                            .onTapGesture(count:2) { zoom = zoom == 1 ? 2.5 : 1 }
                            .onLongPressGesture(minimumDuration:0.35, maximumDistance:8, perform: {
                                holding = true; studio.comparing = true
                            }, onPressingChanged: { down in
                                if !down && holding { holding = false; studio.comparing = false }
                            })
                    } else {
                        Color.clear.contentShape(Rectangle())
                            .gesture(DragGesture(minimumDistance:0).onChanged { value in
                                guard frame.contains(value.startLocation) else { return }
                                if stroke.isEmpty { stroke = [value.startLocation] }
                                cancel = value.location.y > area.height-40 && value.location.x > area.width-130
                                if stroke.count >= 512 { stroke = stroke.enumerated().compactMap { $0.offset.isMultiple(of:2) ? $0.element : nil } }
                                stroke.append(value.location)
                                if studio.tool.hasPrefix("target.") && !cancel { target(value,frame) }
                            }.onEnded { value in
                                if !cancel && !stroke.isEmpty { commit(frame) }
                                stroke = []; targeting = nil; cancel = false
                            })
                    }
                } else { ProgressView("顯影中").tint(.white).foregroundStyle(.white) }
                if studio.comparing { Text("調整前").badgeStyle().frame(maxHeight:.infinity,alignment:.top).padding() }
                if !stroke.isEmpty && !studio.tool.hasPrefix("target.") {
                    Text("放開取消").padding(10).background(.red.opacity(cancel ? 1 : 0.65),in:Capsule())
                        .foregroundStyle(.white).frame(maxWidth:.infinity,maxHeight:.infinity,alignment:.bottomTrailing)
                        .allowsHitTesting(false)
                }
            }.clipped()
        }
        .onChange(of:zoom) { _,v in if v == 1 { offset = .zero } }
        .onChange(of:studio.current) { _,_ in offset = .zero; zoom = 1 }
        .onChange(of:studio.tool) { _,_ in stroke = []; targeting = nil; cancel = false }
    }
    private func point(_ p: CGPoint,_ rect: CGRect) -> [Double] {
        [Double(min(1,max(0,(p.x-rect.minX)/rect.width))),Double(min(1,max(0,(p.y-rect.minY)/rect.height)))]
    }
    private func target(_ drag: DragGesture.Value,_ rect: CGRect) {
        guard let engine = studio.engine else { return }
        let name = String(studio.tool.dropFirst(7))
        if targeting == nil {
            let q = point(drag.startLocation,rect)
            let i = engine.band(studio.recipe,x:q[0],y:q[1])
            guard i >= 0 else { return }
            targeting = (i,studio.recipe["hsl.\(i).\(name)"])
        }
        if let (i,base) = targeting {
            var r = studio.recipe
            let v = drag.translation
            r["hsl.\(i).\(name)"] = min(100,max(-100,base + Double(abs(v.width)>abs(v.height) ? v.width : -v.height)/1.5))
            studio.edit(r)
        }
    }
    private func commit(_ rect: CGRect) {
        guard let engine = studio.engine, let start = stroke.first, let end = stroke.last else { return }
        var r = studio.recipe
        let p = point(start,rect), q = point(end,rect)
        let name = studio.tool
        if name == "sample" {
            studio.edit(engine.adjusted(r,action:"sample",x:p[0],y:p[1]),separate:true)
            studio.tool = ""; return
        }
        if name == "crop" {
            guard abs(p[0]-q[0]) > 0.015, abs(p[1]-q[1]) > 0.015 else { return }
            let x = r["left"], y = r["top"], w = r["right"]-x, h = r["bottom"]-y
            r["left"] = x+min(p[0],q[0])*w; r["right"] = x+max(p[0],q[0])*w
            r["top"] = y+min(p[1],q[1])*h; r["bottom"] = y+max(p[1],q[1])*h
            zoom = 1; studio.edit(r,separate:true); return
        }
        let a = engine.source(r,x:p[0],y:p[1]), b = engine.source(r,x:q[0],y:q[1])
        let index = studio.selectedMask
        if name == "guided" {
            guard r.guides.count < 4, a != b else { return }
            r.guides.append([a,b])
        } else if name == "source" && r.masks.indices.contains(index) {
            r.masks[index]["sx"] = b[0]; r.masks[index]["sy"] = b[1]
        } else {
            let tools = ["linear","radial","brush","clone","heal","color","luminance"]
            guard let k = tools.firstIndex(of:name.replacingOccurrences(of:"-",with:"")) else { return }
            if k == 0 && a == b || k == 1 && (a[0] == b[0] || a[1] == b[1]) { return }
            var m = BrushMask()
            m["kind"] = Double(k); m["x"] = a[0]; m["y"] = a[1]; m["bx"] = b[0]; m["by"] = b[1]
            m["sx"] = a[0]+(a[0] > 0.5 ? -0.15 : 0.15); m["sy"] = a[1]
            if k == 5 || k == 6 {
                for (channel,value) in engine.sample(x:a[0],y:a[1]).enumerated() { m["sample.\(channel)"] = value }
            }
            if (2...4).contains(k) {
                m.path = stroke.map { pos in
                    let uv = point(pos,rect)
                    return engine.source(r,x:uv[0],y:uv[1])
                }
            }
            if r.masks.indices.contains(index) && k != 3 && k != 4 && ![3.0,4.0].contains(r.masks[index]["kind"]) {
                guard r.masks[index].parts.count < 128 else { studio.message = "此遮色片已達 128 個元件。"; return }
                m["subtract"] = name.hasSuffix("-") ? 1 : 0
                for key in ["radius","flow","feather","range"] { m[key] = r.masks[index][key] }
                r.masks[index].parts.append(m)
            } else {
                guard r.masks.count < 32 else { studio.message = "已達 32 個圖層。"; return }
                r.masks.append(m); studio.selectedMask = r.masks.count-1
            }
        }
        studio.edit(r,separate:true)
    }
    private func trace(_ frame: CGRect) -> some View {
        let recipe = studio.recipe, engine = studio.engine
        let tool = studio.tool, selectedMask = studio.selectedMask, overlay = studio.overlay
        let stroke = self.stroke
        return Canvas { ctx,_ in
            ctx.clip(to:Path(frame))
            func xy(_ coords: [Double]) -> CGPoint {
                guard let engine, coords.count == 2 else { return .zero }
                let uv = engine.output(recipe,x:coords[0],y:coords[1])
                return CGPoint(x:frame.minX+CGFloat(uv[0])*frame.width,y:frame.minY+CGFloat(uv[1])*frame.height)
            }
            func line(_ pts: [CGPoint],_ color: Color,_ width: CGFloat) {
                guard let first = pts.first else { return }
                var path = Path()
                path.move(to:first); path.addLines(pts)
                ctx.stroke(path,with:.color(color),style:StrokeStyle(lineWidth:width,lineCap:.round,lineJoin:.round))
            }
            if tool == "guided" {
                for guide in recipe.guides { line(guide.map(xy),.yellow,2) }
            }
            if recipe.masks.indices.contains(selectedMask) {
                let mask = recipe.masks[selectedMask]
                let removal = [3.0,4.0].contains(mask["kind"])
                if overlay || removal && !tool.isEmpty {
                    for m in [mask]+mask.parts {
                        let c: Color = m["subtract"] == 1 ? .cyan : .orange
                        let a = xy([m["x"],m["y"]]), b = xy([m["bx"],m["by"]])
                        let radius = min(frame.width,frame.height)*CGFloat(m["radius"])
                        if m["kind"] == 1 {
                            let rx = abs(a.x-b.x), ry = abs(a.y-b.y)
                            ctx.stroke(Path(ellipseIn:CGRect(x:a.x-rx,y:a.y-ry,width:2*rx,height:2*ry)),with:.color(c),lineWidth:2)
                        } else if m["kind"] == 0 { line([a,b],c,3) }
                        else if !m.path.isEmpty { line(m.path.map(xy),c.opacity(0.45),2*radius) }
                        else { ctx.fill(Path(ellipseIn:CGRect(x:a.x-7,y:a.y-7,width:14,height:14)),with:.color(c)) }
                        if removal {
                            let source = xy([m["sx"],m["sy"]])
                            line([a,source],.white,1)
                            ctx.stroke(Path(ellipseIn:CGRect(x:source.x-radius,y:source.y-radius,width:radius*2,height:radius*2)),with:.color(.white),lineWidth:2)
                        }
                    }
                }
            }
            if let a = stroke.first, let b = stroke.last {
                if tool == "crop" {
                    let box = CGRect(x:a.x,y:a.y,width:b.x-a.x,height:b.y-a.y).standardized
                    ctx.stroke(Path(box),with:.color(.white),lineWidth:2)
                    for t: CGFloat in [1/3,2/3] {
                        let x = box.minX+box.width*t,y = box.minY+box.height*t
                        line([CGPoint(x:x,y:box.minY),CGPoint(x:x,y:box.maxY)],.white.opacity(0.7),1)
                        line([CGPoint(x:box.minX,y:y),CGPoint(x:box.maxX,y:y)],.white.opacity(0.7),1)
                    }
                } else if tool.hasPrefix("radial") {
                    let rx = abs(b.x-a.x), ry = abs(b.y-a.y)
                    ctx.stroke(Path(ellipseIn:CGRect(x:a.x-rx,y:a.y-ry,width:rx*2,height:ry*2)),with:.color(.white),lineWidth:2)
                } else if tool == "guided" || tool.hasPrefix("linear") { line([a,b],.white,2) }
                else { line(stroke,.orange.opacity(0.65),5) }
            }
        }
    }
}

struct Histogram: View {
    let bins: [Double]
    var body: some View {
        Canvas { ctx,size in
            var chart = Path()
            chart.move(to:CGPoint(x:0,y:size.height))
            for (i,v) in bins.enumerated() {
                chart.addLine(to:CGPoint(x:CGFloat(i)*size.width/127,y:size.height*(1-CGFloat(v))))
            }
            chart.addLine(to:CGPoint(x:size.width,y:size.height))
            chart.closeSubpath()
            ctx.fill(chart,with:.color(.secondary.opacity(0.85)))
        }.frame(height:60).accessibilityLabel("亮度色階分佈圖")
    }
}
