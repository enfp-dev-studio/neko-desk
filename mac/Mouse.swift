import AppKit

/// The person's mouse, over any app. macOS hands these events out without asking for a permission; only keys need one.
/// Where the pointer is goes straight to the cats and is never kept.
final class Mouse {
    private let core: OpaquePointer
    private var down: Set<Int32> = []

    init(core: OpaquePointer, onClick: @escaping () -> Void) {
        self.core = core
        let events: NSEvent.EventTypeMask = [.leftMouseDown, .rightMouseDown, .scrollWheel]
        let hear = { [unowned self] (event: NSEvent) in
            switch event.type {
            case .leftMouseDown, .rightMouseDown:
                let button = Int32(event.type == .leftMouseDown ? NK_LEFT : NK_RIGHT)
                down.insert(button)
                nk_mouse_button(core, button, 1)
                onClick()
            default: // a trackpad speaks in points, about ten of them to a notch of a wheel
                guard event.scrollingDeltaY != 0 else { return }
                nk_mouse_wheel(core, event.scrollingDeltaY / (event.hasPreciseScrollingDeltas ? 10 : 1))
            }
        }
        NSEvent.addGlobalMonitorForEvents(matching: events, handler: hear) // in other apps
        NSEvent.addLocalMonitorForEvents(matching: events) { hear($0); return $0 } // on our own windows
    }

    /// Before every frame. Releases are read here: the system keeps some of them to itself, as while a menu is open.
    func follow(_ pointer: CGPoint, on desktop: CGRect) {
        nk_mouse(core, (pointer.x - desktop.minX) / desktop.width, (desktop.maxY - pointer.y) / desktop.height)
        for button in down where NSEvent.pressedMouseButtons & 1 << button == 0 {
            down.remove(button)
            nk_mouse_button(core, button, 0)
        }
    }
}
