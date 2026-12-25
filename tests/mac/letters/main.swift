// What keys type on many layouts, against what is printed on such keyboards.
//   swiftc mac/Letters.swift tests/mac/letters/main.swift -o build/letters && build/letters
// With --switch it also changes the input source of this Mac for a moment, so that is for the machines of GitHub Actions.
import Carbon.HIToolbox
import Foundation

var failed = 0
func check(_ name: String, _ got: String, _ wanted: String) {
    print(got == wanted ? "ok  " : "FAIL", name, ":", got, got == wanted ? "" : "instead of \(wanted)")
    if got != wanted { failed += 1 }
}

let row = [0x0C, 0x0D, 0x0E, 0x0F, 0x11, 0x00, 0x05, 0x12, 0x21] // where a US keyboard has Q W E R T A G 1 [
let ansi: Int64 = 40, layouts: [(String, String, String)] = [
    ("US", "Q W E R T A G 1 [", "Q W E R T A G ! {"),
    ("2SetHangul", "ㅂ ㅈ ㄷ ㄱ ㅅ ㅁ ㅎ 1 [", "ㅃ ㅉ ㄸ ㄲ ㅆ ㅁ ㅎ ! {"),
    ("3SetHangul", "ㅅ ㄹ ㅕ ㅐ ㅓ ㅇ ㅡ ㅎ (", "ㅍ ㅌ ㄵ ㅀ ㄽ ㄷ ㅒ ㄲ %"),
    ("French", "A Z E R T Q G & ^", "A Z E R T Q G 1 ¨"),
    ("German", "Q W E R T A G 1 Ü", "Q W E R T A G ! Ü"),
    ("Dvorak", "' , . P Y A I 1 /", "\" < > P Y A I ! ?"),
    ("Russian", "Й Ц У К Е Ф П 1 Х", "Й Ц У К Е Ф П ! Х"),
    ("ZhuyinBopomofo", "ㄆ ㄊ ㄍ ㄐ ㄔ ㄇ ㄕ ㄅ 「", "Q W E R T A G ! 『"),
]
for (name, plain, shifted) in layouts {
    let source = Letters.find("com.apple.keylayout." + name)!
    let data = Unmanaged<CFData>.fromOpaque(TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData)).takeUnretainedValue() as Data
    for (shift, wanted) in [(false, plain), (true, shifted)] {
        check(name + (shift ? " with shift" : ""), row.map { Letters.typed(by: $0, shift: shift, keyboard: ansi, layout: data) ?? "-" }.joined(separator: " "), wanted)
    }
}

if CommandLine.arguments.contains("--switch") {
    TISEnableInputSource(Letters.find("com.apple.inputmethod.Korean")!) // its modes can only be enabled after it
    for (id, wanted) in [("com.apple.inputmethod.Korean.2SetKorean", "ㅎ"), ("com.apple.keylayout.French", "G"), ("com.apple.keylayout.ABC", "G")] {
        let source = Letters.find(id)!
        TISEnableInputSource(source)
        let status = TISSelectInputSource(source)
        RunLoop.main.run(until: Date(timeIntervalSinceNow: 1))
        check("the key G with \(id) selected (\(status))", Letters.typed(by: 0x05, shift: false, keyboard: ansi) ?? "-", wanted)
    }
}
exit(failed == 0 ? 0 : 1)
