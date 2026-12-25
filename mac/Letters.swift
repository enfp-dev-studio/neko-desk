import Carbon.HIToolbox

/// What a key types with the keyboard layout in use, for the keycap that floats up. The answer is handed on and forgotten.
enum Letters {
    /// Input methods for scripts whose letters sit right on the keys, and the system's own layout with the same letters.
    private static let layouts = [
        "com.apple.inputmethod.Korean.2SetKorean": "com.apple.keylayout.2SetHangul",
        "com.apple.inputmethod.Korean.3SetKorean": "com.apple.keylayout.3SetHangul",
        "com.apple.inputmethod.Korean.390Sebulshik": "com.apple.keylayout.390Hangul",
        "com.apple.inputmethod.Korean.GongjinCheongRomaja": "com.apple.keylayout.GJCRomaja",
        "com.apple.inputmethod.Korean.HNCRomaja": "com.apple.keylayout.HNCRomaja",
        "com.apple.inputmethod.TCIM.Zhuyin": "com.apple.keylayout.ZhuyinBopomofo",
        "com.apple.inputmethod.TCIM.ZhuyinEten": "com.apple.keylayout.ZhuyinEten",
    ]
    private static var used: (source: String, layout: Data?)? // of the input source asked about last

    static func typed(by keycode: Int, shift: Bool, keyboard: Int64) -> String? {
        let source = TISCopyCurrentKeyboardInputSource().takeRetainedValue()
        let id = name(of: source)
        if used?.source != id { used = (id, layout(for: id)) }
        guard let layout = used?.layout else { return nil }
        return typed(by: keycode, shift: shift, keyboard: keyboard, layout: layout)
    }

    /// Other input methods, such as Japanese by romaji, type the letters of the layout under them.
    private static func layout(for id: String) -> Data? {
        let source = layouts[id].flatMap(find) ?? TISCopyCurrentKeyboardLayoutInputSource().takeRetainedValue()
        return TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData).map {
            Unmanaged<CFData>.fromOpaque($0).takeUnretainedValue() as Data
        }
    }
    static func find(_ id: String) -> TISInputSource? {
        let filter = [kTISPropertyInputSourceID as String: id] as CFDictionary
        return (TISCreateInputSourceList(filter, true)?.takeRetainedValue() as? [TISInputSource])?.first
    }
    private static func name(of source: TISInputSource) -> String {
        Unmanaged<CFString>.fromOpaque(TISGetInputSourceProperty(source, kTISPropertyInputSourceID)).takeUnretainedValue() as String
    }

    static func typed(by keycode: Int, shift: Bool, keyboard: Int64, layout: Data) -> String? {
        var letters = [UniChar](repeating: 0, count: 4), count = 0
        var dead: UInt32 = 0 // our own; accents being typed elsewhere are not touched
        let status = layout.withUnsafeBytes {
            UCKeyTranslate($0.baseAddress!.assumingMemoryBound(to: UCKeyboardLayout.self), UInt16(keycode), UInt16(kUCKeyActionDisplay),
                           UInt32(shift ? shiftKey >> 8 : 0), UInt32(keyboard), OptionBits(kUCKeyTranslateNoDeadKeysMask),
                           &dead, letters.count, &count, &letters)
        }
        guard status == noErr, count > 0 else { return nil }
        let typed = String(String.UnicodeScalarView(String(utf16CodeUnits: letters, count: count).unicodeScalars.map(standing)))
        guard !typed.unicodeScalars.contains(where: { $0.properties.generalCategory == .control || $0.properties.isWhitespace }) else { return nil }
        let capital = typed.uppercased() // as on a keycap
        return capital.count == 1 ? capital : typed
    }

    /// Three-set Korean layouts type the parts of a syllable; on its own each is written as a plain letter.
    private static func standing(_ letter: Unicode.Scalar) -> Unicode.Scalar {
        let first = Array("ㄱㄲㄴㄷㄸㄹㅁㅂㅃㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ".unicodeScalars), last = Array("ㄱㄲㄳㄴㄵㄶㄷㄹㄺㄻㄼㄽㄾㄿㅀㅁㅂㅄㅅㅆㅇㅈㅊㅋㅌㅍㅎ".unicodeScalars)
        switch letter.value {
        case 0x1100...0x1112: return first[Int(letter.value - 0x1100)]
        case 0x1161...0x1175: return Unicode.Scalar(letter.value - 0x1161 + 0x314F)!
        case 0x11A8...0x11C2: return last[Int(letter.value - 0x11A8)]
        default: return letter
        }
    }
}
