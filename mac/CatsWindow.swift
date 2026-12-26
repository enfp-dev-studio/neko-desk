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

/// Shows the core's sprite list, one layer for each, so a frame only changes a few transforms.
final class SceneView: NSView {
    var onMouseDown: ((NSEvent) -> Void)?
    var onMouseDragged: ((NSEvent) -> Void)?
    var onMouseUp: ((NSEvent) -> Void)?
    var onMenu: ((NSEvent) -> Void)?

    private let root = CALayer()
    private var layers: [CALayer] = []
    private var shown: [(sprite: NkSprite, word: String)?] = [] // per layer
    private var pixels: CGFloat = 1 // of the screen, per scene unit
    private var height: CGFloat = 0 // of the scene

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

    func show(_ core: OpaquePointer, _ pictures: Pictures) {
        let list = sprites(of: core)
        height = nk_scene_height(core)
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        var written: [String: Any] = [:] // letters that are on screen already, in whichever layer
        for case let (layer, old?) in zip(layers, shown) where old.sprite.image == NK_TEXT { written[old.word] = layer.contents }
        for (i, sprite) in list.enumerated() {
            if i == layers.count {
                let layer = CALayer()
                layer.anchorPoint = .zero
                root.addSublayer(layer)
                layers.append(layer)
                shown.append(nil)
            }
            show(sprite, pictures, written, in: layers[i], over: shown[i])
            shown[i] = (sprite, sprite.text.map { String(cString: $0) } ?? "")
        }
        for i in list.count..<max(list.count, layers.count) where shown[i] != nil {
            layers[i].isHidden = true
            layers[i].contents = nil // neither a letter nor a picture, whose place another one may get
            shown[i] = nil
        }
        CATransaction.commit()
    }

    private func show(_ sprite: NkSprite, _ pictures: Pictures, _ written: [String: Any], in layer: CALayer, over old: (sprite: NkSprite, word: String)?) {
        if old == nil { layer.isHidden = false }
        let fresh: Bool
        if sprite.image == NK_TEXT {
            let word = String(cString: sprite.text)
            fresh = old?.sprite.image != sprite.image || old!.word != word || old!.sprite.size != sprite.size
            if fresh {
                let image = written[word].map { $0 as! CGImage } ?? Pictures.write(word, size: CGFloat(sprite.size), color: sprite.color, pixels: pixels)
                layer.bounds = CGRect(x: 0, y: 0, width: CGFloat(image.width) / pixels, height: CGFloat(image.height) / pixels)
                layer.contents = image
                layer.contentsRect = CGRect(x: 0, y: 0, width: 1, height: 1)
            }
        } else {
            let picture = pictures[sprite.image]
            fresh = old?.sprite.image != sprite.image
            if fresh {
                layer.bounds = CGRect(origin: .zero, size: picture.size)
                layer.contents = picture.surface
                layer.contentsRect = picture.part
            }
        }
        if fresh || old!.sprite.transform != sprite.transform {
            // The middle of a word is what the core places, the top left corner of a picture.
            if sprite.image == NK_TEXT {
                let middle = CGAffineTransform(translationX: -layer.bounds.midX, y: layer.bounds.midY)
                layer.setAffineTransform(middle.concatenating(sprite.upright(height: layer.bounds.height, scene: height)))
            } else {
                layer.setAffineTransform(sprite.upright(height: layer.bounds.height, scene: height))
            }
        }
        if old?.sprite.alpha != sprite.alpha { layer.opacity = sprite.alpha }
    }
}
