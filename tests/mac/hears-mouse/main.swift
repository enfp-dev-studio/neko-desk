// An app of its own that nobody has allowed anything, with the very code the cats hear the mouse with.
// Usage: open HearsMouse.app --args <file>   writes down what it heard in ten seconds
import AppKit

let app = NSApplication.shared
app.setActivationPolicy(.accessory)
let mouse = Mouse(core: OpaquePointer(bitPattern: 1)!, onClick: {})
Timer.scheduledTimer(withTimeInterval: 1 / 60, repeats: true) { _ in
    mouse.follow(NSEvent.mouseLocation, on: NSScreen.screens.reduce(.null) { $0.union($1.frame) })
}
Timer.scheduledTimer(withTimeInterval: 10, repeats: false) { _ in
    let heard = "may listen to keys \(CGPreflightListenEventAccess()), trusted \(AXIsProcessTrusted()): \(String(cString: heard_so_far()))\n"
    try! heard.write(toFile: CommandLine.arguments[1], atomically: true, encoding: .utf8)
    exit(0)
}
app.run()
