import AppKit
import AVFoundation
import CoreVideo

/// Runs the cats: counts key presses, follows the pointer, and draws only when something moves.
final class Stage {
    let window = CatsWindow()
    let core = nk_create(UInt32.random(in: 1...UInt32.max))!
    let pictures = Pictures()
    var onMenu: ((NSEvent) -> Void)?

    private let keys: KeyCounter = Options.script.map(ScriptedKeys.init(file:)) ?? SystemKeys()
    private let sounds = Sounds()
    private var timer: Timer?
    private var link: CVDisplayLink?
    private var lively = false
    private var hiddenForFullscreen = false
    private var lastTick = 0.0
    private var pointer = CGPoint(x: -1, y: -1)
    private var press: (mouse: CGPoint, place: CGPoint, dragging: Bool)?
    private var place = CGPoint.zero // bottom centre of the content, on the desktop
    private var savedCount: Int64 = -1
    private var nextSave = 0.0
    private let fullscreen = FullscreenWatcher()

    /// Without a key press nothing is drawn faster than this, and a press is noticed within one step.
    private static let pollInterval = 0.02
    private static let slowFrame = 0.04
    private static let sizes: [CGFloat] = [0.75, 1, 1.4]

    init() {
        pictures.describe(to: core)
        nk_load_today(core, Settings.today.day, Settings.today.count)
        nk_set_rest_speed(core, Options.speed)
        nk_set_cats(core, Int32(Settings.cats))

        window.scene.onMouseDown = { [unowned self] in // where it was pressed, even if the mouse has moved on since
            press = (window.convertPoint(toScreen: $0.locationInWindow), place, false)
        }
        window.scene.onMouseDragged = { [unowned self] _ in drag() }
        window.scene.onMouseUp = { [unowned self] _ in release() }
        window.scene.onMenu = { [unowned self] in onMenu?($0) }

        let center = NotificationCenter.default
        center.addObserver(forName: NSApplication.didChangeScreenParametersNotification, object: nil, queue: .main) {
            [unowned self] _ in
            connectDisplay()
            layOut()
        }
        center.addObserver(forName: NSWindow.didChangeBackingPropertiesNotification, object: window, queue: .main) {
            [unowned self] _ in layOut()
        }
        fullscreen.screen = { [unowned self] in NSScreen.screens.first { $0.frame.contains(place) } }
        fullscreen.onChange = { [unowned self] covered in
            hiddenForFullscreen = covered
            window.alphaValue = covered ? 0 : 1
            if covered { window.ignoresMouseEvents = true }
            schedule()
        }
        let workspace = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.screensDidWakeNotification, NSWorkspace.screensDidSleepNotification] {
            workspace.addObserver(forName: name, object: nil, queue: .main) { [unowned self] _ in connectDisplay() }
        }
    }

    func start() {
        connectDisplay()
        tick()
        layOut()
        window.orderFrontRegardless()
        fullscreen.enabled = Settings.hideFullscreen
        schedule()
    }

    func applySettings() {
        nk_set_cats(core, Int32(Settings.cats))
        fullscreen.enabled = Settings.hideFullscreen
        tick()
        layOut()
    }

    // MARK: Place

    private var scale: CGFloat { nk_points_per_px() * Stage.sizes[Settings.size] }

    /// The visible content on the desktop, for placing things next to the cats.
    var contentInView: CGRect {
        let c = nk_content(core)
        return CGRect(x: c.x * scale, y: (nk_scene_height() - c.y - c.h) * scale, width: c.w * scale, height: c.h * scale)
    }

    private func layOut() {
        let size = contentInView.size
        if let saved = Settings.place {
            place = keepOnScreen(saved, size, NSScreen.screens.map(\.frame))
        } else if let screen = NSScreen.main?.visibleFrame {
            place = CGPoint(x: screen.maxX - size.width / 2 - 20, y: screen.minY + 4)
        }
        let backing = NSScreen.screens.first { $0.frame.contains(place) }?.backingScaleFactor ?? window.backingScaleFactor
        pictures.scale(to: scale * backing)
        window.scene.reset(pointsPerPixel: scale)
        moveWindow()
        window.scene.show(sprites(of: core), pictures)
    }

    private func moveWindow() {
        let content = contentInView
        window.setFrame(CGRect(x: (place.x - content.midX).rounded(), y: (place.y - content.minY).rounded(),
                               width: nk_scene_width() * scale, height: nk_scene_height() * scale), display: true)
    }

    private func keepOnScreen(_ p: CGPoint, _ size: CGSize, _ screens: [CGRect]) -> CGPoint {
        var x = Double(p.x - size.width / 2), y = Double(p.y)
        let rects = screens.map { NkRect(x: $0.minX, y: $0.minY, w: $0.width, h: $0.height) }
        nk_keep_on_screen(&x, &y, size.width, size.height, rects, Int32(rects.count))
        return CGPoint(x: x + size.width / 2, y: y)
    }

    // MARK: Mouse

    private func scenePoint(_ p: CGPoint) -> CGPoint {
        CGPoint(x: (p.x - window.frame.minX) / scale, y: (window.frame.maxY - p.y) / scale)
    }

    /// Lets clicks through to whatever is behind, except on a cat or the keyboard.
    private func followPointer() {
        let mouse = NSEvent.mouseLocation
        guard press == nil else { return }
        let p = scenePoint(mouse)
        let through = Settings.clickThrough || nk_hit(core, p.x, p.y) == Int32(NK_HIT_NONE)
        if window.ignoresMouseEvents != through { window.ignoresMouseEvents = through }
        if mouse != pointer, !Settings.clickThrough { nk_hover(core, p.x, p.y) }
        pointer = mouse
    }

    private func drag() {
        guard var held = press else { return }
        let mouse = NSEvent.mouseLocation
        let dx = mouse.x - held.mouse.x, dy = mouse.y - held.mouse.y
        if !held.dragging && hypot(dx, dy) < 4 { return }
        held.dragging = true
        press = held
        place = CGPoint(x: held.place.x + dx, y: held.place.y + dy)
        moveWindow()
    }

    private func release() {
        guard let held = press else { return }
        press = nil
        if held.dragging {
            Settings.place = keepOnScreen(place, contentInView.size, NSScreen.screens.map(\.frame))
            layOut()
        } else {
            let p = scenePoint(held.mouse)
            let breed = nk_hit(core, p.x, p.y)
            if breed >= 0 { nk_pet(core, breed) }
        }
    }

    // MARK: Time

    /// There is no link while every display is off; nobody is watching then, and the slow timer keeps counting.
    private func connectDisplay() {
        if let link { CVDisplayLinkStop(link) }
        link = nil
        CVDisplayLinkCreateWithActiveCGDisplays(&link)
        if let link {
            CVDisplayLinkSetOutputHandler(link) { [weak self] _, _, _, _, _ in
                DispatchQueue.main.async { self?.frame() }
                return kCVReturnSuccess
            }
        }
        schedule()
    }

    private func schedule() {
        let wantsLink = lively && !hiddenForFullscreen && link != nil
        if let link, wantsLink != CVDisplayLinkIsRunning(link) {
            _ = wantsLink ? CVDisplayLinkStart(link) : CVDisplayLinkStop(link)
        }
        let interval = wantsLink ? 0 : hiddenForFullscreen ? 0.25 : Stage.pollInterval
        guard interval != (timer?.timeInterval ?? 0) else { return }
        timer?.invalidate()
        timer = nil
        guard interval > 0 else { return }
        let t = Timer(timeInterval: interval, repeats: true) { [unowned self] _ in poll() }
        t.tolerance = interval / 10
        RunLoop.main.add(t, forMode: .common)
        timer = t
    }

    private func poll() {
        followPointer()
        keys.read()
        if keys.downs > 0 || CACurrentMediaTime() - lastTick >= Stage.slowFrame - 0.003 { tick() }
    }

    private func frame() {
        guard lively, CACurrentMediaTime() - lastTick > 1.0 / 60 - 0.004 else { return } // 60 even on a 120 Hz screen
        followPointer()
        keys.read()
        tick()
    }

    private func tick() {
        let now = CACurrentMediaTime()
        lastTick = now
        if let breed = keys.pet() { nk_pet(core, breed) }
        let state = nk_tick(core, now, keys.downs, keys.ups)
        keys.clear()
        if !hiddenForFullscreen { window.scene.show(sprites(of: core), pictures) }
        sounds.update(core, audible: !hiddenForFullscreen)
        if now > nextSave { save() }
        if lively != (state == Int32(NK_LIVELY)) {
            lively.toggle()
            schedule()
        }
    }

    func save() {
        nextSave = CACurrentMediaTime() + 10
        var count: Int64 = 0
        let day = nk_today(core, &count)
        if count != savedCount { Settings.today = (day, count) }
        savedCount = count
    }
}

// MARK: - Keys

/// How many times any key went down and up since the last frame. Which key is never known.
class KeyCounter {
    var downs: Int32 = 0
    var ups: Int32 = 0
    func read() {}
    func pet() -> Int32? { nil }
    final func clear() { downs = 0; ups = 0 }
}

/// The window server's running totals. Reading them needs no permission.
final class SystemKeys: KeyCounter {
    private var lastDown = SystemKeys.total(.keyDown)
    private var lastUp = SystemKeys.total(.keyUp)

    private static func total(_ type: CGEventType) -> UInt32 {
        CGEventSource.counterForEventType(.combinedSessionState, eventType: type)
    }
    override func read() {
        let down = SystemKeys.total(.keyDown), up = SystemKeys.total(.keyUp)
        downs += Int32(truncatingIfNeeded: down &- lastDown)
        ups += Int32(truncatingIfNeeded: up &- lastUp)
        lastDown = down
        lastUp = up
    }
}

final class ScriptedKeys: KeyCounter {
    private let script: OpaquePointer
    private let start = CACurrentMediaTime()
    private var last: Int64 = 0

    init(file: String) {
        script = nk_script(try! String(contentsOfFile: file, encoding: .utf8))
    }
    override func read() {
        let total = nk_script_keys(script, CACurrentMediaTime() - start)
        downs += Int32(total - last)
        ups += Int32(total - last)
        last = total
    }
    override func pet() -> Int32? {
        let breed = nk_script_pet(script, CACurrentMediaTime() - start)
        return breed < 0 ? nil : breed
    }
}

// MARK: - Sounds

final class Sounds {
    private var voices: [String: AVAudioPlayer] = [:]
    private var purring = false

    private func player(_ path: String) -> AVAudioPlayer {
        if let p = voices[path] { return p }
        let p = try! AVAudioPlayer(contentsOf: Pictures.url(path))
        voices[path] = p
        return p
    }

    func update(_ core: OpaquePointer, audible: Bool) {
        let on = Settings.sound && audible
        while let path = nk_next_sound(core) {
            guard on else { continue }
            let voice = player(String(cString: path))
            voice.volume = 0.5
            voice.currentTime = 0
            voice.play()
        }
        let wants = on && nk_purring(core) != 0
        guard wants != purring else { return }
        purring = wants
        let purr = player("sounds/purr.wav")
        if wants {
            purr.numberOfLoops = -1
            purr.volume = 0
            purr.play()
            purr.setVolume(0.35, fadeDuration: 1.5)
        } else {
            purr.setVolume(0, fadeDuration: 1)
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.1) { [weak self] in
                if self?.purring == false { purr.pause() }
            }
        }
    }
}
