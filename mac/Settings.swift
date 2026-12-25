import Foundation

enum Settings {
    private static let store = UserDefaults.standard

    static func registerDefaults() {
        store.register(defaults: ["cats": 7, "size": 1, "hideFullscreen": true, "letters": true])
    }
    static var cats: Int { // one bit per breed
        get { max(1, store.integer(forKey: "cats") & 7) }
        set { store.set(newValue, forKey: "cats") }
    }
    static var size: Int { // 0 small, 1 normal, 2 large
        get { min(2, max(0, store.integer(forKey: "size"))) }
        set { store.set(newValue, forKey: "size") }
    }
    static var clickThrough: Bool {
        get { store.bool(forKey: "clickThrough") }
        set { store.set(newValue, forKey: "clickThrough") }
    }
    static var hideFullscreen: Bool {
        get { store.bool(forKey: "hideFullscreen") }
        set { store.set(newValue, forKey: "hideFullscreen") }
    }
    static var letters: Bool {
        get { store.bool(forKey: "letters") }
        set { store.set(newValue, forKey: "letters") }
    }
    static var sound: Bool {
        get { store.bool(forKey: "sound") }
        set { store.set(newValue, forKey: "sound") }
    }
    static var greeted: Bool {
        get { store.bool(forKey: "greeted") }
        set { store.set(newValue, forKey: "greeted") }
    }
    /// Bottom centre of the keyboard on the desktop. Nil until the cats are moved.
    static var place: CGPoint? {
        get {
            guard store.object(forKey: "placeX") != nil, store.object(forKey: "placeY") != nil else { return nil }
            return CGPoint(x: store.double(forKey: "placeX"), y: store.double(forKey: "placeY"))
        }
        set {
            store.set(newValue.map { Double($0.x) }, forKey: "placeX")
            store.set(newValue.map { Double($0.y) }, forKey: "placeY")
        }
    }
    /// How many kneads on one day. Nothing else about typing is ever stored.
    static var today: (day: Int32, count: Int64) {
        get { (Int32(store.integer(forKey: "day")), Int64(store.integer(forKey: "dayCount"))) }
        set {
            store.set(Int(newValue.day), forKey: "day")
            store.set(Int(newValue.count), forKey: "dayCount")
        }
    }
}
