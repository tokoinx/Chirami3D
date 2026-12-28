import Cocoa

/// 拡張を macOS に届けるための入れ物。単体の簡易ビューアーとしても使える。
final class AppDelegate: NSObject, NSApplicationDelegate, NSWindowDelegate {
    private var windows: [NSWindow] = []

    func applicationDidFinishLaunching(_ notification: Notification) {
        let menu = NSMenu(), appItem = NSMenuItem(), fileItem = NSMenuItem()
        let appMenu = NSMenu(), fileMenu = NSMenu(title: "ファイル")
        appMenu.addItem(withTitle: "Peek3D を終了", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        fileMenu.addItem(withTitle: "開く…", action: #selector(chooseFile), keyEquivalent: "o")
        fileMenu.addItem(withTitle: "閉じる", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")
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
        let text = NSTextField(wrappingLabelWithString: """
            Finder で .glb ・ .gltf ・ .fbx を選び、スペースキーを押してください。

            表示されないときは、システム設定で ｢拡張機能｣ を検索し、｢クイックルック｣ の Peek3D をオンにしてください。
            このアプリは閉じても構いません。
            """)
        let button = NSButton(title: "3D ファイルを開く…", target: self, action: #selector(chooseFile))
        let stack = NSStackView(views: [text, button])
        stack.orientation = .vertical
        stack.spacing = 20
        stack.edgeInsets = NSEdgeInsets(top: 24, left: 28, bottom: 24, right: 28)
        text.preferredMaxLayoutWidth = 380
        present(stack, title: "Peek3D", size: NSSize(width: 440, height: 230))
    }

    @objc private func chooseFile() {
        let panel = NSOpenPanel()
        panel.message = ".glb ・ .gltf ・ .fbx を選んでください"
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
