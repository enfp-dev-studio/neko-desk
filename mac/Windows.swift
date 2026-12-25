import AppKit
import UniformTypeIdentifiers

/// The greeting on the first launch: asks for Input Monitoring first, then says what to do. Also opened from the menu
/// while the permission is missing.
final class Hello: NSObject, NSPopoverDelegate {
    private enum Page { case ask, settings, ready }
    private let popover = NSPopover()
    private let stage: Stage
    private let done: () -> Void
    private var waiting: Timer?

    init(above stage: Stage, done: @escaping () -> Void) {
        self.stage = stage
        self.done = done
        super.init()
        popover.behavior = .applicationDefined
        popover.delegate = self
        show(stage.mayListen ? .ready : .ask)
        popover.show(relativeTo: stage.contentInView, of: stage.window.scene, preferredEdge: .maxY)
        waiting = stage.mayListen ? nil : Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [unowned self] timer in
            guard stage.mayListen else { return }
            timer.invalidate()
            show(.ready)
        }
    }

    private func show(_ page: Page) {
        let title, body: Int, buttons: [NSButton]
        switch page {
        case .ask:
            (title, body) = (NK_T_ASK_TITLE, NK_T_ASK_BODY)
            buttons = [button(NK_T_LATER, #selector(close)), button(NK_T_ALLOW, #selector(ask), main: true)]
        case .settings:
            (title, body) = (NK_T_SETTINGS_TITLE, NK_T_SETTINGS_BODY)
            buttons = [button(NK_T_LATER, #selector(close)), button(NK_T_REOPEN, #selector(reopen)),
                       button(NK_T_OPEN_SETTINGS, #selector(openSettings), main: true)]
        case .ready:
            (title, body) = (NK_T_HELLO_TITLE, NK_T_HELLO_BODY)
            buttons = [button(NK_T_HELLO_OK, #selector(close), main: true)]
        }
        let stack = column([label(title, size: 15, weight: .bold, width: 280), label(body, width: 280), row(buttons)])
        stack.alignment = .leading
        stack.edgeInsets = NSEdgeInsets(top: 16, left: 18, bottom: 16, right: 18)
        stack.setCustomSpacing(14, after: stack.arrangedSubviews[1])
        stack.widthAnchor.constraint(equalToConstant: 280 + 18 * 2).isActive = true
        let content = NSViewController()
        content.view = stack
        content.preferredContentSize = stack.fittingSize
        popover.contentViewController = content
        if popover.isShown { popover.positioningRect = stage.contentInView } // a new size would leave it hanging in the air
    }
    private func button(_ name: Int, _ action: Selector, main: Bool = false) -> NSButton {
        let button = NSButton(title: text(name), target: self, action: action)
        button.bezelStyle = .rounded
        if main { button.keyEquivalent = "\r" }
        return button
    }

    /// The system asks only the first time; after that the switch is in System Settings.
    @objc private func ask() {
        CGRequestListenEventAccess()
        show(.settings)
    }
    @objc private func openSettings() { NSWorkspace.shared.open(Links.inputMonitoring) }
    @objc private func reopen() {
        let fresh = NSWorkspace.OpenConfiguration()
        fresh.createsNewApplicationInstance = true
        NSWorkspace.shared.openApplication(at: Bundle.main.bundleURL, configuration: fresh) { _, _ in
            DispatchQueue.main.async { NSApp.terminate(nil) }
        }
    }
    @objc private func close() { popover.close() }
    func popoverDidClose(_ notification: Notification) {
        waiting?.invalidate()
        done()
    }
}

/// Today's card, the phone page and the about window.
final class Windows: NSObject {
    private unowned let stage: Stage
    private var open: [Int: NSWindow] = [:]
    private var card: CGImage?
    private var copyButton: NSButton?

    init(stage: Stage) { self.stage = stage }

    private func show(_ title: Int, _ content: NSView) {
        let window = open[title] ?? NSWindow(contentRect: .zero, styleMask: [.titled, .closable], backing: .buffered, defer: false)
        let isNew = open[title] == nil
        open[title] = window
        window.isReleasedWhenClosed = false
        window.level = stage.window.level + 1 // the cats must not sit on our own buttons
        window.title = text(title).replacingOccurrences(of: "…", with: "")
        window.contentView = content
        window.setContentSize(content.fittingSize)
        if isNew { window.center() }
        NSApp.activate(ignoringOtherApps: true)
        window.makeKeyAndOrderFront(nil)
    }

    // MARK: Today

    func showToday() {
        stage.save()
        let image = Card.draw(count: Settings.today.count, pictures: stage.pictures)
        card = image
        let picture = NSImageView(image: NSImage(cgImage: image, size: NSSize(width: 400, height: 400)))
        let save = NSButton(title: text(NK_T_SAVE), target: self, action: #selector(saveCard))
        let copy = NSButton(title: text(NK_T_COPY), target: self, action: #selector(copyCard))
        copyButton = copy
        let stack = column([picture, row([copy, save])])
        stack.edgeInsets = NSEdgeInsets(top: 0, left: 0, bottom: 16, right: 0)
        show(NK_T_TODAY, stack)
    }
    private var cardPNG: Data { NSBitmapImageRep(cgImage: card!).representation(using: .png, properties: [:])! }

    @objc private func copyCard() {
        let board = NSPasteboard.general
        board.clearContents()
        board.setData(cardPNG, forType: .png)
        copyButton?.title = text(NK_T_COPIED)
    }
    @objc private func saveCard() {
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.png]
        panel.nameFieldStringValue = "neko-desk-\(Settings.today.day).png"
        guard let window = open[NK_T_TODAY] else { return }
        let data = cardPNG
        panel.beginSheetModal(for: window) { answer in
            guard answer == .OK, let url = panel.url else { return }
            do { try data.write(to: url) } catch { NSAlert(error: error).beginSheetModal(for: window) }
        }
    }

    // MARK: Phone

    func showPhone() {
        let qr = NSImageView(image: NSImage(cgImage: Pictures.load("qr-app.png"), size: NSSize(width: 200, height: 200)))
        let button = NSButton(title: text(NK_T_PHONE_OPEN), target: self, action: #selector(openPhone))
        let body = label(NK_T_PHONE_BODY, width: 340)
        body.alignment = .center
        let stack = column([label(NK_T_PHONE_TITLE, size: 17, weight: .bold), qr, body, button])
        stack.edgeInsets = NSEdgeInsets(top: 24, left: 28, bottom: 22, right: 28)
        stack.spacing = 14
        show(NK_T_PHONE, stack)
    }
    @objc private func openPhone() { NSWorkspace.shared.open(Links.phoneApp) }

    // MARK: About

    func showAbout() {
        let version = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as! String
        let icon = NSImageView(image: NSApp.applicationIconImage)
        icon.widthAnchor.constraint(equalToConstant: 88).isActive = true
        icon.heightAnchor.constraint(equalToConstant: 88).isActive = true
        let made = NSTextField(labelWithString: "\(text(NK_T_VERSION)) \(version) · © 2026 enfpdev")
        made.textColor = .secondaryLabelColor

        let notice = NSTextView(frame: NSRect(x: 0, y: 0, width: 420, height: 130))
        notice.string = try! String(contentsOf: Bundle.main.url(forResource: "LICENSE", withExtension: nil)!, encoding: .utf8)
        notice.isEditable = false
        notice.font = .monospacedSystemFont(ofSize: 10, weight: .regular)
        notice.textContainerInset = NSSize(width: 6, height: 6)
        let scroll = NSScrollView()
        scroll.documentView = notice
        scroll.hasVerticalScroller = true
        scroll.borderType = .lineBorder
        scroll.widthAnchor.constraint(equalToConstant: 420).isActive = true
        scroll.heightAnchor.constraint(equalToConstant: 130).isActive = true

        let stack = column([icon, NSTextField(labelWithAttributedString: styled("Neko Desk", 20, .bold)), made,
                            label(NK_T_ABOUT_TAGLINE, width: 420), label(NK_T_ABOUT_PRIVACY, width: 420),
                            label(NK_T_ABOUT_ART, width: 420), label(NK_T_ABOUT_SOURCE, width: 420), scroll])
        stack.edgeInsets = NSEdgeInsets(top: 20, left: 24, bottom: 22, right: 24)
        stack.setCustomSpacing(16, after: made)
        show(NK_T_ABOUT, stack)
    }
}

// MARK: - Small view helpers

private func styled(_ s: String, _ size: CGFloat, _ weight: NSFont.Weight) -> NSAttributedString {
    NSAttributedString(string: s, attributes: [.font: NSFont.systemFont(ofSize: size, weight: weight)])
}
private func label(_ id: Int, size: CGFloat = 13, weight: NSFont.Weight = .regular, width: CGFloat? = nil) -> NSTextField {
    let field = width == nil ? NSTextField(labelWithString: text(id)) : NSTextField(wrappingLabelWithString: text(id))
    field.font = .systemFont(ofSize: size, weight: weight)
    if let width {
        field.preferredMaxLayoutWidth = width
        field.widthAnchor.constraint(equalToConstant: width).isActive = true
    }
    return field
}
private func column(_ views: [NSView]) -> NSStackView {
    let stack = NSStackView(views: views)
    stack.orientation = .vertical
    stack.spacing = 10
    return stack
}
private func row(_ views: [NSView]) -> NSStackView { NSStackView(views: views) }
