import AppKit
import IOSurface

/// The pictures the core draws, at the size they have on screen. Only those in use, and the last few, are open.
final class Pictures {
    private var open = [Picture?](repeating: nil, count: Int(nk_image_count())), count = 0 // one for each picture there is
    private var used = [Int](repeating: .max, count: Int(nk_image_count())) // in which frame, last; nothing for those that stay
    private var coming: Set<Int32> = []
    private var bytes = 0, frame = 0, scale: CGFloat = 1
    private var size = 0 // which of them `coming` is for
    private let reader = DispatchQueue(label: "pictures", qos: .userInitiated)
    private(set) var late = 0 // how many had to be opened on the spot

    /// Enough for all that three cats do sitting, at the largest size, or for everything they do at the normal one.
    private static let room = 104 << 20
    private static let small = 64 << 10 // faces and the like stay open, and what every scene has: there are not many

    static func url(_ path: String) -> URL {
        Bundle.main.resourceURL!.appendingPathComponent("assets/" + path)
    }
    static func load(_ path: String) -> CGImage {
        let source = CGImageSourceCreateWithURL(url(path) as CFURL, nil)!
        // Decoded only while it is being drawn: the scaled copies are what stays in memory.
        return CGImageSourceCreateImageAtIndex(source, 0, [kCGImageSourceShouldCache: false] as CFDictionary)!
    }
    /// As shipped.
    static func load(_ image: Int32) -> CGImage {
        guard image >= nk_shape_count() else { return load(String(cString: nk_image_path(image))) }
        let picture = read(image, 1)
        return canvas(picture.width, picture.height, picture.surface).makeImage()!
    }

    static func describe(to core: OpaquePointer) {
        for i in 0..<nk_shape_count() {
            let image = load(i), w = image.width, h = image.height
            var alpha = [UInt8](repeating: 0, count: w * h)
            alpha.withUnsafeMutableBytes { bytes in
                let ctx = CGContext(data: bytes.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w,
                                    space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.alphaOnly.rawValue)!
                ctx.draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
            }
            nk_set_image(core, i, Int32(w), Int32(h), alpha, Int32(w))
        }
    }

    func scale(to factor: CGFloat) {
        guard factor != scale else { return }
        scale = factor
        size += 1
        open = open.map { _ in nil }
        used = used.map { _ in .max }
        count = 0
        coming = []
        bytes = 0
    }

    /// Whatever is on screen has to be asked for in every frame, or its place is given to another one.
    subscript(image: Int32) -> Picture {
        let i = Int(image)
        if open[i] == nil {
            late += 1
            keep(image, Pictures.read(image, scale))
        }
        if used[i] != .max { used[i] = frame }
        return open[i]!
    }

    /// Opens them in the background, for the frames to come. This is the end of a frame.
    func prepare(_ images: UnsafeBufferPointer<Int32>) {
        let each = count == 0 ? 0 : bytes / count // on the average
        for (i, image) in images.enumerated() where i * each < Pictures.room / 4 * 3 { // no more than there is room for
            if open[Int(image)] != nil {
                if used[Int(image)] != .max { used[Int(image)] = frame }
            } else if coming.insert(image).inserted {
                makeRoom()
                reader.async { [scale, size] in
                    let read = Pictures.read(image, scale)
                    DispatchQueue.main.async { [self] in
                        guard size == self.size else { return }
                        coming.remove(image)
                        if open[Int(image)] == nil { keep(image, read) }
                    }
                }
            }
        }
        frame += 1
    }

    private func keep(_ image: Int32, _ read: Picture) {
        open[Int(image)] = read
        used[Int(image)] = image >= nk_shape_count() && read.bytes > Pictures.small ? frame : .max
        count += 1
        bytes += read.bytes
    }
    /// Also for what is coming, which gets the places of those that go. Nothing goes that is on screen or was just asked for.
    private func makeRoom() {
        let each = count == 0 ? 0 : bytes / count
        while bytes + coming.count * each > Pictures.room {
            var oldest = 0
            for i in used.indices where used[i] < used[oldest] { oldest = i }
            guard used[oldest] < frame, let gone = open[oldest] else { return }
            bytes -= gone.bytes
            open[oldest] = nil
            used[oldest] = .max
            count -= 1
            Surfaces.giveBack(gone.surface)
        }
    }

    private static func read(_ i: Int32, _ scale: CGFloat) -> Picture {
        autoreleasepool {
            guard i < nk_shape_count() else { return Cels.open(Int(i - nk_shape_count()), scale) }
            let image = load(i)
            return Picture(size: CGSize(width: image.width, height: image.height), scale: scale) {
                let ctx = canvas($0.width, $0.height, $0.surface), all = CGRect(x: 0, y: 0, width: $0.width, height: $0.height)
                ctx.interpolationQuality = .high
                ctx.clear(all)
                ctx.draw(image, in: all)
            }
        }
    }
    private static func canvas(_ w: Int, _ h: Int, _ surface: IOSurface? = nil) -> CGContext {
        CGContext(data: surface?.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: surface?.bytesPerRow ?? 0,
                  space: CGColorSpace(name: CGColorSpace.sRGB)!,
                  bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
    }

    /// A word with the middle of its capitals in the middle of the picture. One unit of `size` is `pixels` wide.
    static func write(_ word: String, size: CGFloat, color: UInt32, pixels: CGFloat) -> CGImage {
        let font = NSFont.systemFont(ofSize: size * pixels, weight: .heavy)
        let rgb = [16, 8, 0].map { CGFloat(color >> $0 & 0xFF) / 255 }
        let paint = NSColor(srgbRed: rgb[0], green: rgb[1], blue: rgb[2], alpha: 1)
        let line = CTLineCreateWithAttributedString(NSAttributedString(string: word, attributes: [.font: font, .foregroundColor: paint]))
        let wide = CTLineGetTypographicBounds(line, nil, nil, nil)
        let ctx = canvas(Int(wide.rounded(.up)) + 4, Int((font.pointSize * 1.6).rounded(.up)))
        ctx.textPosition = CGPoint(x: (CGFloat(ctx.width) - wide) / 2, y: (CGFloat(ctx.height) - font.capHeight) / 2)
        CTLineDraw(line, ctx)
        return ctx.makeImage()!
    }
}

func sprites(of core: OpaquePointer) -> UnsafeBufferPointer<NkSprite> {
    var list: UnsafePointer<NkSprite>?
    let n = nk_sprites(core, &list)
    return UnsafeBufferPointer(start: list, count: Int(n))
}

func soon(of core: OpaquePointer) -> UnsafeBufferPointer<Int32> {
    var list: UnsafePointer<Int32>?
    let n = nk_soon(core, &list)
    return UnsafeBufferPointer(start: list, count: Int(n))
}

extension NkSprite {
    var transform: CGAffineTransform {
        CGAffineTransform(a: CGFloat(a), b: CGFloat(b), c: CGFloat(c), d: CGFloat(d), tx: CGFloat(tx), ty: CGFloat(ty))
    }

    /// The same placement where both the picture, down to `height`, and the scene, down to `scene`, have y pointing up, as in
    /// Core Animation and Quartz.
    func upright(height: CGFloat, scene: CGFloat) -> CGAffineTransform {
        CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: 0, ty: height)
            .concatenating(transform)
            .concatenating(CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: 0, ty: scene))
    }
}
