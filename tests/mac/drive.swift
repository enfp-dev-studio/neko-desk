// Drives the running app with real key presses and clicks and measures what appears on screen.
// Needs permission to post events and to record the screen (GitHub's macOS runners have both).
// Usage: drive <result.json>
//        drive --on-screen          are the cats inside a screen?
//        drive --type <n>           n presses, a different key each time
//        drive --click <button>     a button in the greeting; fails when it is not there
//        drive --quit
import AppKit
import CoreMedia
import ScreenCaptureKit

let app = NSApplication.shared
app.setActivationPolicy(.regular)
var results: [String: Any] = [:]
var failures: [String] = []
func check(_ name: String, _ ok: Bool, _ value: Any) {
    results[name] = value
    print(ok ? "ok  " : "FAIL", name, value)
    if !ok { failures.append(name) }
}
func now() -> Double { CACurrentMediaTime() }
func wait(_ seconds: Double) async { try? await Task.sleep(nanoseconds: UInt64(seconds * 1e9)) }

// MARK: Input

/// Every letter, digit and symbol, then return, tab, space and backspace: virtual key codes from HIToolbox/Events.h.
let allKeys: [CGKeyCode] = Array(0x00...0x09) + Array(0x0B...0x33)
var nextKey = 0
let source = CGEventSource(stateID: .hidSystemState)
func key(down: Bool, again: Bool = false) {
    let event = CGEvent(keyboardEventSource: source, virtualKey: allKeys[nextKey % allKeys.count], keyDown: down)!
    event.flags = [] // no shift or command left over
    if again { event.setIntegerValueField(.keyboardEventAutorepeat, value: 1) }
    event.post(tap: .cghidEventTap)
    if !down { nextKey += 1 }
}
func type(_ perSecond: Double, for seconds: Double) async -> Int {
    let start = now()
    var sent = 0
    while now() - start < seconds {
        key(down: true)
        await wait(min(0.03, 0.4 / perSecond))
        key(down: false)
        sent += 1
        await wait(max(0, start + Double(sent) / perSecond - now()))
    }
    return sent
}
func mouse(_ type: CGEventType, _ p: CGPoint) {
    CGEvent(mouseEventSource: source, mouseType: type, mouseCursorPosition: p, mouseButton: .left)!.post(tap: .cghidEventTap)
}
func click(_ p: CGPoint) async {
    mouse(.mouseMoved, p)
    await wait(0.3)
    mouse(.leftMouseDown, p)
    await wait(0.05)
    mouse(.leftMouseUp, p)
    await wait(0.4)
}

// MARK: The cats' window

func windows() -> [(id: CGWindowID, name: String, frame: CGRect, alpha: Double)] {
    let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as! [[String: Any]]
    return list.filter { $0[kCGWindowOwnerName as String] as? String == "Neko Desk" }.map {
        ($0[kCGWindowNumber as String] as! CGWindowID, $0[kCGWindowName as String] as? String ?? "",
         CGRect(dictionaryRepresentation: $0[kCGWindowBounds as String] as! NSDictionary)!, $0[kCGWindowAlpha as String] as! Double)
    }
}
func cats() -> (id: CGWindowID, name: String, frame: CGRect, alpha: Double)? { windows().first { $0.name == "Neko Desk" } }
func neko() -> NSRunningApplication? { NSRunningApplication.runningApplications(withBundleIdentifier: "com.enfpdev.nekodesk").first }

/// Presses a button in the greeting, which floats above the cats.
func clickButton(_ title: String) -> Bool {
    func get(_ element: AXUIElement, _ name: String) -> CFTypeRef? {
        var value: CFTypeRef?
        AXUIElementCopyAttributeValue(element, name as CFString, &value)
        return value
    }
    func find(in element: AXUIElement) -> AXUIElement? {
        let role = get(element, kAXRoleAttribute) as? String, name = get(element, kAXTitleAttribute) as? String ?? ""
        print("  ", role ?? "?", name)
        if role == kAXButtonRole, name == title { return element }
        for child in get(element, kAXChildrenAttribute) as? [AXUIElement] ?? [] {
            if let found = find(in: child) { return found }
        }
        return nil
    }
    for window in windows() where window.name != "Neko Desk" && window.frame.height > 100 {
        var under: AXUIElement?
        AXUIElementCopyElementAtPosition(AXUIElementCreateApplication(neko()!.processIdentifier),
                                         Float(window.frame.midX), Float(window.frame.midY), &under)
        while let element = under, ![kAXPopoverRole, kAXWindowRole].contains(get(element, kAXRoleAttribute) as? String) {
            under = get(element, kAXParentAttribute).map { $0 as! AXUIElement }
        }
        if let under, let button = find(in: under) { return AXUIElementPerformAction(button, kAXPressAction as CFString) == .success }
    }
    return false
}
func setting(_ name: String) -> Double? {
    CFPreferencesAppSynchronize("com.enfpdev.nekodesk" as CFString)
    return (CFPreferencesCopyAppValue(name as CFString, "com.enfpdev.nekodesk" as CFString) as? NSNumber)?.doubleValue
}

/// Something plain behind the cats: typing changes nothing here, so whatever moves is the cats. Clicks are counted.
final class Page: NSView {
    override var acceptsFirstResponder: Bool { true }
    override func keyDown(with event: NSEvent) {}
}
final class Backdrop: NSWindow {
    static var clicks = 0
    override func sendEvent(_ event: NSEvent) {
        if event.type == .leftMouseDown { Backdrop.clicks += 1 }
        super.sendEvent(event)
    }
}

/// Notes when the keyboard part of the cats' window changes.
final class Watcher: NSObject, SCStreamOutput {
    var changes: [Double] = [] // keyboard area looks different
    var frames: [Double] = []  // anything looks different
    private(set) var samples: [Int: Int] = [:] // what the recorder delivered, by SCFrameStatus
    private var last: UInt64 = 0
    private var lastAll: UInt64 = 0
    private var stream: SCStream?
    private let queue = DispatchQueue(label: "watch")

    func start(_ id: CGWindowID) async throws {
        let content = try await SCShareableContent.excludingDesktopWindows(false, onScreenWindowsOnly: true)
        let window = content.windows.first { $0.windowID == id }!
        let display = content.displays.first { $0.frame.intersects(window.frame) }!
        let config = SCStreamConfiguration()
        config.sourceRect = window.frame.offsetBy(dx: -display.frame.minX, dy: -display.frame.minY)
        config.width = Int(window.frame.width)
        config.height = Int(window.frame.height)
        config.minimumFrameInterval = CMTime(value: 1, timescale: 60)
        config.queueDepth = 8
        config.showsCursor = false
        stream = SCStream(filter: SCContentFilter(display: display, excludingWindows: []), configuration: config, delegate: nil)
        try stream!.addStreamOutput(self, type: .screen, sampleHandlerQueue: queue)
        try await stream!.startCapture()
    }
    func stop() async { try? await stream?.stopCapture() }

    func stream(_ stream: SCStream, didOutputSampleBuffer sample: CMSampleBuffer, of type: SCStreamOutputType) {
        let info = CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: false) as? [[SCStreamFrameInfo: Any]]
        samples[info?.first?[.status] as? Int ?? -1, default: 0] += 1
        guard let pixels = sample.imageBuffer else { return }
        let t = sample.presentationTimeStamp.seconds
        CVPixelBufferLockBaseAddress(pixels, .readOnly)
        defer { CVPixelBufferUnlockBaseAddress(pixels, .readOnly) }
        let h = CVPixelBufferGetHeight(pixels), row = CVPixelBufferGetBytesPerRow(pixels)
        let bytes = CVPixelBufferGetBaseAddress(pixels)!.assumingMemoryBound(to: UInt8.self)
        func hash(_ from: Int, _ to: Int) -> UInt64 {
            var v: UInt64 = 14_695_981_039_346_656_037
            for i in stride(from: from * row, to: to * row, by: 4) { v = (v ^ UInt64(bytes[i] >> 3)) &* 1_099_511_628_211 }
            return v
        }
        let keys = hash(h * 78 / 100, h * 94 / 100), all = hash(0, h)
        if keys != last { changes.append(t) }
        if all != lastAll { frames.append(t) }
        last = keys
        lastAll = all
    }
    func changes(after t: Double) -> [Double] { queue.sync { changes.filter { $0 >= t } } }
    func frames(from a: Double, to b: Double) -> [Double] { queue.sync { frames.filter { $0 >= a && $0 <= b } } }
}

func smoothness(_ frames: [Double], seconds: Double) -> [String: Any] {
    let gaps = zip(frames.dropFirst(), frames).map { $0 - $1 }
    return ["fps": (Double(frames.count) / seconds * 10).rounded() / 10, "gaps over 40 ms": gaps.filter { $0 > 0.04 }.count,
            "longest gap ms": Int((gaps.max() ?? 0) * 1000)]
}

@MainActor func run() async throws {
    let screen = NSScreen.main!.frame
    let backdrop = Backdrop(contentRect: screen.insetBy(dx: 0, dy: 40), styleMask: [.titled, .resizable], backing: .buffered, defer: false)
    backdrop.collectionBehavior = .fullScreenPrimary
    backdrop.backgroundColor = NSColor(srgbRed: 0.90, green: 0.93, blue: 0.90, alpha: 1)
    let page = Page()
    backdrop.contentView = page
    let password = NSSecureTextField(frame: NSRect(x: 40, y: 40, width: 240, height: 24))
    page.addSubview(password)
    backdrop.makeKeyAndOrderFront(nil)
    backdrop.makeFirstResponder(page)
    app.activate(ignoringOtherApps: true)
    await wait(1)

    let already = Int(setting("dayCount") ?? 0)
    guard let window = cats() else { check("window", false, "not found"); return }
    check("window", true, "\(window.frame)")
    let watcher = Watcher()
    try await watcher.start(window.id)
    await wait(1)

    // From a key press to the first changed picture.
    var delays: [Double] = [], sent = 0
    for _ in 0..<20 {
        await wait(Double.random(in: 0.5...0.6))
        let t = now()
        key(down: true)
        await wait(0.03)
        key(down: false)
        sent += 1
        await wait(0.25)
        if let first = watcher.changes(after: t).first { delays.append((first - t) * 1000) }
    }
    results["recorder frames by status"] = Dictionary(uniqueKeysWithValues: watcher.samples.map { ("\($0)", $1) })
    delays.sort()
    check("presses answered", delays.count == 20, delays.count)
    if !delays.isEmpty { check("delay ms (median, worst)", delays[delays.count / 2] <= 50, [Int(delays[delays.count / 2]), Int(delays.last!)]) }

    for rate in [1.0, 5, 15] {
        let from = now()
        sent += await type(rate, for: 6)
        let until = now()
        if rate > 1 { results["smooth at \(Int(rate))/s"] = smoothness(watcher.frames(from: from, to: until), seconds: until - from) }
        await wait(1.2)
        let tail = (watcher.changes(after: until).last ?? until) - until
        check("still moving after \(Int(rate))/s, s", tail < 0.5, (tail * 100).rounded() / 100)
    }

    // A held key: one press, then repeats without a release.
    key(down: true)
    await wait(0.5)
    for _ in 0..<45 { key(down: true, again: true); await wait(0.033) }
    key(down: false)
    sent += 1
    await wait(0.5)

    // A password field: nothing moves and nothing is counted.
    backdrop.makeFirstResponder(password)
    await wait(0.5)
    nextKey = 0 // letters and digits: tab would leave the field
    let hidden = now()
    _ = await type(5, for: 4)
    check("password field is filled", password.stringValue.count >= 10, password.stringValue.count)
    check("nothing moves for a password", watcher.changes(after: hidden + 0.3).isEmpty, watcher.changes(after: hidden + 0.3).count)
    screenshot("password")
    password.stringValue = ""
    backdrop.makeFirstResponder(page)
    await wait(0.5)
    sent += await type(5, for: 2)

    // Clicks: through the empty corner, but not through a cat. Then petting and dragging.
    let corner = CGPoint(x: window.frame.minX + 6, y: window.frame.minY + 6)
    let cat = CGPoint(x: window.frame.minX + window.frame.width * 0.216, y: window.frame.minY + window.frame.height * 0.66)
    Backdrop.clicks = 0
    await click(corner)
    check("click passes through empty space", Backdrop.clicks == 1, Backdrop.clicks)
    await click(cat)
    check("click stays on the cat", Backdrop.clicks == 1, Backdrop.clicks)

    mouse(.mouseMoved, cat)
    await wait(0.3)
    mouse(.leftMouseDown, cat)
    for i in 1...20 {
        mouse(.leftMouseDragged, CGPoint(x: cat.x - Double(i) * 10, y: cat.y - Double(i) * 5))
        await wait(0.02)
    }
    mouse(.leftMouseUp, CGPoint(x: cat.x - 200, y: cat.y - 100))
    await wait(0.6)
    let moved = cats()!.frame
    check("drag moves the window", abs(moved.minX - window.frame.minX + 200) < 3 && abs(moved.minY - window.frame.minY + 100) < 3,
          "\(moved.origin)")
    check("place is remembered", setting("placeX") != nil && setting("placeY") != nil, setting("placeX") ?? 0)

    // Full screen hides them, leaving it brings them back.
    backdrop.toggleFullScreen(nil)
    await wait(5)
    check("hidden over full screen", (cats()?.alpha ?? 0) == 0, cats()?.alpha ?? -1)
    backdrop.toggleFullScreen(nil)
    await wait(5)
    check("back after full screen", cats()?.alpha == 1, cats()?.alpha ?? -1)

    await watcher.stop()
    neko()?.terminate()
    await wait(1.5)
    let count = Int(setting("dayCount") ?? -1)
    check("presses counted, all but the password (\(sent))", count - already == sent, count - already)
}

func screenshot(_ name: String) {
    let folder = URL(fileURLWithPath: CommandLine.arguments[1]).deletingLastPathComponent().path
    try! Process.run(URL(fileURLWithPath: "/usr/sbin/screencapture"), arguments: ["-x", "\(folder)/\(name).png"]).waitUntilExit()
}

switch CommandLine.arguments[1] {
case "--type":
    for _ in 0..<Int(CommandLine.arguments[2])! {
        key(down: true)
        usleep(40_000)
        key(down: false)
        usleep(120_000)
    }
    exit(0)
case "--click": exit(clickButton(CommandLine.arguments[2]) ? 0 : 1)
case "--quit":
    neko()?.terminate()
    usleep(1_500_000)
    exit(neko() == nil ? 0 : 1)
case "--on-screen":
    let screens = NSScreen.screens.map(\.frame), frame = cats()?.frame ?? .zero
    let content = CGRect(x: frame.minX, y: frame.midY, width: frame.width, height: frame.height / 2)
    print("cats at \(frame), screens \(screens)")
    exit(screens.contains { $0.insetBy(dx: -12, dy: -12).contains(content) } ? 0 : 1)
default: break
}

Task { @MainActor in
    do { try await run() } catch { check("run", false, "\(error)") }
    results["failures"] = failures
    let data = try! JSONSerialization.data(withJSONObject: results, options: [.prettyPrinted, .sortedKeys])
    try! data.write(to: URL(fileURLWithPath: CommandLine.arguments[1]))
    exit(failures.isEmpty ? 0 : 1)
}
app.run()
