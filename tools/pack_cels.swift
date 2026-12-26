import Accelerate
import Compression
import CoreGraphics
import Foundation
import ImageIO

// Puts the pictures the Mac app opens while the cats move into one file that it maps into memory, at the largest size they have on
// screen: there it has nothing to scale. A PNG takes ten times as long.
// Usage: pack_cels <the app's own copy of assets/>    Writes scene.cels there and removes the PNGs it stands for.
//   UInt32 how many | for each: UInt32 where, how long, width, height, both as shipped | for each: 256 colours, BGRA with the alpha
//   multiplied in, LZ4 of a byte a pixel, and what is missing to 4 bytes
let largest = 0.84 // large on a Retina screen: 0.3 x 1.4 x 2
let rounds = 3     // the colours get no better after that

func scaled(_ image: CGImage) -> (pixels: [UInt32], width: Int, height: Int) {
    let w = image.width, h = image.height
    var full = [UInt32](repeating: 0, count: w * h)
    full.withUnsafeMutableBytes {
        CGContext(data: $0.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: CGColorSpace(name: CGColorSpace.sRGB)!,
                  bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
            .draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
    }
    let width = max(1, Int((Double(w) * largest).rounded())), height = max(1, Int((Double(h) * largest).rounded()))
    var pixels = [UInt32](repeating: 0, count: width * height)
    full.withUnsafeMutableBytes { full in
        pixels.withUnsafeMutableBytes { pixels in
            var from = vImage_Buffer(data: full.baseAddress!, height: vImagePixelCount(h), width: vImagePixelCount(w), rowBytes: w * 4)
            var to = vImage_Buffer(data: pixels.baseAddress!, height: vImagePixelCount(height), width: vImagePixelCount(width), rowBytes: width * 4)
            vImageScale_ARGB8888(&from, &to, nil, vImage_Flags(kvImageNoFlags))
            vImageClipToAlpha_RGBA8888(&to, &to, vImage_Flags(kvImageNoFlags)) // sharpening may have made an edge brighter than it can be
        }
    }
    return (pixels, width, height)
}

/// The 256 colours nearest to all there are, clear first, and which of them every pixel has.
func reduced(_ pixels: [UInt32]) -> (palette: [UInt32], indices: [UInt8]) {
    var often: [UInt32: Float] = [0: 1]
    for pixel in pixels { often[pixel, default: 0] += 1 }
    let all = often.keys.sorted(), weights = all.map { often[$0]! }
    let colours = all.map { SIMD4<Float>(Float($0 & 255), Float($0 >> 8 & 255), Float($0 >> 16 & 255), Float($0 >> 24)) }
    var palette: [SIMD4<Float>] = [], furthest = 0
    var far = [Float](repeating: .infinity, count: all.count)
    while palette.count < min(256, all.count) { // the next one is what is worst off with those before it
        let next = colours[furthest]
        palette.append(next)
        var most: Float = -1
        for i in all.indices {
            let d = colours[i] - next
            far[i] = min(far[i], (d * d).sum())
            let worth = far[i] * weights[i].squareRoot()
            if worth > most { (most, furthest) = (worth, i) }
        }
    }
    var nearest = [UInt8](repeating: 0, count: all.count)
    for round in 0...rounds {
        var sum = [SIMD4<Float>](repeating: .zero, count: palette.count), weight = [Float](repeating: 0, count: palette.count)
        for i in all.indices {
            var least = Float.infinity, best = 0
            for k in palette.indices {
                let d = colours[i] - palette[k], far = (d * d).sum()
                if far < least { (least, best) = (far, k) }
            }
            nearest[i] = UInt8(best)
            sum[best] += colours[i] * weights[i]
            weight[best] += weights[i]
        }
        if round < rounds { for k in palette.indices.dropFirst() where weight[k] > 0 { palette[k] = sum[k] / weight[k] } }
    }
    nearest[0] = 0
    let index = Dictionary(uniqueKeysWithValues: zip(all, nearest))
    let packed = palette.map { colour -> UInt32 in
        let c = colour.rounded(.toNearestOrEven), a = c.w // no colour may be brighter than its alpha
        return UInt32(min(c.x, a)) | UInt32(min(c.y, a)) << 8 | UInt32(min(c.z, a)) << 16 | UInt32(a) << 24
    }
    return (packed + [UInt32](repeating: 0, count: 256 - packed.count), pixels.map { index[$0]! })
}

func bytes<T>(_ values: [T]) -> Data { values.withUnsafeBytes { Data($0) } }

struct Motion: Decodable { let pictures: [String], shapes: Int }
let assets = URL(fileURLWithPath: CommandLine.arguments[1])
let motion = try JSONDecoder().decode(Motion.self, from: Data(contentsOf: assets.appendingPathComponent("motion.json")))
let files = motion.pictures[motion.shapes...].map { assets.appendingPathComponent($0 + ".png") }
var cels = [(width: Int, height: Int, data: Data)](repeating: (0, 0, Data()), count: files.count)
let turn = NSLock()
DispatchQueue.concurrentPerform(iterations: files.count) { i in
    autoreleasepool {
        let image = CGImageSourceCreateImageAtIndex(CGImageSourceCreateWithURL(files[i] as CFURL, nil)!, 0, nil)!
        let (palette, indices) = reduced(scaled(image).pixels)
        var packed = [UInt8](repeating: 0, count: indices.count + 4096)
        let length = compression_encode_buffer(&packed, packed.count, indices, indices.count, nil, COMPRESSION_LZ4)
        precondition(length > 0, files[i].path)
        let data = bytes(palette) + packed[..<((length + 3) / 4 * 4)]
        turn.lock()
        cels[i] = (image.width, image.height, data)
        turn.unlock()
    }
}
var head = [UInt32(cels.count)], at = 4 + 16 * cels.count
for cel in cels {
    head += [at, cel.data.count, cel.width, cel.height].map(UInt32.init)
    at += cel.data.count
}
try cels.reduce(into: bytes(head)) { $0.append($1.data) }.write(to: assets.appendingPathComponent("scene.cels"))
for file in files + [assets.appendingPathComponent("motion.json")] { try FileManager.default.removeItem(at: file) }
