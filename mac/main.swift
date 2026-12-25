import AppKit

// Test and filming options. Without them the app runs exactly the same way, only with real keys.
//   --script <file>   key presses and petting on a timeline (see nk_script in core/neko.h)
//   --speed <n>       resting time runs n times faster
//   --lang ko|en|ja   instead of the system language
// Any saved setting can also be overridden for one run, e.g. -cats 7 -size 1 -greeted YES
enum Options {
    static func value(_ name: String) -> String? {
        let args = CommandLine.arguments
        guard let i = args.firstIndex(of: name), i + 1 < args.count else { return nil }
        return args[i + 1]
    }
    static let script = value("--script")
    static let speed = Double(value("--speed") ?? "1") ?? 1
    static let language = nk_language(value("--lang") ?? Locale.preferredLanguages.first ?? "en")
}

func text(_ id: Int) -> String { String(cString: nk_text(Options.language, Int32(id))) }

let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.setActivationPolicy(.accessory)
app.run()
