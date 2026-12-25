import AppKit

/// Every picture the core draws, as shipped and scaled once for the size it has on screen.
final class Pictures {
    let originals: [CGImage]
    private(set) var scaled: [CGImage]

    init() {
        originals = (0..<nk_image_count()).map { i in
            Pictures.load(String(cString: nk_image_path(i)))
        }
        scaled = originals
    }

    static func url(_ path: String) -> URL {
        Bundle.main.resourceURL!.appendingPathComponent("assets/" + path)
    }
    static func load(_ path: String) -> CGImage {
        let source = CGImageSourceCreateWithURL(url(path) as CFURL, nil)!
        // Decoded only while it is being drawn: the scaled copies are what stays in memory.
        return CGImageSourceCreateImageAtIndex(source, 0, [kCGImageSourceShouldCache: false] as CFDictionary)!
    }

    func describe(to core: OpaquePointer) {
        for (i, image) in originals.enumerated() {
            let w = image.width, h = image.height
            var alpha = [UInt8](repeating: 0, count: w * h)
            alpha.withUnsafeMutableBytes { bytes in
                let ctx = CGContext(data: bytes.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w,
                                    space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.alphaOnly.rawValue)!
                ctx.draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
            }
            nk_set_image(core, Int32(i), Int32(w), Int32(h), alpha, Int32(w))
        }
    }

    func scale(to factor: CGFloat) {
        scaled = originals.map { image in
            let w = max(1, Int((CGFloat(image.width) * factor).rounded()))
            let h = max(1, Int((CGFloat(image.height) * factor).rounded()))
            let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0,
                                space: CGColorSpace(name: CGColorSpace.sRGB)!,
                                bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
            ctx.interpolationQuality = .high
            ctx.draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
            return ctx.makeImage()!
        }
    }

    /// A word with the middle of its capitals in the middle of the picture. One unit of `size` is `pixels` wide.
    static func write(_ word: String, size: CGFloat, color: UInt32, pixels: CGFloat) -> CGImage {
        let font = NSFont.systemFont(ofSize: size * pixels, weight: .heavy)
        let rgb = [16, 8, 0].map { CGFloat(color >> $0 & 0xFF) / 255 }
        let paint = NSColor(srgbRed: rgb[0], green: rgb[1], blue: rgb[2], alpha: 1)
        let line = CTLineCreateWithAttributedString(NSAttributedString(string: word, attributes: [.font: font, .foregroundColor: paint]))
        let wide = CTLineGetTypographicBounds(line, nil, nil, nil)
        let w = Int(wide.rounded(.up)) + 4, h = Int((font.pointSize * 1.6).rounded(.up))
        let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!,
                            bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
        ctx.textPosition = CGPoint(x: (CGFloat(w) - wide) / 2, y: (CGFloat(h) - font.capHeight) / 2)
        CTLineDraw(line, ctx)
        return ctx.makeImage()!
    }
}

func sprites(of core: OpaquePointer) -> UnsafeBufferPointer<NkSprite> {
    var list: UnsafePointer<NkSprite>?
    let n = nk_sprites(core, &list)
    return UnsafeBufferPointer(start: list, count: Int(n))
}

extension NkSprite {
    var transform: CGAffineTransform {
        CGAffineTransform(a: CGFloat(a), b: CGFloat(b), c: CGFloat(c), d: CGFloat(d), tx: CGFloat(tx), ty: CGFloat(ty))
    }

    /// The same placement where both the picture, down to `height`, and the scene have y pointing up, as in Core Animation and Quartz.
    func upright(height: CGFloat) -> CGAffineTransform {
        CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: 0, ty: height)
            .concatenating(transform)
            .concatenating(CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: 0, ty: nk_scene_height()))
    }
}
