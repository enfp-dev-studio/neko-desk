// An app of its own that nobody has allowed anything, with the very code the cats hear clicks with.
// Usage: open HearsMouse.app --args <file>   writes down what it heard in ten seconds
import AppKit

let app = NSApplication.shared
app.setActivationPolicy(.accessory)
var clicks = 0, places: Set<CGFloat> = []
Mouse.onClick { clicks += 1 }
Timer.scheduledTimer(withTimeInterval: 1 / 60, repeats: true) { _ in places.insert(NSEvent.mouseLocation.x) }
Timer.scheduledTimer(withTimeInterval: 10, repeats: false) { _ in
    let heard = "may listen to keys \(CGPreflightListenEventAccess()), trusted \(AXIsProcessTrusted()): \(clicks) clicks, pointer seen at \(places.count) places\n"
    try! heard.write(toFile: CommandLine.arguments[1], atomically: true, encoding: .utf8)
    exit(0)
}
app.run()
