import Accelerate
import Compression
import CoreGraphics
import Foundation
import IOSurface

/// Opens pictures at the size they have on screen. There is a new one for nearly every frame, so they are in one file, which
/// tools/pack_cels.py writes and describes; the system's own decoder takes four times as long.
enum Cels {
    private static let file = try! Data(contentsOf: Pictures.url("scene.cels"), options: .alwaysMapped)

    static func open(_ cel: Int, _ scale: CGFloat) -> Picture {
        file.withUnsafeBytes { file in
            func number(_ at: Int) -> Int { Int(file.loadUnaligned(fromByteOffset: at, as: UInt32.self)) }
            let at = number(4 + cel * 16), length = number(8 + cel * 16), w = number(12 + cel * 16), h = number(16 + cel * 16)
            let packed = file[(at + 1024)..<(at + length)]
            let indices = UnsafeMutableBufferPointer<UInt8>.allocate(capacity: w * h)
            let pixels = UnsafeMutableBufferPointer<UInt32>.allocate(capacity: w * h)
            defer {
                indices.deallocate()
                pixels.deallocate()
            }
            let unpacked = compression_decode_buffer(indices.baseAddress!, w * h, UnsafeRawBufferPointer(rebasing: packed).bindMemory(to: UInt8.self).baseAddress!, packed.count, nil, COMPRESSION_LZ4)
            precondition(unpacked == w * h)
            let palette = (0..<256).map { file.loadUnaligned(fromByteOffset: at + $0 * 4, as: UInt32.self) }
            palette.withUnsafeBufferPointer { palette in
                let from = indices.baseAddress!, to = pixels.baseAddress!
                for i in 0..<w * h { to[i] = palette[Int(from[i])] }
            }

            return Picture(size: CGSize(width: w, height: h), scale: scale) { small in
                var full = vImage_Buffer(data: pixels.baseAddress!, height: vImagePixelCount(h), width: vImagePixelCount(w), rowBytes: w * 4)
                var small = vImage_Buffer(data: small.surface.baseAddress, height: vImagePixelCount(small.height), width: vImagePixelCount(small.width), rowBytes: small.surface.bytesPerRow)
                vImageScale_ARGB8888(&full, &small, nil, vImage_Flags(kvImageNoFlags))
                vImageClipToAlpha_RGBA8888(&small, &small, vImage_Flags(kvImageNoFlags)) // sharpening may have made an edge brighter than it can be
            }
        }
    }
}

/// A picture at the size it has on screen, where the screen can show it from; a CGImage would be copied for it.
struct Picture {
    let surface: IOSurface
    let size: CGSize          // as shipped
    let width: Int, height: Int // here, with nothing in the column and the row after them
    var bytes: Int { surface.allocationSize }
    /// How much of the surface it takes: its first rows, which are at the top, while a layer counts from the bottom.
    var part: CGRect {
        let w = CGFloat(width) / CGFloat(surface.width), h = CGFloat(height) / CGFloat(surface.height)
        return CGRect(x: 0, y: 1 - h, width: w, height: h)
    }

    fileprivate init(size: CGSize, width: Int, height: Int) {
        surface = Surfaces.take(width, height)
        self.size = size
        self.width = width
        self.height = height
    }
    init(size: CGSize, scale: CGFloat, draw: (Picture) -> Void) {
        self.init(size: size, width: max(1, Int((size.width * scale).rounded())), height: max(1, Int((size.height * scale).rounded())))
        surface.lock(options: [], seed: nil)
        draw(self)
        let row = surface.bytesPerRow
        for y in 0..<height { memset(surface.baseAddress + y * row + width * 4, 0, row - width * 4) }
        memset(surface.baseAddress + height * row, 0, row)
        surface.unlock(options: [], seed: nil)
    }
}

/// To make a surface takes longer than to fill it. Those of pictures that were closed serve the next ones.
enum Surfaces {
    private static var spare: [IOSurface] = []
    private static let turn = NSLock()

    /// One a little larger will do.
    static func take(_ width: Int, _ height: Int) -> IOSurface {
        let w = (width / 64 + 1) * 64, h = height + 1
        turn.lock()
        defer { turn.unlock() }
        let fits = spare.indices.filter { spare[$0].width == w && (h...h * 5 / 4).contains(spare[$0].height) && !spare[$0].isInUse }
        if let best = fits.min(by: { spare[$0].height < spare[$1].height }) { return spare.remove(at: best) }
        let new = IOSurface(properties: [.width: w, .height: h, .bytesPerElement: 4, .pixelFormat: kCVPixelFormatType_32BGRA])!
        IOSurfaceSetValue(new, kIOSurfaceColorSpace, CGColorSpace(name: CGColorSpace.sRGB)!.copyPropertyList()!)
        return new
    }
    static func giveBack(_ surface: IOSurface) {
        turn.lock()
        defer { turn.unlock() }
        spare.append(surface)
        if spare.count > 12 { spare.removeFirst() }
    }
}
