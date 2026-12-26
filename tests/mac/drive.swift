// Drives the running app with real key presses and clicks, and measures what a film of the screen shows.
// Needs permission to post events and to record the screen (GitHub's macOS runners have both).
// Usage: drive <result.json>        everything below, while something else films the screen
//        drive --measure <film.mov> <result.json>   how fast and how smoothly the cats answered in that film
//        drive --on-screen          are the cats inside a screen?
//        drive --type <n>           n presses, a different key each time
//        drive --click <button>     a button in the greeting; fails when it is not there
//        drive --mouse <x> <y>      a click somewhere on the screen
//        drive --use-mouse          moves about, clicks left four times and right once
//        drive --quit
import AppKit
import AVFoundation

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
    if down, !again { Page.beat.toggle() }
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

/// Where things are in it, 0...1 from the top left, read from assets/motion.json. There is one cat, as on the first launch.
enum Scene {
    private static let motion = try! JSONSerialization.jsonObject(with: Data(contentsOf: URL(fileURLWithPath: "assets/motion.json"))) as! [String: Any]
    private static let board = (motion["boards"] as! [[String: Any]])[0], size = board["scene"] as! [Double]
    /// Of a picture and its place, as they stand there.
    private static func frame(_ picture: Any, _ at: Any) -> CGRect {
        let image = NSImageRep(contentsOfFile: "assets/\((motion["pictures"] as! [String])[picture as! Int]).png")!, at = at as! [Double]
        return CGRect(x: at[0] / size[0], y: at[1] / size[1], width: Double(image.pixelsWide) / size[0], height: Double(image.pixelsHigh) / size[1])
    }
    private static let sitting = pose { $0[0] }, lying = pose { $0[0] + $0[1] - 1 }
    private static func pose(_ which: ([Int]) -> Int) -> CGRect {
        let cat = (motion["cats"] as! [String: Any])["cheese"] as! [String: Any], cel = (motion["cels"] as! [[Any]])[which(cat["rest"] as! [Int])]
        // The pictures are placed for the seat it has among all three.
        let seats = motion["places"] as! [[Double]], own = seats[(motion["from_left"] as! [String]).firstIndex(of: "cheese")!], at = cel[2] as! [Double]
        return frame(cel[1], [at[0] + seats[0][0] - own[0], at[1] + seats[0][1] - own[1]])
    }
    private static let base = board["base"] as! [Any]
    /// The cat and the keyboard, without the room around them.
    static let content = frame(base[0], base[1]).union(sitting).union(lying)
    static func content(in window: CGRect) -> CGRect { place(content, in: window) }
    static func place(_ r: CGRect, in window: CGRect) -> CGRect {
        CGRect(x: window.minX + r.minX * window.width, y: window.minY + r.minY * window.height, width: r.width * window.width, height: r.height * window.height)
    }
    /// The cat is here whether it sits or lies.
    static let cat = CGPoint(x: lying.midX, y: lying.midY)
    /// And here, behind it, only while it lies.
    static let behind = CGPoint(x: 740 / size[0], y: 549 / size[1])
    /// The lower front of each key, where no paw or letter comes.
    static let keys = (motion["keys"] as! [[String: Any]]).prefix(3).map { key -> CGRect in
        let all = frame(key["cap"]!, key["at"]!)
        return CGRect(x: all.minX + all.width * 0.35, y: all.minY + all.height * 0.8, width: all.width * 0.3, height: all.height * 0.15)
    }
}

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
        if let under, let button = find(in: under) {
            let answer = AXUIElementPerformAction(button, kAXPressAction as CFString)
            print("   pressed, answer", answer.rawValue)
            return answer == .success || answer == .cannotComplete // the app may quit at the press, as it does to reopen
        }
    }
    return false
}
func setting(_ name: String) -> Double? {
    CFPreferencesAppSynchronize("com.enfpdev.nekodesk" as CFString)
    return (CFPreferencesCopyAppValue(name as CFString, "com.enfpdev.nekodesk" as CFString) as? NSNumber)?.doubleValue
}

/// Something plain behind the cats: typing changes nothing here but two squares that tell the film what is going on.
final class Page: NSView {
    enum Part: Int, CaseIterable { case rest, single, slow, brisk, fast, ramp, password, over }
    static let colours: [Part: (Int, Int, Int)] = [.rest: (128, 128, 128), .single: (255, 0, 0), .slow: (0, 255, 0), .brisk: (0, 0, 255),
                                                   .fast: (255, 255, 0), .ramp: (255, 255, 255), .password: (255, 0, 255), .over: (0, 255, 255)]
    static var beat = false { didSet { show(beatMark, beat ? (255, 255, 255) : (0, 0, 0)) } } // turns with every key press
    static var part = Part.rest { didSet { show(partMark, colours[part]!) } }
    private static let beatMark = CALayer(), partMark = CALayer(), frameMark = CALayer()
    private static var link: CVDisplayLink?, frames = 0
    static let markSide: CGFloat = 40

    private static func show(_ mark: CALayer, _ c: (Int, Int, Int)) {
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        mark.backgroundColor = CGColor(srgbRed: CGFloat(c.0) / 255, green: CGFloat(c.1) / 255, blue: CGFloat(c.2) / 255, alpha: 1)
        CATransaction.commit()
        CATransaction.flush()
    }
    func addMarks() {
        wantsLayer = true
        for (i, mark) in [Page.beatMark, Page.partMark, Page.frameMark].enumerated() {
            mark.frame = CGRect(x: 40 + CGFloat(i) * Page.markSide, y: 100, width: Page.markSide, height: Page.markSide)
            layer!.addSublayer(mark)
        }
        Page.beat = false
        Page.part = .rest
        // The third one changes with every frame of the screen, so the film tells how many of them it got.
        CVDisplayLinkCreateWithActiveCGDisplays(&Page.link)
        CVDisplayLinkSetOutputHandler(Page.link!) { _, _, _, _, _ in
            DispatchQueue.main.async {
                Page.frames += 1
                Page.show(Page.frameMark, [(0, 0, 0), (85, 85, 85), (170, 170, 170), (255, 255, 255)][Page.frames % 4])
            }
            return kCVReturnSuccess
        }
        CVDisplayLinkStart(Page.link!)
    }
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

// MARK: The film

/// `result` holds where the cats and the squares were, in screen points from the top left.
func measure(film: String, into result: String) async throws {
    let url = URL(fileURLWithPath: result)
    results = try JSONSerialization.jsonObject(with: Data(contentsOf: url)) as! [String: Any]
    failures = results["failures"] as! [String]
    func rect(_ name: String) -> CGRect { let v = results[name] as! [Double]; return CGRect(x: v[0], y: v[1], width: v[2], height: v[3]) }
    let cats = rect("window at"), marks = rect("squares at"), screen = rect("screen")
    let filmed = cats.intersection(screen) // the empty edges of the window may be outside
    let fronts = Scene.keys.map { Scene.place($0, in: cats) }
    let behind = CGPoint(x: cats.minX + cats.width * Scene.behind.x, y: cats.minY + cats.height * Scene.behind.y)

    let asset = AVURLAsset(url: URL(fileURLWithPath: film))
    let track = try await asset.loadTracks(withMediaType: .video)[0]
    let reader = try AVAssetReader(asset: asset)
    let output = AVAssetReaderTrackOutput(track: track, outputSettings: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA])
    output.alwaysCopiesSampleData = false
    reader.add(output)
    reader.startReading()

    var pressed: [(Double, Page.Part)] = [], parts: [(Double, Page.Part)] = [], keys: [Double] = [], anything: [Double] = [], frames: [Double] = [], shown: [Double] = [], grey = 0
    var poses: [(at: Double, sits: Bool, during: Page.Part)] = [] // whenever the cat lies down or sits up
    var last: [UInt8] = [], lastKeys: [UInt8] = [], beat = false
    while let sample = output.copyNextSampleBuffer() {
        guard let pixels = sample.imageBuffer else { continue }
        let t = sample.presentationTimeStamp.seconds
        CVPixelBufferLockBaseAddress(pixels, .readOnly)
        defer { CVPixelBufferUnlockBaseAddress(pixels, .readOnly) }
        let row = CVPixelBufferGetBytesPerRow(pixels), k = CGFloat(CVPixelBufferGetWidth(pixels)) / screen.width
        let bytes = CVPixelBufferGetBaseAddress(pixels)!.assumingMemoryBound(to: UInt8.self)
        func colour(_ x: CGFloat, _ y: CGFloat) -> (Int, Int, Int) {
            let p = Int((y * k).rounded()) * row + Int((x * k).rounded()) * 4
            return (Int(bytes[p + 2]), Int(bytes[p + 1]), Int(bytes[p]))
        }
        func green(_ r: CGRect, every n: Int) -> [UInt8] {
            var v: [UInt8] = []
            for y in stride(from: Int(r.minY * k), to: Int(r.maxY * k), by: n) {
                for x in stride(from: Int(r.minX * k), to: Int(r.maxX * k), by: n) { v.append(bytes[y * row + x * 4 + 1]) }
            }
            return v
        }
        func differs(_ a: [UInt8], _ b: [UInt8]) -> Bool { // more than the film's own noise
            a.count == b.count && zip(a, b).reduce(0) { $0 + (abs(Int($1.0) - Int($1.1)) > 24 ? 1 : 0) } > 8
        }
        let square = colour(marks.minX + marks.width * 0.75, marks.midY)
        let near = Page.colours.min { a, b in
            func far(_ c: (Int, Int, Int)) -> Int { abs(c.0 - square.0) + abs(c.1 - square.1) + abs(c.2 - square.2) }
            return far(a.value) < far(b.value)
        }!.key
        if parts.isEmpty, near != .rest { continue } // the page is not up yet
        if parts.last?.1 != near { parts.append((t, near)) }
        if near == .over { break }
        let isWhite = colour(marks.minX + marks.width * 0.25, marks.midY).1 > 128
        if isWhite != beat { pressed.append((t, near)) }
        beat = isWhite
        let now = colour(marks.maxX + marks.width * 0.25, marks.midY).1 // the third square
        if abs(now - grey) > 40 { shown.append(t) }
        grey = now
        let there = colour(behind.x, behind.y), plain = colour(filmed.minX + 3, filmed.minY + 3)
        let sits = abs(there.0 - plain.0) + abs(there.1 - plain.1) + abs(there.2 - plain.2) <= 60
        if poses.last?.sits != sits { poses.append((t, sits, near)) }
        let all = green(filmed, every: 2), some = fronts.flatMap { green($0, every: 1) }
        if differs(some, lastKeys) { keys.append(t) }
        if differs(all, last) { anything.append(t) }
        frames.append(t)
        last = all
        lastKeys = some
    }

    // Lying down and sitting up take longer than 0.1 s: anything shorter is only an edge of the cat passing by.
    let glimpses = poses
    poses = []
    for (i, pose) in glimpses.enumerated() where (i + 1 == glimpses.count || glimpses[i + 1].at - pose.at > 0.1) && poses.last?.sits != pose.sits { poses.append(pose) }

    // From the frame a key press shows in to the frame the keyboard moves in.
    let singles = pressed.filter { $0.1 == .single }.map(\.0)
    let delays = singles.compactMap { t in keys.first { $0 >= t && $0 < t + 0.3 }.map { ($0 - t) * 1000 } }.sorted()
    // For a press without an answer: did the film miss the moment, did nothing of the cats move, or only no key?
    results["every press"] = singles.enumerated().map { i, t in
        func first(_ times: [Double]) -> Int { times.first { $0 >= t && $0 < t + 0.3 }.map { Int(($0 - t) * 1000) } ?? -1 }
        let film = frames.filter { $0 >= t - 0.05 && $0 < t + 0.3 }, hole = zip(film.dropFirst(), film).map { $0 - $1 }.max() ?? 0
        let line = "\(i + 1): the cat after \(first(anything)) ms, a key after \(first(keys)) ms; \(film.count) frames of film, \(shown.filter { $0 >= t - 0.05 && $0 < t + 0.3 }.count) of them new, longest pause \(Int(hole * 1000)) ms"
        print("    ", line)
        return line
    }
    check("presses answered", singles.count == 20 && delays.count == 20, "\(delays.count) of \(singles.count)")
    if !delays.isEmpty { check("delay ms (median, worst)", delays[delays.count / 2] <= 50, [Int(delays[delays.count / 2]), Int(delays.last!)]) }
    let steady = [Page.Part.single, .slow, .brisk, .fast].map { part in poses.dropFirst().filter { $0.during == part }.count }
    check("pose changes at 2, 1, 5 and 15 presses a second", steady == [0, 0, 1, 1], steady) // it lies down for each of the last two, once
    for (i, part) in parts.enumerated() where i + 1 < parts.count {
        let until = parts[i + 1].0, during = anything.filter { $0 >= part.0 && $0 < until }
        switch part.1 {
        case .slow, .brisk, .fast:
            let count = frames.filter { $0 >= part.0 && $0 < until }.count, gaps = zip(during.dropFirst(), during).map { $0 - $1 }
            results["movement, \(part.1)"] = ["film frames": count, "of them new": shown.filter { $0 >= part.0 && $0 < until }.count, "with other cats": during.count, "longest gap ms": Int((gaps.max() ?? 0) * 1000)]
            print("    ", part.1, results["movement, \(part.1)"]!)
            let restUntil = until + 2.4 // the next press comes after 2.5 s
            let tail = (keys.last { $0 >= until && $0 < restUntil } ?? until) - until
            check("still moving after \(part.1), s", tail < 0.5, (tail * 100).rounded() / 100)
            let presses = pressed.filter { $0.1 == part.1 }.count, answers = keys.filter { $0 >= part.0 && $0 < until + 0.1 }.count
            check("the keys change at least once for each press, \(part.1)", presses > 0 && answers >= presses, "\(answers) for \(presses)")
        case .ramp: // from one press a second to ten and back
            let turns = poses.filter { $0.at >= part.0 && $0.at < until }
            check("lies down and sits up once while the typing gets faster and slower", turns.map(\.sits) == [false, true],
                  turns.map { "\($0.sits ? "up" : "down") after \((($0.at - part.0) * 10).rounded() / 10) s" })
        case .password:
            let moved = keys.filter { $0 > part.0 + 0.3 && $0 < until }.count
            check("nothing moves for a password", moved == 0, moved)
        default: break
        }
    }
    try write(to: result)
}
func write(to path: String) throws {
    results["failures"] = failures
    try JSONSerialization.data(withJSONObject: results, options: [.prettyPrinted, .sortedKeys]).write(to: URL(fileURLWithPath: path))
}

@MainActor func run() async throws {
    let screen = NSScreen.main!.frame
    let backdrop = Backdrop(contentRect: screen.insetBy(dx: 0, dy: 40), styleMask: [.titled, .resizable], backing: .buffered, defer: false)
    backdrop.collectionBehavior = .fullScreenPrimary
    backdrop.backgroundColor = NSColor(srgbRed: 0.90, green: 0.93, blue: 0.90, alpha: 1)
    let page = Page()
    backdrop.contentView = page
    page.addMarks()
    let password = NSSecureTextField(frame: NSRect(x: 40, y: 40, width: 240, height: 24))
    page.addSubview(password)
    backdrop.makeKeyAndOrderFront(nil)
    backdrop.makeFirstResponder(page)
    app.activate(ignoringOtherApps: true)
    await wait(1)

    let already = Int(setting("dayCount") ?? 0)
    guard let window = cats() else { check("window", false, "not found"); return }
    let marks = backdrop.convertToScreen(CGRect(x: 40, y: 100, width: Page.markSide * 2, height: Page.markSide))
    func values(_ r: CGRect) -> [Double] { [r.minX, r.minY, r.width, r.height] }
    let seen = Scene.content(in: window.frame)
    check("cats at", CGRect(origin: .zero, size: screen.size).contains(seen), values(seen))
    results["window at"] = values(window.frame)
    results["squares at"] = values(CGRect(x: marks.minX, y: screen.height - marks.maxY, width: marks.width, height: marks.height))
    results["screen"] = values(screen)
    await wait(1)

    var sent = 0
    Page.part = .single
    for _ in 0..<20 {
        await wait(Double.random(in: 0.5...0.6))
        key(down: true)
        await wait(0.03)
        key(down: false)
        sent += 1
    }
    Page.part = .rest
    for _ in 0..<24 where Int(setting("dayCount") ?? 0) - already != sent { await wait(0.5) } // the app saves it every ten seconds
    check("presses counted one by one", Int(setting("dayCount") ?? 0) - already == sent, Int(setting("dayCount") ?? 0) - already)
    for (part, rate) in [(Page.Part.slow, 1.0), (.brisk, 5), (.fast, 15)] {
        Page.part = part
        sent += await type(rate, for: 6)
        Page.part = .rest
        await wait(2.5) // time to sit up
    }

    // A held key: one press, then repeats without a release.
    key(down: true)
    await wait(0.5)
    for _ in 0..<45 { key(down: true, again: true); await wait(0.033) }
    key(down: false)
    sent += 1
    await wait(1.5) // time to sit up

    // Faster and faster, and slower again.
    Page.part = .ramp
    for rate in [1.0, 2, 3, 4, 6, 10, 6, 4, 3, 2, 1] { sent += await type(rate, for: rate == 1 ? 3 : 2) }
    Page.part = .rest
    await wait(0.5)

    // A password field: nothing moves and nothing is counted.
    backdrop.makeFirstResponder(password)
    await wait(0.5)
    nextKey = 0 // letters and digits: tab would leave the field
    Page.part = .password
    _ = await type(5, for: 4)
    Page.part = .over
    check("password field is filled", password.stringValue.count >= 10, password.stringValue.count)
    screenshot("password")
    password.stringValue = ""
    backdrop.makeFirstResponder(page)
    await wait(0.5)
    sent += await type(5, for: 2)

    // Clicks: through the empty corner, but not through a cat. Then petting and dragging.
    let corner = CGPoint(x: window.frame.minX + 6, y: window.frame.minY + 6)
    let cat = CGPoint(x: window.frame.minX + window.frame.width * Scene.cat.x, y: window.frame.minY + window.frame.height * Scene.cat.y)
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
case "--click":
    let title = CommandLine.arguments[2]
    if clickButton(title) { exit(0) }
    print("FAIL no button", title)
    exit(1)
case "--mouse":
    let at = CGPoint(x: Double(CommandLine.arguments[2])!, y: Double(CommandLine.arguments[3])!)
    for type in [CGEventType.mouseMoved, .leftMouseDown, .leftMouseUp] {
        mouse(type, at)
        usleep(100_000)
    }
    exit(0)
case "--use-mouse":
    // Over a window of our own: a click on the wallpaper would push all windows aside.
    let floor = NSWindow(contentRect: NSScreen.main!.frame, styleMask: [.borderless], backing: .buffered, defer: false)
    floor.orderFrontRegardless()
    RunLoop.main.run(until: Date() + 0.5)
    let screen = CGDisplayBounds(CGMainDisplayID()), middle = CGPoint(x: screen.midX, y: screen.midY)
    for i in 0...40 { // from the middle to three quarters across and down
        mouse(.mouseMoved, CGPoint(x: middle.x + screen.width * Double(i) / 160, y: middle.y + screen.height * Double(i) / 160))
        usleep(20_000)
    }
    let at = CGPoint(x: screen.width * 0.75, y: screen.height * 0.75)
    func click(_ down: CGEventType, _ up: CGEventType, _ button: CGMouseButton) {
        for type in [down, up] {
            CGEvent(mouseEventSource: source, mouseType: type, mouseCursorPosition: at, mouseButton: button)!.post(tap: .cghidEventTap)
            usleep(60_000)
        }
        usleep(600_000) // or it is a double click
    }
    for _ in 0..<4 { click(.leftMouseDown, .leftMouseUp, .left) }
    click(.rightMouseDown, .rightMouseUp, .right)
    exit(0)
case "--measure":
    Task {
        do { try await measure(film: CommandLine.arguments[2], into: CommandLine.arguments[3]) } catch { print(error); exit(1) }
        exit(failures.isEmpty ? 0 : 1)
    }
    RunLoop.main.run()
case "--quit":
    neko()?.terminate()
    usleep(1_500_000)
    exit(neko() == nil ? 0 : 1)
case "--on-screen":
    let screens = NSScreen.screens.map(\.frame), content = Scene.content(in: cats()?.frame ?? .zero)
    print("cats at \(content), screens \(screens)")
    exit(screens.contains { $0.insetBy(dx: -1, dy: -1).contains(content) } ? 0 : 1)
default: break
}

Task { @MainActor in
    do { try await run() } catch { check("run", false, "\(error)") }
    try! write(to: CommandLine.arguments[1])
    exit(failures.isEmpty ? 0 : 1)
}
app.run()
