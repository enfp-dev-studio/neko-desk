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

    /// The same placement where both the picture and the scene have y pointing up, as Core Animation and Quartz do.
    func upright(imageHeight: Int) -> CGAffineTransform {
        CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: 0, ty: CGFloat(imageHeight))
            .concatenating(transform)
            .concatenating(CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: 0, ty: nk_scene_height()))
    }
}
