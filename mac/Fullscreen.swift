import AppKit

/// Tells when another app fills the whole screen the cats are on.
final class FullscreenWatcher {
    var onChange: ((Bool) -> Void)?
    var screen: () -> NSScreen? = { NSScreen.main }
    var enabled = false {
        didSet {
            guard enabled != oldValue else { return }
            timer?.invalidate()
            timer = nil
            if enabled {
                let t = Timer(timeInterval: 2, repeats: true) { [unowned self] _ in check() }
                t.tolerance = 0.5
                RunLoop.main.add(t, forMode: .common)
                timer = t
                check()
            } else {
                report(false)
            }
        }
    }
    private var timer: Timer?
    private var covered = false
    private let queue = DispatchQueue(label: "com.enfpdev.nekodesk.fullscreen", qos: .utility)

    init() {
        let center = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.activeSpaceDidChangeNotification, NSWorkspace.didActivateApplicationNotification] {
            center.addObserver(forName: name, object: nil, queue: .main) { [unowned self] _ in if enabled { check() } }
        }
    }

    private func report(_ now: Bool) {
        guard now != covered else { return }
        covered = now
        onChange?(now)
    }

    private func check() {
        guard let screen = screen(), let primary = NSScreen.screens.first,
              let front = NSWorkspace.shared.frontmostApplication, front.bundleIdentifier != "com.apple.finder" else {
            return report(false)
        }
        let pid = front.processIdentifier
        let notch = screen.safeAreaInsets.top
        // Window bounds count from the top left of the primary screen.
        let display = CGRect(x: screen.frame.minX, y: primary.frame.maxY - screen.frame.maxY,
                             width: screen.frame.width, height: screen.frame.height)
        queue.async { [weak self] in
            let now = FullscreenWatcher.isCovered(display, notch: notch, by: pid)
            DispatchQueue.main.async {
                guard let self, self.enabled else { return }
                self.report(now)
            }
        }
    }

    private static func isCovered(_ display: CGRect, notch: CGFloat, by pid: pid_t) -> Bool {
        let options: CGWindowListOption = [.optionOnScreenOnly, .excludeDesktopElements]
        guard let list = CGWindowListCopyWindowInfo(options, kCGNullWindowID) as? [[String: Any]] else { return false }
        var filled = false, filledBelowNotch = false, menuBar = false
        for window in list {
            guard let bounds = window[kCGWindowBounds as String] as? NSDictionary,
                  let rect = CGRect(dictionaryRepresentation: bounds),
                  let layer = window[kCGWindowLayer as String] as? Int else { continue }
            if layer == Int(CGWindowLevelForKey(.mainMenuWindow)), rect.intersects(display) { menuBar = true }
            guard window[kCGWindowOwnerPID as String] as? pid_t == pid, layer >= 0,
                  (window[kCGWindowAlpha as String] as? Double ?? 1) > 0 else { continue }
            // A full-screen window stops below the camera housing on notched screens.
            guard rect.minX <= display.minX + 2, rect.maxX >= display.maxX - 2, rect.maxY >= display.maxY - 2 else { continue }
            if rect.minY <= display.minY + 2 { filled = true }
            if rect.minY <= display.minY + notch + 2 { filledBelowNotch = true }
        }
        return filled || (filledBelowNotch && !menuBar)
    }
}
