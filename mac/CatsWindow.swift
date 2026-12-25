import AppKit

/// The see-through floating window with the cats in it.
final class CatsWindow: NSPanel {
    let scene = SceneView()

    init() {
        super.init(contentRect: .zero, styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        title = "Neko Desk"
        isOpaque = false
        backgroundColor = .clear
        hasShadow = false
        hidesOnDeactivate = false
        isReleasedWhenClosed = false
        ignoresMouseEvents = true
        level = .statusBar // above the Dock
        collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .stationary, .ignoresCycle]
        contentView = scene
    }
    override var canBecomeKey: Bool { false }
}

/// Shows the core's sprite list, one layer per sprite, so a frame only changes a few transforms.
final class SceneView: NSView {
    var onMouseDown: ((NSEvent) -> Void)?
    var onMouseDragged: ((NSEvent) -> Void)?
    var onMouseUp: ((NSEvent) -> Void)?
    var onMenu: ((NSEvent) -> Void)?

    private let root = CALayer()
    private var layers: [CALayer] = []
    private var shown: [NkSprite] = []

    override init(frame: NSRect) {
        super.init(frame: frame)
        let host = CALayer()
        layer = host
        wantsLayer = true
        root.anchorPoint = .zero
        host.addSublayer(root)
    }
    required init?(coder: NSCoder) { fatalError() }

    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    override func mouseDown(with event: NSEvent) { onMouseDown?(event) }
    override func mouseDragged(with event: NSEvent) { onMouseDragged?(event) }
    override func mouseUp(with event: NSEvent) { onMouseUp?(event) }
    override func rightMouseDown(with event: NSEvent) { onMenu?(event) }

    /// Forget what is on screen, after the pictures or the size changed.
    func reset(pointsPerPixel: CGFloat) {
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        root.setAffineTransform(CGAffineTransform(scaleX: pointsPerPixel, y: pointsPerPixel))
        layers.forEach { $0.removeFromSuperlayer() }
        layers = []
        shown = []
        CATransaction.commit()
    }

    func show(_ list: UnsafeBufferPointer<NkSprite>, _ pictures: Pictures) {
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        while layers.count < list.count {
            let layer = CALayer()
            layer.anchorPoint = .zero
            root.addSublayer(layer)
            layers.append(layer)
        }
        for (i, sprite) in list.enumerated() {
            let old = i < shown.count ? shown[i] : nil
            let layer = layers[i]
            if old?.image != sprite.image || old!.rows != sprite.rows {
                let original = pictures.originals[Int(sprite.image)]
                let part = CGFloat(sprite.rows) / CGFloat(original.height)
                layer.bounds = CGRect(x: 0, y: 0, width: CGFloat(original.width), height: CGFloat(sprite.rows))
                layer.contentsRect = CGRect(x: 0, y: 1 - part, width: 1, height: part)
                layer.contents = pictures.scaled[Int(sprite.image)]
            }
            if old?.image != sprite.image || old!.a != sprite.a || old!.b != sprite.b || old!.c != sprite.c || old!.d != sprite.d
                || old!.tx != sprite.tx || old!.ty != sprite.ty || old!.rows != sprite.rows {
                layer.setAffineTransform(sprite.upright)
            }
            if old?.alpha != sprite.alpha { layer.opacity = sprite.alpha }
        }
        for i in list.count..<max(list.count, shown.count) { layers[i].opacity = 0 }
        shown = Array(list)
        CATransaction.commit()
    }
}
