import AppKit
import Carbon.HIToolbox

/// Tells which of the cats' keys go down and up.
/// It listens through the system's listen-only event tap, and only once Input Monitoring is allowed for this app.
/// A key code is turned into one of the cats' few keys and what it shows on arrival, and goes no further than `listen`.
final class Keys {
    private let core: OpaquePointer
    private let onKey: (_ key: Int32, _ down: Bool, _ shows: String?) -> Void
    private let onLost: () -> Void
    private var tap: CFMachPort?
    private var modifiers: Set<Int> = [] // the ones that are down; the system only says that something about them changed

    /// `onLost`: some releases may have been missed.
    init(core: OpaquePointer, onKey: @escaping (Int32, Bool, String?) -> Void, onLost: @escaping () -> Void) {
        self.core = core
        self.onKey = onKey
        self.onLost = onLost
        Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [unowned self] _ in start() } // allowed later, or stopped by the system
        start()
    }

    static var allowed: Bool { CGPreflightListenEventAccess() }

    /// True while a password field, in any app, keeps the keyboard to itself.
    static var isPrivate: Bool { IsSecureEventInputEnabled() }

    /// Which modifiers were down, after a while of not hearing about them.
    func forget() { modifiers = [] }

    private func start() {
        if let tap, CFMachPortIsValid(tap) {
            if !CGEvent.tapIsEnabled(tap: tap) { CGEvent.tapEnable(tap: tap, enable: true) }
            return
        }
        guard Keys.allowed else { return }
        let types: [CGEventType] = [.keyDown, .keyUp, .flagsChanged]
        tap = CGEvent.tapCreate(tap: .cgSessionEventTap, place: .headInsertEventTap, options: .listenOnly,
                                eventsOfInterest: types.reduce(0) { $0 | 1 << $1.rawValue },
                                callback: { _, type, event, keys in
                                    Unmanaged<Keys>.fromOpaque(keys!).takeUnretainedValue().listen(type, event)
                                    return Unmanaged.passUnretained(event)
                                }, userInfo: Unmanaged.passUnretained(self).toOpaque())
        guard let tap else { return }
        CFRunLoopAddSource(CFRunLoopGetMain(), CFMachPortCreateRunLoopSource(nil, tap, 0), .commonModes)
    }

    private func listen(_ type: CGEventType, _ event: CGEvent) {
        guard type == .keyDown || type == .keyUp || type == .flagsChanged else { // the system switched the tap off
            forget()
            onLost()
            return start()
        }
        guard event.getIntegerValueField(.keyboardEventAutorepeat) == 0, !Keys.isPrivate else { return }
        let code = Int(event.getIntegerValueField(.keyboardEventKeycode))
        let keyboard = event.getIntegerValueField(.keyboardEventKeyboardType), shape = Keys.shape(ofKeyboard: keyboard)
        let key = nk_key_for_mac(core, Int32(code), shape)
        let name = nk_key_name_for_mac(Int32(code), shape).map { String(cString: $0) }
        guard type == .flagsChanged else {
            guard type == .keyDown, Settings.letters else { return onKey(key, type == .keyDown, nil) }
            return onKey(key, true, name ?? Letters.typed(by: code, shift: event.flags.contains(.maskShift), keyboard: keyboard))
        }

        if code == kVK_CapsLock { // changes once per press
            onKey(key, true, name)
            return onKey(key, false, nil)
        }
        let masks: [Int: CGEventFlags] = [
            kVK_Shift: .maskShift, kVK_RightShift: .maskShift, kVK_Control: .maskControl, kVK_RightControl: .maskControl,
            kVK_Option: .maskAlternate, kVK_RightOption: .maskAlternate, kVK_Command: .maskCommand,
            kVK_RightCommand: .maskCommand, kVK_Function: .maskSecondaryFn,
        ]
        guard let mask = masks[code] else { return }
        if event.flags.contains(mask), modifiers.insert(code).inserted {
            onKey(key, true, name)
        } else if modifiers.remove(code) != nil {
            onKey(key, false, nil)
        }
    }

    private static func shape(ofKeyboard type: Int64) -> Int32 {
        switch Int(KBGetLayoutType(Int16(truncatingIfNeeded: type))) {
        case kKeyboardISO: return Int32(NK_ISO)
        case kKeyboardJIS: return Int32(NK_JIS)
        default: return Int32(NK_ANSI)
        }
    }
}
