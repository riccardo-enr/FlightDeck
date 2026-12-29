import Foundation
import SwiftUI
#if os(iOS)
import Charts
#endif

let traceColors = [ice,amber,mint,Color(red:0.76,green:0.56,blue:1)]
struct Trace {
    let name,unit: String
    let points: [Sample]
    var rate: Double? = nil
    var scaleKey: String { unit.isEmpty ? name : unit }

    func read(at time: Double) -> Double? {
        guard let point = points.last(where:{ $0.time <= time+0.001 }),
              time-point.time <= 2 else { return nil }
        return point.value
    }
}

func chip(_ text: String,_ selected: Bool,_ action: @escaping () -> Void) -> some View {
    Button(action:action) {
        Text(text).font(.system(size:13,weight:.semibold))
            .foregroundStyle(selected ? Color.black:dim)
            .frame(maxWidth:.infinity).frame(height:37)
            .background(selected ? ice:panel).clipShape(RoundedRectangle(cornerRadius:10))
    }.buttonStyle(.plain)
}

struct Scope: View {
    let traces: [Trace]
    let end: Double
    @Binding var seconds: Int
    @Binding var lag: Double
    var inspect: () -> Void
    let spans = [5,10,30]
    var cursor: Double { end-lag }
    func scale(_ trace: Trace) -> (Double,Double) {
        let values = traces.filter { $0.scaleKey == trace.scaleKey }.flatMap { $0.points.map { $0.value } }
        let lo = values.min() ?? 0
        let hi = values.max() ?? 1
        return hi == lo ? (lo-0.5,1) : (lo,hi-lo)
    }
    func seek(_ newLag: Double) {
        inspect()
        lag = min(Double(seconds),max(0,newLag))
    }
    var body: some View {
        VStack(spacing:10) {
            HStack(spacing:6) {
                ForEach(spans,id: \.self) { s in
                    chip("\(s)s",s == seconds) { seconds = s; lag = min(lag,Double(s)) }
                }
                chip("‹",false) { seek(lag+0.1) }
                chip("›",false) { seek(lag-0.1) }
                chip("End",false) { lag = 0 }
            }
            VStack(spacing:10) {
                HStack {
                    mono("AUTO SCALE BY UNIT",10,dim)
                    Spacer()
                    mono(lag > 0 ? "−"+num(lag)+" s":"LATEST",12,ice)
                }
                GeometryReader { g in
                    ZStack {
                        Path { p in
                            for j in 0...4 {
                                let y = 6+Double(j)*34
                                segment(&p,0,y,g.size.width,y)
                            }
                            for j in 0...10 {
                                let x = g.size.width*Double(j)/10
                                segment(&p,x,6,x,142)
                            }
                        }.stroke(dim.opacity(0.17),lineWidth:1)
                        #if os(iOS)
                        Chart {
                            ForEach(0..<traces.count,id: \.self) { i in
                                let trace = traces[i]
                                let range = scale(trace)
                                ForEach(trace.points.indices,id: \.self) { j in
                                    let sample = trace.points[j]
                                    LineMark(x:.value("Seconds",sample.time-end),
                                             y:.value("Relative value",(sample.value-range.0)/range.1),
                                             series:.value("Signal",trace.name))
                                        .foregroundStyle(traceColors[i])
                                }
                            }
                        }
                        .chartXScale(domain: -Double(seconds)...0.0)
                        .chartYScale(domain: 0.0...1.0)
                        .chartXAxis(.hidden).chartYAxis(.hidden).chartLegend(.hidden)
                        .frame(height:136)
                        #else
                        ForEach(0..<traces.count,id: \.self) { i in
                            let trace = traces[i]
                            let range = scale(trace)
                            Path { p in
                                var previous: Double?
                                for sample in trace.points {
                                    let x = g.size.width*(1+(sample.time-end)/Double(seconds))
                                    let y = 142-(sample.value-range.0)/range.1*136
                                    let at = CGPoint(x:x,y:y)
                                    if let prev = previous, sample.time-prev <= 2 { p.addLine(to:at) }
                                    else { p.move(to:at) }
                                    previous = sample.time
                                }
                            }.stroke(traceColors[i],lineWidth:2)
                        }
                        #endif
                        let x = g.size.width*(1-lag/Double(seconds))
                        Path { p in segment(&p,x,0,x,148) }.stroke(Color.white.opacity(0.8),lineWidth:1.5)
                        if traces.isEmpty { Text("Select a signal below").foregroundStyle(dim) }
                    }.frame(width:g.size.width,height:148).contentShape(Rectangle())
                    .gesture(DragGesture(minimumDistance:0).onChanged { v in
                        seek(Double(seconds)*(1-v.location.x/max(1,g.size.width)))
                    })
                    #if os(iOS)
                    .simultaneousGesture(MagnifyGesture().onEnded { v in
                        let step = v.magnification > 1 ? -1:1
                        seconds = spans[min(2,max(0,(spans.firstIndex(of:seconds) ?? 1)+step))]
                        lag = min(lag,Double(seconds))
                    })
                    #endif
                }.frame(height:148)
                HStack { mono("−\(seconds) s",11,dim); Spacer(); mono("0 s",11,dim) }
                ForEach(0..<traces.count,id: \.self) { i in
                    let trace = traces[i]
                    HStack {
                        Circle().fill(traceColors[i]).frame(width:8,height:8)
                        Text(trace.name).font(.system(size:13))
                        Spacer()
                        if let rate = trace.rate { mono(num(rate)+" Hz",10,dim) }
                        mono(trace.read(at:cursor).map { num($0)+" "+trace.unit } ?? "—",13,traceColors[i])
                    }
                }
            }.padding(14).background(panel).clipShape(RoundedRectangle(cornerRadius:18))
        }
    }
}

struct Analysis: View {
    let t: Double
    @Binding var paused: Bool
    @Binding var lag: Double
    @Binding var pick: WorkspaceSelection
    @State private var browse = false
    @State private var saved: WorkspaceSelection?
    var traces: [Trace] {
        pick.names.compactMap { name in
            guard let i = DemoSignals.names.firstIndex(of:name) else { return nil }
            let points = (0...pick.seconds*10).map { j -> Sample in
                let time = t-Double(pick.seconds)+Double(j)/10
                return Sample(time:time,value:DemoSignals.value(i,time))
            }
            return Trace(name:name,unit:DemoSignals.units[i],points:points)
        }
    }

    var body: some View {
        let errors = (0...pick.seconds*10).map { errorCM(t-Double($0)/10) }
        let rms = sqrt(errors.reduce(0.0){ $0+$1*$1 }/Double(errors.count))
        VStack(spacing:12) {
            HStack {
                Text("Telemetry Studio").font(.title2.bold())
                Spacer()
                Button(browse ? "Done":"Signals +") { browse.toggle() }.foregroundStyle(ice)
            }
            HStack(spacing:6) {
                ForEach(0..<4,id: \.self) { i in
                    let list = DemoSignals.presets[i].map { DemoSignals.names[$0] }
                    chip(DemoSignals.groups[i],list == pick.names) { pick.names = list }
                }
            }
            Scope(traces:traces,end:t,seconds:$pick.seconds,lag:$lag) { paused = true }
            if browse {
                SignalPicker(keys:DemoSignals.names,selection:pick.names) { pick.toggle($0) }
            } else {
                HStack {
                    mono("TRACKING",10,dim)
                    Spacer()
                    mono("RMS "+num(rms)+" cm",12,ice)
                    Spacer()
                    mono("MAX "+num(errors.max() ?? 0)+" cm",12,amber)
                }.padding(.horizontal,6)
                #if os(iOS)
                LayoutBar(source:"Simulation",selection:$pick)
                    .onChange(of:pick.seconds) { _, s in lag = min(lag,Double(s)) }
                #else
                HStack {
                    chip(saved == nil ? "Save layout":"Update layout",false) { saved = pick }
                    if let saved { chip("Restore",false) { pick = saved; lag = 0 } }
                }
                #endif
                HStack {
                    Text("Position at cursor").font(.headline)
                    Spacer()
                    mono("SIM",11,ice)
                }
                FlightViewer(scene:.simulation(t-lag),live:false)
            }
        }.buttonStyle(.plain)
    }
}

struct SignalPicker: View {
    let keys: [String]
    let selection: [String]
    let toggle: (String) -> Void
    var body: some View {
        VStack(spacing:6) {
            HStack {
                mono("SELECT UP TO FOUR",11,dim)
                Spacer()
                mono("\(selection.count) / 4",12,ice)
            }
            ForEach(keys,id: \.self) { name in
                let index = selection.firstIndex(of:name)
                Button { toggle(name) } label:{
                    HStack {
                        Text(name).font(.system(size:14))
                        Spacer()
                        mono(index == nil ? "+":"✓",15,index.map { traceColors[$0] } ?? dim)
                    }.padding(.horizontal,14).frame(minHeight:42).background(panel).clipShape(RoundedRectangle(cornerRadius:10))
                }.buttonStyle(.plain).disabled(index == nil && selection.count >= 4)
            }
        }
    }
}
