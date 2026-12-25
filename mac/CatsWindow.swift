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

/// Shows the core's sprite list: one layer per picture, so a frame only changes a few transforms, and one for each run of
/// curves and text between pictures, drawn afresh.
final class SceneView: NSView {
    var onMouseDown: ((NSEvent) -> Void)?
    var onMouseDragged: ((NSEvent) -> Void)?
    var onMouseUp: ((NSEvent) -> Void)?
    var onMenu: ((NSEvent) -> Void)?

    private let root = CALayer()
    private var layers: [CALayer] = []
    private var shown: [NkSprite?] = [] // per layer; nil for one that is drawn
    private var pixels: CGFloat = 1     // of the screen, per scene unit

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

    /// Forget what is on screen, after the pictures or the size changed. Both sizes are those of one scene unit.
    func reset(points: CGFloat, pixels: CGFloat) {
        self.pixels = pixels
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        root.setAffineTransform(CGAffineTransform(scaleX: points, y: points))
        layers.forEach { $0.removeFromSuperlayer() }
        layers = []
        shown = []
        CATransaction.commit()
    }

    func show(_ list: UnsafeBufferPointer<NkSprite>, _ pictures: Pictures) {
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        var used = 0, next = 0
        while next < list.count {
            if used == layers.count {
                let layer = CALayer()
                layer.anchorPoint = .zero
                root.addSublayer(layer)
                layers.append(layer)
                shown.append(nil)
            }
            let first = next
            next += 1
            if !list[first].isPicture {
                while next < list.count, !list[next].isPicture { next += 1 }
                draw(list[first..<next], in: layers[used])
                shown[used] = nil
            } else {
                place(list[first], pictures, in: layers[used], over: shown[used])
                shown[used] = list[first]
            }
            used += 1
        }
        for i in used..<layers.count { layers[i].isHidden = true }
        CATransaction.commit()
    }

    private func place(_ sprite: NkSprite, _ pictures: Pictures, in layer: CALayer, over old: NkSprite?) {
        layer.isHidden = false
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

    private func draw(_ curves: Slice<UnsafeBufferPointer<NkSprite>>, in layer: CALayer) {
        var box = CGRect.null
        for curve in curves where curve.paths > 0 { // text lies on a curve
            var low = curve.points[0], high = low
            for i in 1..<max(1, Int(curve.ends[Int(curve.paths) - 1])) {
                let p = curve.points[i]
                low = NkPoint(x: min(low.x, p.x), y: min(low.y, p.y))
                high = NkPoint(x: max(high.x, p.x), y: max(high.y, p.y))
            }
            box = box.union(CGRect(x: CGFloat(low.x), y: CGFloat(low.y), width: CGFloat(high.x - low.x), height: CGFloat(high.y - low.y))
                .insetBy(dx: -CGFloat(curve.width) / 2, dy: -CGFloat(curve.width) / 2))
        }
        layer.isHidden = box.isNull
        guard !box.isNull else { return }
        // Whole pixels, so that nothing is blurred on its way to the screen.
        let height = CGFloat(nk_scene_height()) * pixels
        let area = CGRect(x: box.minX * pixels, y: height - box.maxY * pixels, width: box.width * pixels, height: box.height * pixels)
            .insetBy(dx: -1, dy: -1).integral
        let ctx = CGContext(data: nil, width: Int(area.width), height: Int(area.height), bitsPerComponent: 8, bytesPerRow: 0,
                            space: CGColorSpace(name: CGColorSpace.sRGB)!,
                            bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
        ctx.concatenate(CGAffineTransform(a: pixels, b: 0, c: 0, d: -pixels, tx: -area.minX, ty: height - area.minY))
        for curve in curves { curve.draw(in: ctx) }
        layer.setAffineTransform(CGAffineTransform(translationX: area.minX / pixels, y: area.minY / pixels))
        layer.bounds = CGRect(x: 0, y: 0, width: area.width / pixels, height: area.height / pixels)
        layer.contentsRect = CGRect(x: 0, y: 0, width: 1, height: 1)
        layer.opacity = 1
        layer.contents = ctx.makeImage()
    }
}
