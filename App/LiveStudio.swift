#if os(iOS)
import SwiftUI
import SwiftData

@Model
final class StudioLayout {
    var source: String
    var title: String
    var names: [String]
    var units: [String]
    var seconds: Int

    init(_ source: String, _ title: String, _ selection: WorkspaceSelection) {
        self.source = source
        self.title = title
        names = selection.names
        units = selection.names.map { selection.units[$0] ?? "" }
        seconds = selection.seconds
    }
}

struct LayoutBar: View {
    let source: String
    @Binding var selection: WorkspaceSelection
    @Environment(\.modelContext) private var context
    @Query(sort:\StudioLayout.title) private var layouts: [StudioLayout]
    @State private var title = ""
    @State private var message = ""
    var body: some View {
        VStack {
            HStack {
                TextField("Layout name",text:$title).textFieldStyle(.roundedBorder)
                Button("Save") {
                    let name = title.trimmingCharacters(in:.whitespacesAndNewlines)
                    guard !name.isEmpty else { return }
                    for old in layouts where old.source == source && old.title == name { context.delete(old) }
                    context.insert(StudioLayout(source,name,selection))
                    do { try context.save(); message = "Saved "+name }
                    catch { context.rollback(); message = error.localizedDescription }
                }.disabled(title.isEmpty || selection.names.isEmpty)
                Menu("Load") {
                    ForEach(layouts.filter { $0.source == source }) { item in
                        Button(item.title) {
                            title = item.title
                            var restored = WorkspaceSelection(names:item.names,seconds:item.seconds)
                            for (name,unit) in zip(item.names,item.units) { restored.units[name] = unit }
                            selection = restored
                            message = "Loaded "+item.title
                        }
                    }
                }
            }.foregroundStyle(ice)
            if !message.isEmpty { Text(message).font(.caption).foregroundStyle(dim) }
        }
    }
}

struct LiveStudio: View {
    let source: String
    let log: SignalLog
    let keys: [String]
    var subscribe: ([String]) -> Void = { _ in }
    @State private var pick = WorkspaceSelection(names:[])
    @State private var frozen: SignalLog?
    @State private var lag = 0.0
    @State private var search = ""
    @State private var browsing = true
    @State private var limit = 30
    private var data: SignalLog { frozen ?? log }
    private var filtered: [String] {
        search.isEmpty ? keys : keys.filter { $0.localizedCaseInsensitiveContains(search) }
    }
    private var traces: [Trace] {
        pick.names.map { key in
            Trace(name:key,unit:pick.units[key] ?? "",
                  points:data.window(key,end:data.now,seconds:Double(pick.seconds)),
                  rate:data.frequency(key))
        }
    }
    var body: some View {
        VStack(spacing:12) {
            HStack {
                Text("Telemetry Studio").font(.headline)
                Spacer()
                Button(frozen == nil ? "Freeze":"Resume") {
                    if frozen == nil { frozen = log } else { frozen = nil; lag = 0 }
                }.foregroundStyle(frozen == nil ? ice:amber)
            }
            if frozen != nil { mono("FROZEN  /  RECEIVER ACTIVE",11,amber) }
            Scope(traces:traces,end:data.now,seconds:$pick.seconds,lag:$lag) {
                if frozen == nil { frozen = log }
            }
            if let frozen {
                if let scene = frozen.scene(at:frozen.now-lag) {
                    mono("POSITION AT CURSOR",11,amber)
                    FlightViewer(scene:scene,live:true)
                } else {
                    Text("No recent pose at this time").font(.caption).foregroundStyle(dim)
                }
            }
            ForEach(pick.names,id:\.self) { key in
                HStack {
                    Button("Remove") { pick.toggle(key) }
                    Text(key).font(.caption)
                    Spacer()
                    TextField("Unit",text:Binding(get:{ pick.units[key] ?? "" },
                                                  set:{ pick.units[key] = $0 }))
                        .textFieldStyle(.roundedBorder).frame(width:68)
                }
                if !keys.contains(key) { Text("Unavailable").foregroundStyle(amber) }
            }
            LayoutBar(source:source,selection:$pick)
            Button(browsing ? "Hide signals":"Browse signals") { browsing.toggle() }.foregroundStyle(ice)
            if browsing {
                TextField("Filter topics and fields",text:$search).textFieldStyle(.roundedBorder)
                    .autocorrectionDisabled().textInputAutocapitalization(.never)
                SignalPicker(keys:Array(filtered.prefix(limit)),selection:pick.names) { pick.toggle($0) }
                if filtered.count > limit { Button("Show more") { limit += 30 } }
            }
        }
        .onChange(of:pick.names,initial:true) { _, names in
            frozen = nil
            lag = 0
            subscribe(names)
        }
        .onChange(of:keys) { _,_ in subscribe(pick.names) }
        .onChange(of:pick.seconds) { _,duration in lag = min(lag,Double(duration)) }
    }
}
#endif
