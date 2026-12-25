import AppKit

/// The square picture of today's kneads, ready to save or paste.
enum Card {
    private static let side = 1080

    static func draw(count: Int64, pictures: Pictures) -> CGImage {
        let ctx = CGContext(data: nil, width: side, height: side, bitsPerComponent: 8, bytesPerRow: 0,
                            space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
        ctx.interpolationQuality = .high
        let whole = CGRect(x: 0, y: 0, width: side, height: side)
        ctx.setFillColor(CGColor(srgbRed: 0.847, green: 0.816, blue: 0.945, alpha: 1))
        ctx.fill(whole)

        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: false)
        let ink = NSColor(srgbRed: 0.16, green: 0.13, blue: 0.24, alpha: 1)
        let title = write(text(NK_T_CARD_TITLE), 52, .bold, ink.withAlphaComponent(0.75))
        title.draw(at: CGPoint(x: (CGFloat(side) - title.size().width) / 2, y: 950))
        let number = NSMutableAttributedString(attributedString: write(count.formatted(), 170, .heavy, ink))
        number.append(write(text(NK_T_CARD_UNIT), 64, .bold, ink))
        number.draw(at: CGPoint(x: (CGFloat(side) - number.size().width) / 2, y: 755))

        // The strip at the bottom: who they are, and the way to the phone app.
        let qr = CGRect(x: 850, y: 40, width: 190, height: 190)
        ctx.setFillColor(.white)
        ctx.addPath(CGPath(roundedRect: qr.insetBy(dx: -10, dy: -10), cornerWidth: 22, cornerHeight: 22, transform: nil))
        ctx.fillPath()
        ctx.interpolationQuality = .none
        ctx.draw(Pictures.load("qr-app.png"), in: qr)
        ctx.interpolationQuality = .high
        let area = CGRect(x: 48, y: 40, width: 760, height: 150)
        let foot = NSMutableAttributedString(attributedString: write(text(NK_T_CARD_QR) + "\n", 40, .bold, ink))
        foot.append(write(text(NK_T_CARD_FOOT), 30, .medium, ink.withAlphaComponent(0.75)))
        foot.draw(with: area, options: .usesLineFragmentOrigin)
        NSGraphicsContext.restoreGraphicsState()

        let core = nk_create(1)!
        defer { nk_destroy(core) }
        pictures.describe(to: core)
        nk_pose_for_card(core)
        let content = nk_content(core)
        let k = 980 / content.w
        ctx.translateBy(x: CGFloat(side) / 2 - (content.x + content.w / 2) * k, y: 270 - (nk_scene_height() - content.y - content.h) * k)
        ctx.scaleBy(x: k, y: k)
        for sprite in sprites(of: core) {
            if sprite.isCurve {
                ctx.saveGState()
                ctx.concatenate(CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: 0, ty: nk_scene_height()))
                sprite.drawCurve(in: ctx)
                ctx.restoreGState()
                continue
            }
            let image = pictures.originals[Int(sprite.image)]
            ctx.saveGState()
            ctx.setAlpha(CGFloat(sprite.alpha))
            ctx.concatenate(sprite.upright)
            ctx.clip(to: CGRect(x: 0, y: 0, width: CGFloat(image.width), height: CGFloat(sprite.rows)))
            ctx.draw(image, in: CGRect(x: 0, y: CGFloat(sprite.rows) - CGFloat(image.height),
                                       width: CGFloat(image.width), height: CGFloat(image.height)))
            ctx.restoreGState()
        }
        return ctx.makeImage()!
    }

    private static func write(_ s: String, _ size: CGFloat, _ weight: NSFont.Weight, _ color: NSColor) -> NSAttributedString {
        let plain = NSFont.systemFont(ofSize: size, weight: weight)
        let font = plain.fontDescriptor.withDesign(.rounded).flatMap { NSFont(descriptor: $0, size: size) } ?? plain
        return NSAttributedString(string: s, attributes: [.font: font, .foregroundColor: color])
    }
}
