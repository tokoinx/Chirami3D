import Cocoa

/// The container that delivers the extension to macOS. It also works as a simple viewer.
final class AppDelegate: NSObject, NSApplicationDelegate, NSWindowDelegate {
    private var windows: [NSWindow] = []

    func applicationDidFinishLaunching(_ notification: Notification) {
        let menu = NSMenu(), appItem = NSMenuItem(), fileItem = NSMenuItem()
        let appMenu = NSMenu(), fileMenu = NSMenu(title: Strings["file"])
        appMenu.addItem(withTitle: Strings["quit"], action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        fileMenu.addItem(withTitle: Strings["open"], action: #selector(chooseFile), keyEquivalent: "o")
        fileMenu.addItem(withTitle: Strings["close"], action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")
        appItem.submenu = appMenu
        fileItem.submenu = fileMenu
        menu.addItem(appItem)
        menu.addItem(fileItem)
        NSApp.mainMenu = menu
        if windows.isEmpty { showWelcome() }
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }

    func application(_ application: NSApplication, open urls: [URL]) { urls.forEach(open) }

    private func showWelcome() {
        let text = NSTextField(wrappingLabelWithString: Strings["welcome"])
        let button = NSButton(title: Strings["openButton"], target: self, action: #selector(chooseFile))
        let stack = NSStackView(views: [text, button])
        stack.orientation = .vertical
        stack.spacing = 20
        stack.edgeInsets = NSEdgeInsets(top: 24, left: 28, bottom: 24, right: 28)
        text.preferredMaxLayoutWidth = 380
        present(stack, title: "Chirami3D", size: NSSize(width: 440, height: 260))
    }

    @objc private func chooseFile() {
        let panel = NSOpenPanel()
        panel.message = Strings["choose"]
        panel.allowsMultipleSelection = true
        if panel.runModal() == .OK { panel.urls.forEach(open) }
    }

    private func open(_ url: URL) {
        do {
            let data = try Data(contentsOf: url, options: .mappedIfSafe)
            let view = ModelView(frame: NSRect(x: 0, y: 0, width: 900, height: 650))
            present(view, title: url.lastPathComponent, size: view.frame.size)
            view.show(data: data, fileName: url.lastPathComponent)
        } catch {
            NSAlert(error: error).runModal()
        }
    }

    private func present(_ view: NSView, title: String, size: NSSize) {
        let window = NSWindow(contentRect: NSRect(origin: .zero, size: size),
                              styleMask: [.titled, .closable, .miniaturizable, .resizable],
                              backing: .buffered, defer: false)
        window.isReleasedWhenClosed = false
        window.title = title
        window.delegate = self
        window.contentView = view
        window.setContentSize(size)
        window.center()
        window.makeKeyAndOrderFront(nil)
        windows.append(window)
    }

    func windowWillClose(_ notification: Notification) {
        let closed = notification.object as? NSWindow
        windows.removeAll { $0 === closed }
    }
}

let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()
