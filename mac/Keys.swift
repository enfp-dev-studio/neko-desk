import AppKit
import Carbon.HIToolbox

/// Tells where on the keyboard keys go down and up.
/// It listens through the system's listen-only event tap, and only once Input Monitoring is allowed for this app.
/// A key code is turned into a spot on the cats' keyboard on arrival and goes no further than `listen`.
final class Keys {
    private let onKey: (_ spot: Int32, _ down: Bool) -> Void
    private let onLost: () -> Void
    private var tap: CFMachPort?
    private var modifiers: Set<Int> = [] // the ones that are down; the system only says that something about them changed

    /// `onLost`: some releases may have been missed.
    init(onKey: @escaping (Int32, Bool) -> Void, onLost: @escaping () -> Void) {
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
        let spot = nk_spot_for_mac(Int32(code), Keys.shape(ofKeyboard: event.getIntegerValueField(.keyboardEventKeyboardType)))
        guard type == .flagsChanged else { return onKey(spot, type == .keyDown) }

        if code == kVK_CapsLock { // changes once per press
            onKey(spot, true)
            return onKey(spot, false)
        }
        let masks: [Int: CGEventFlags] = [
            kVK_Shift: .maskShift, kVK_RightShift: .maskShift, kVK_Control: .maskControl, kVK_RightControl: .maskControl,
            kVK_Option: .maskAlternate, kVK_RightOption: .maskAlternate, kVK_Command: .maskCommand,
            kVK_RightCommand: .maskCommand, kVK_Function: .maskSecondaryFn,
        ]
        guard let mask = masks[code] else { return }
        if event.flags.contains(mask), modifiers.insert(code).inserted {
            onKey(spot, true)
        } else if modifiers.remove(code) != nil {
            onKey(spot, false)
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
