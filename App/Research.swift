import Foundation
import SwiftUI
#if canImport(Charts)
import Charts
#endif


struct Analysis:View {
    let t:Double
    @Binding var metric:Int
    let labels = ["Tracking error","HOSM force X","Thrust","Roll rate","Pitch rate","Yaw rate","Solver time","Frequency"]
    let units = ["cm","N","N","°/s","°/s","°/s","ms","Hz"]
    func value(_ i:Int,_ x:Double)->Double {
        switch i {
        case 0:return errorCM(x)
        case 1:return 1.3*sin(x)+0.4*cos(4*x)
        case 2:return 16+cos(x*2)
        case 3:return 2.94*cos(x*0.42)
        case 4:return 1.95*cos(x*0.65)
        case 5:return 3.4*cos(x*0.2)
        case 6:return 6+0.9*sin(6*x)
        default:return 100+0.7*cos(4*x)
        }
    }
    var body:some View {
        let samples = (0...100).map { t-10+Double($0)/10 }
        let errors = samples.map(errorCM)
        let rms = sqrt(errors.reduce(0.0){ $0+$1*$1 }/101)
        VStack(spacing:12) {
            HStack { Text("Controller").font(.title2.bold()); Spacer(); mono("NMPC  /  10 s",13,ice) }
            HStack {
                mono("RMSE",12,dim)
                mono(num(rms)+" cm",16)
                Spacer()
                mono("MAX",12,dim)
                mono(num(errors.max() ?? 0)+" cm",16,amber)
            }.padding()
            VStack {
                HStack { Text(labels[metric]); Spacer(); mono(num(value(metric,t))+" "+units[metric],16,ice) }
                #if canImport(Charts)
                Chart(0...100,id: \.self) { i in
                    LineMark(x:.value("Seconds",Double(i)/10-10),y:.value(units[metric],value(metric,samples[i]))).foregroundStyle(ice)
                }.frame(height:154)
                #else
                let ys = samples.map { value(metric,$0) }
                let low = ys.min() ?? 0
                let span = max(0.01,(ys.max() ?? 1)-low)
                GeometryReader { g in
                    Path { p in
                        for i in 0...4 {
                            let y = Double(i)*34+8
                            segment(&p,0,y,g.size.width,y)
                        }
                    }.stroke(dim.opacity(0.25))
                    Path { p in
                        for i in 0...100 {
                            let point = CGPoint(x:g.size.width*Double(i)/100,y:144-(ys[i]-low)/span*136)
                            if i == 0 { p.move(to:point) } else { p.addLine(to:point) }
                        }
                    }.stroke(ice,lineWidth:2)
                }.frame(height:154)
                HStack { mono("−10 s",11,dim); Spacer(); mono("NOW",11,dim) }
                #endif
            }.padding().background(panel).clipShape(RoundedRectangle(cornerRadius:18))
            ForEach(0..<8,id: \.self) { i in
                Button { metric = i } label:{
                    HStack {
                        Text(labels[i])
                        Spacer()
                        mono(num(value(i,t))+" "+units[i],14)
                    }.padding(.horizontal,15).frame(height:42).foregroundStyle(metric == i ? ice:.white)
                    .background(metric == i ? ice.opacity(0.16):panel).clipShape(RoundedRectangle(cornerRadius:12))
                }
            }
        }
    }
}
