import AppKit

/// Clicks of the person's mouse, over any app. macOS hands them out without asking for a permission; only keys need one.
enum Mouse {
    static func onClick(_ clicked: @escaping () -> Void) {
        let events: NSEvent.EventTypeMask = [.leftMouseDown, .rightMouseDown]
        NSEvent.addGlobalMonitorForEvents(matching: events) { _ in clicked() }                 // in other apps
        NSEvent.addLocalMonitorForEvents(matching: events) { event in clicked(); return event } // on our own windows
    }
}
