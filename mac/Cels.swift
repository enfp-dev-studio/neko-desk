import Accelerate
import Compression
import CoreGraphics
import Foundation
import IOSurface

/// Opens pictures at the size they have on screen. There is a new one for nearly every frame, so they are in one file, which
/// tools/pack_cels.swift writes and describes, at the largest size there is. Smaller ones are scaled from that.
enum Cels {
    private static let file = try! Data(contentsOf: Pictures.url("scene.cels"), options: .alwaysMapped)
    private static let largest = 0.84 // as in tools/pack_cels.swift

    static func open(_ cel: Int, _ scale: CGFloat) -> Picture {
        file.withUnsafeBytes { file in
            let head = file.baseAddress!.advanced(by: 4 + cel * 16).assumingMemoryBound(to: UInt32.self)
            let at = Int(head[0]), length = Int(head[1]), size = CGSize(width: Int(head[2]), height: Int(head[3]))
            let w = Picture.pixels(size.width, largest), h = Picture.pixels(size.height, largest)
            let palette = file.baseAddress!.advanced(by: at).assumingMemoryBound(to: UInt32.self)
            let indices = UnsafeMutablePointer<UInt8>.allocate(capacity: w * h)
            defer { indices.deallocate() }
            let unpacked = compression_decode_buffer(indices, w * h, file.baseAddress!.advanced(by: at + 1024).assumingMemoryBound(to: UInt8.self), length - 1024, nil, COMPRESSION_LZ4)
            precondition(unpacked == w * h)
            func paint(_ to: UnsafeMutablePointer<UInt32>, _ row: Int) {
                for y in 0..<h {
                    let from = indices + y * w, to = to + y * row
                    for x in 0..<w { to[x] = palette[Int(from[x])] }
                }
            }

            return Picture(size: size, scale: scale) { here in
                let row = here.surface.bytesPerRow
                if here.width == w && here.height == h {
                    paint(here.surface.baseAddress.assumingMemoryBound(to: UInt32.self), row / 4)
                    return
                }
                let pixels = UnsafeMutablePointer<UInt32>.allocate(capacity: w * h)
                defer { pixels.deallocate() }
                paint(pixels, w)
                var full = vImage_Buffer(data: pixels, height: vImagePixelCount(h), width: vImagePixelCount(w), rowBytes: w * 4)
                var small = vImage_Buffer(data: here.surface.baseAddress, height: vImagePixelCount(here.height), width: vImagePixelCount(here.width), rowBytes: row)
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

    static func pixels(_ length: CGFloat, _ scale: CGFloat) -> Int { max(1, Int((length * scale).rounded())) }

    fileprivate init(size: CGSize, width: Int, height: Int) {
        surface = Surfaces.take(width, height)
        self.size = size
        self.width = width
        self.height = height
    }
    init(size: CGSize, scale: CGFloat, draw: (Picture) -> Void) {
        self.init(size: size, width: Picture.pixels(size.width, scale), height: Picture.pixels(size.height, scale))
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

    /// There are only a few sizes, so that one of them fits, or one a little larger.
    static func take(_ width: Int, _ height: Int) -> IOSurface {
        let w = (width / 128 + 1) * 128, h = (height / 32 + 1) * 32
        turn.lock()
        defer { turn.unlock() }
        let fits = spare.indices.filter { (w...w * 4 / 3).contains(spare[$0].width) && (h...h * 4 / 3).contains(spare[$0].height) && !spare[$0].isInUse }
        if let best = fits.min(by: { spare[$0].allocationSize < spare[$1].allocationSize }) { return spare.remove(at: best) }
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
