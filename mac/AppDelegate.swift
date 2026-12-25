import AppKit
import ServiceManagement

final class AppDelegate: NSObject, NSApplicationDelegate, NSMenuDelegate {
    private var stage: Stage!
    private var statusItem: NSStatusItem!
    private var activity: NSObjectProtocol!
    private var hello: Hello?
    private lazy var windows = Windows(stage: stage)

    func applicationDidFinishLaunching(_ notification: Notification) {
        Settings.registerDefaults()
        // Keeps the cats on time while other apps are in front. The Mac can still go to sleep.
        activity = ProcessInfo.processInfo.beginActivity(options: .userInitiatedAllowingIdleSystemSleep, reason: "Following the keyboard")

        stage = Stage()
        stage.onMenu = { [unowned self] event in
            NSMenu.popUpContextMenu(makeMenu(), with: event, for: stage.window.scene)
        }
        stage.start()

        statusItem = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        let icon = NSImage(contentsOf: Pictures.url("icon/tray-template.png"))!
        icon.addRepresentation(NSImageRep(contentsOf: Pictures.url("icon/tray-template@2x.png"))!)
        icon.representations.forEach { $0.size = NSSize(width: 18, height: 18) }
        icon.size = NSSize(width: 18, height: 18)
        icon.isTemplate = true
        statusItem.button!.image = icon
        statusItem.button!.setAccessibilityLabel("Neko Desk")
        statusItem.menu = makeMenu()

        if !Settings.greeted { greet() }
    }

    @objc private func greet() {
        guard hello == nil else { return }
        hello = Hello(above: stage) { [unowned self] in
            Settings.greeted = true
            hello = nil
        }
    }

    func applicationWillTerminate(_ notification: Notification) { stage.save() }

    /// Opening the app again brings the greeting back, for anyone looking for the cats or the menu.
    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows: Bool) -> Bool {
        greet()
        return false
    }

    // MARK: Menu

    private func makeMenu() -> NSMenu {
        let menu = NSMenu()
        menu.delegate = self
        fill(menu)
        return menu
    }
    func menuNeedsUpdate(_ menu: NSMenu) { fill(menu) }

    private func fill(_ menu: NSMenu) {
        menu.removeAllItems()
        if !stage.mayListen {
            menu.addItem(item(NK_T_ALLOW_MENU, #selector(greet)))
            menu.addItem(.separator())
        } else if stage.isPrivate {
            menu.addItem(NSMenuItem(title: text(NK_T_PRIVATE_NOW), action: nil, keyEquivalent: ""))
            menu.addItem(.separator())
        }
        let cats = NSMenu()
        for (breed, name) in [NK_T_CHEESE, NK_T_RUSSIAN, NK_T_RAGDOLL].enumerated() {
            let on = Settings.cats >> breed & 1 == 1
            let entry = item(name, #selector(toggleCat(_:)), on: on, tag: breed)
            entry.isEnabled = !(on && Settings.cats == 1 << breed) // at least one cat stays
            cats.addItem(entry)
        }
        cats.autoenablesItems = false
        menu.addItem(submenu(NK_T_CATS, cats))
        let sizes = NSMenu()
        for (size, name) in [NK_T_SMALL, NK_T_NORMAL, NK_T_LARGE].enumerated() {
            sizes.addItem(item(name, #selector(setSize(_:)), on: Settings.size == size, tag: size))
        }
        menu.addItem(submenu(NK_T_SIZE, sizes))
        menu.addItem(.separator())
        menu.addItem(item(NK_T_LETTERS, #selector(toggleLetters), on: Settings.letters))
        menu.addItem(item(NK_T_CLICK_THROUGH, #selector(toggleClickThrough), on: Settings.clickThrough))
        menu.addItem(item(NK_T_HIDE_FULLSCREEN, #selector(toggleHideFullscreen), on: Settings.hideFullscreen))
        menu.addItem(item(NK_T_SOUND, #selector(toggleSound), on: Settings.sound))
        menu.addItem(item(NK_T_OPEN_AT_LOGIN, #selector(toggleOpenAtLogin), on: SMAppService.mainApp.status == .enabled))
        menu.addItem(.separator())
        menu.addItem(item(NK_T_TODAY, #selector(showToday)))
        menu.addItem(item(NK_T_PHONE, #selector(showPhone)))
        menu.addItem(.separator())
        menu.addItem(item(NK_T_UPDATES, #selector(openDownloads)))
        menu.addItem(item(NK_T_ABOUT, #selector(showAbout)))
        menu.addItem(item(NK_T_QUIT, #selector(quit)))
    }

    private func item(_ name: Int, _ action: Selector, on: Bool = false, tag: Int = 0) -> NSMenuItem {
        let item = NSMenuItem(title: text(name), action: action, keyEquivalent: "")
        item.target = self
        item.state = on ? .on : .off
        item.tag = tag
        return item
    }
    private func submenu(_ name: Int, _ menu: NSMenu) -> NSMenuItem {
        let item = NSMenuItem(title: text(name), action: nil, keyEquivalent: "")
        item.submenu = menu
        return item
    }

    @objc private func toggleCat(_ sender: NSMenuItem) {
        Settings.cats ^= 1 << sender.tag
        stage.applySettings()
    }
    @objc private func setSize(_ sender: NSMenuItem) {
        Settings.size = sender.tag
        stage.applySettings()
    }
    @objc private func toggleLetters() {
        Settings.letters.toggle()
        stage.applySettings()
    }
    @objc private func toggleClickThrough() { Settings.clickThrough.toggle() }
    @objc private func toggleHideFullscreen() {
        Settings.hideFullscreen.toggle()
        stage.applySettings()
    }
    @objc private func toggleSound() { Settings.sound.toggle() }
    @objc private func toggleOpenAtLogin() {
        let service = SMAppService.mainApp
        do {
            if service.status == .enabled { try service.unregister() } else { try service.register() }
        } catch {
            NSApp.activate(ignoringOtherApps: true)
            NSAlert(error: error).runModal()
        }
    }
    @objc private func showToday() { windows.showToday() }
    @objc private func showPhone() { windows.showPhone() }
    @objc private func showAbout() { windows.showAbout() }
    @objc private func openDownloads() { NSWorkspace.shared.open(Links.downloads) }
    @objc private func quit() { NSApp.terminate(nil) }
}

enum Links {
    static let inputMonitoring = URL(string: "x-apple.systempreferences:com.apple.preference.security?Privacy_ListenEvent")!
    static let downloads = URL(string: NK_URL_DOWNLOADS)!
    static let phoneApp = URL(string: NK_URL_PHONE_APP)!
}
