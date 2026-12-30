#if os(iOS)
import SwiftUI
import FlightDeckCore

struct CompareScreen: View {
    @ObservedObject var book: LogBook
    let openSources: () -> Void
    @State private var a: Replay.ID?
    @State private var b: Replay.ID?

    var body: some View {
        if book.replays.count < 2 {
            Notice(title:"Compare two flights",
                   detail:"Open two logs that followed the same reference. FlightDeck lines them up and measures which one tracked it better.",
                   action:"Open logs",run:openSources)
        } else {
            let first = find(a) ?? book.replay ?? book.replays[0]
            let second = find(b).flatMap { $0 === first ? nil:$0 } ?? book.replays.last { $0 !== first }!
            ScrollView {
                VStack(alignment:.leading,spacing:14) {
                    choice("A",ice,first) { a = $0 }
                    choice("B",amber,second) { b = $0 }
                    ComparisonResult(first:first,second:second)
                }.padding(.horizontal,16).padding(.bottom,20)
            }
        }
    }

    private func find(_ id: Replay.ID?) -> Replay? { book.replays.first { $0.id == id } }

    private func choice(_ letter: String,_ tint: Color,_ chosen: Replay,_ pick: @escaping (Replay.ID) -> Void) -> some View {
        Menu {
            ForEach(book.replays) { replay in Button(replay.run.name) { pick(replay.id) } }
        } label: {
            HStack(spacing:10) {
                Text(letter).font(.system(size:14,weight:.bold)).foregroundStyle(back)
                    .frame(width:26,height:26).background(tint).clipShape(RoundedRectangle(cornerRadius:6))
                Text(chosen.run.name).foregroundStyle(.white).lineLimit(1).truncationMode(.middle)
                Spacer()
                Text("▾").foregroundStyle(dim)
            }.padding(.horizontal,10).frame(height:46).background(panel).clipShape(RoundedRectangle(cornerRadius:10))
        }.accessibilityLabel("Flight "+letter+": "+chosen.run.name)
    }
}

private struct ComparisonResult: View {
    @ObservedObject var first: Replay
    @ObservedObject var second: Replay
    private var from: Double { max(first.run.start,first.from) }

    var body: some View {
        let outcome = Result { try first.run.match(from:from,to:first.end,with:second.run) }
        VStack(alignment:.leading,spacing:14) {
            switch outcome {
            case .success(let match):
                Text(headline(match)).font(.title3.bold())
                label(summary(match),13)
                table(match)
                chart(match)
            case .failure(let error):
                Text(error.localizedDescription).font(.title3.bold()).foregroundStyle(amber)
                label("Compares the part of A shown in Signals, "+span(from,first)+" to "+span(first.end,first)+".",13)
            }
            HStack(spacing:6) {
                ForEach([5,10,30],id: \.self) { s in chip("\(s) s",first.seconds == s) { first.seconds = s } }
            }
        }
    }

    private func span(_ t: Double,_ replay: Replay) -> String { clock(t-replay.run.start) }

    private func headline(_ m: FlightLog.Match) -> String {
        let x = m.a.rmse, y = m.b.rmse
        guard x.isFinite, y.isFinite else { return "Matched, but there is no tracking error to compare" }
        if abs(x-y) < 0.05 { return "Both flights track equally well" }
        return (x < y ? "A":"B")+" tracks better: "+num(min(x,y))+" cm RMSE against "+num(max(x,y))+" cm"
    }

    private func summary(_ m: FlightLog.Match) -> String {
        "\(span(from,first)) to \(span(first.end,first)) in A, from \(span(from+m.offset,second)) in B. The references differ by \(num(m.residual*100)) cm on average."
    }

    private func table(_ m: FlightLog.Match) -> some View {
        let rows: [(String,Double,Double)] = [
            ("RMSE",m.a.rmse,m.b.rmse), ("Horizontal",m.a.rmseXY,m.b.rmseXY),
            ("Vertical",m.a.rmseZ,m.b.rmseZ), ("Peak",m.a.peak,m.b.peak)]
        return VStack(spacing:0) {
            HStack {
                label("Error, cm",13)
                Spacer()
                cell("A",ice)
                cell("B",amber)
                cell("B − A",dim)
            }.frame(height:34)
            ForEach(rows.indices,id: \.self) { i in
                Rectangle().fill(line).frame(height:1)
                row(rows[i].0,rows[i].1,rows[i].2)
            }
        }.padding(.horizontal,14).padding(.vertical,4).background(panel).clipShape(RoundedRectangle(cornerRadius:16))
    }

    private func row(_ title: String,_ x: Double,_ y: Double) -> some View {
        let change = y-x
        let same = !change.isFinite || abs(change) < 0.05
        return HStack {
            Text(title).font(.system(size:15))
            Spacer()
            cell(num(x),.white)
            cell(num(y),.white)
            cell(same ? "0.0":(change > 0 ? "+":"")+num(change),same ? dim:(change < 0 ? mint:Color(red:1,green:0.42,blue:0.38)))
        }.frame(height:42)
    }

    private func cell(_ text: String,_ color: Color) -> some View {
        mono(text,14,color).frame(width:66,alignment:.trailing)
    }

    private func chart(_ m: FlightLog.Match) -> some View {
        let curves = [first.run.curve(0,from:from,to:first.end).map { ($0.time-from,$0.value) },
                      second.run.curve(0,from:from+m.offset,to:first.end+m.offset).map { ($0.time-from-m.offset,$0.value) }]
        let top = max(1,curves.joined().map { $0.1 }.max() ?? 1)
        let length = max(0.001,first.end-from)
        return VStack(alignment:.leading,spacing:8) {
            HStack {
                label("Tracking error, cm",13)
                Spacer()
                mono("top "+num(top),11,dim)
            }
            GeometryReader { g in
                let w = Double(g.size.width), h = Double(g.size.height)
                ForEach(0..<2,id: \.self) { i in
                    Path { p in
                        for (j,point) in curves[i].enumerated() {
                            let at = CGPoint(x:point.0/length*w,y:h-point.1/top*h)
                            if j == 0 { p.move(to:at) } else { p.addLine(to:at) }
                        }
                    }.stroke(i == 0 ? ice:amber,lineWidth:1.6)
                }
                Path { p in segment(&p,0,h,w,h) }.stroke(line,lineWidth:1)
            }.frame(height:150)
            HStack { mono("0 s",11,dim); Spacer(); mono(num(length)+" s",11,dim) }
        }.padding(14).background(panel).clipShape(RoundedRectangle(cornerRadius:16))
    }
}
#endif
