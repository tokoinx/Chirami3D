import Cocoa
import WebKit

/// Shows a 3D model. Used by both the Quick Look extension and the app.
final class ModelView: NSView, WKNavigationDelegate {
    private let handler = ModelSchemeHandler()
    private var webView: DraggableWebView!
    private var onReady: (() -> Void)?

    override init(frame: NSRect) {
        super.init(frame: frame)
        let config = WKWebViewConfiguration()
        config.websiteDataStore = .nonPersistent()
        config.setURLSchemeHandler(handler, forURLScheme: ModelSchemeHandler.scheme)
        webView = DraggableWebView(frame: bounds, configuration: config)
        webView.autoresizingMask = [.width, .height]
        webView.navigationDelegate = self
        addSubview(webView)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) is not used") }

    /// `onReady` is called exactly once, when the page is ready or after 3 seconds at the latest.
    func show(data: Data, fileName: String, onReady: (() -> Void)? = nil) {
        self.onReady = onReady
        handler.model = data

        var parts = URLComponents()
        parts.scheme = ModelSchemeHandler.scheme
        parts.host = "app"
        parts.path = "/index.html"
        parts.queryItems = [
            URLQueryItem(name: "file", value: fileName),
            URLQueryItem(name: "lang", value: Strings.language),
        ]
        // URLComponents keeps "+", but JavaScript would read it as a space
        parts.percentEncodedQuery = parts.percentEncodedQuery?.replacingOccurrences(of: "+", with: "%2B")
        guard let url = parts.url else { finish(); return }
        webView.load(URLRequest(url: url))

        DispatchQueue.main.asyncAfter(deadline: .now() + 3) { [weak self] in self?.finish() }
    }

    private func finish() {
        let ready = onReady
        onReady = nil
        ready?()
    }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) { finish() }
    func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) { showMessage(error.localizedDescription) }
    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) { showMessage(error.localizedDescription) }
    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        showMessage(Strings["crashed"])
    }

    /// Refuses to navigate anywhere outside the bundled page.
    @objc(webView:decidePolicyForNavigationAction:decisionHandler:)
    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        decisionHandler(action.request.url?.scheme == ModelSchemeHandler.scheme ? .allow : .cancel)
    }

    private func showMessage(_ text: String) {
        webView.isHidden = true
        let label = NSTextField(wrappingLabelWithString: text)
        label.alignment = .center
        label.translatesAutoresizingMaskIntoConstraints = false
        addSubview(label)
        NSLayoutConstraint.activate([
            label.centerXAnchor.constraint(equalTo: centerXAnchor),
            label.centerYAnchor.constraint(equalTo: centerYAnchor),
            label.widthAnchor.constraint(lessThanOrEqualTo: widthAnchor, constant: -40),
        ])
        finish()
    }
}

/// Makes a drag rotate the model instead of moving the window.
final class DraggableWebView: WKWebView {
    override var mouseDownCanMoveWindow: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
}

/// Serves chirami3d://app/… from the bundled viewer files and the one selected model, and nothing else.
final class ModelSchemeHandler: NSObject, WKURLSchemeHandler {
    static let scheme = "chirami3d"
    var model: Data?

    // Any other path gets a 404
    private static let files: [String: String] = [
        "/index.html": "text/html; charset=utf-8",
        "/viewer.js": "text/javascript; charset=utf-8",
        "/libs/draco/draco_decoder.js": "text/javascript; charset=utf-8",
        "/libs/draco/draco_wasm_wrapper.js": "text/javascript; charset=utf-8",
        "/libs/draco/draco_decoder.wasm": "application/wasm",
        "/libs/basis/basis_transcoder.js": "text/javascript; charset=utf-8",
        "/libs/basis/basis_transcoder.wasm": "application/wasm",
    ]

    func webView(_ webView: WKWebView, start task: WKURLSchemeTask) {
        guard let url = task.request.url else { return }
        // Only the selected file is ever handed over, never its neighbors
        if url.path.hasPrefix("/model/") {
            if let model = model, url.path == "/model/current" {
                reply(task, url, 200, "application/octet-stream", model)
            } else if url.path == "/model/picture", let picture = stillPicture() {
                reply(task, url, 200, "image/png", picture)
            } else {
                reply(task, url, 404, "text/plain", Data())
            }
            return
        }
        let locale = Strings.available.contains { url.path == "/locales/\($0).json" }
        if let type = Self.files[url.path] ?? (locale ? "application/json" : nil),
           let data = try? Data(contentsOf: ViewerFiles.root.appendingPathComponent(url.path)) {
            reply(task, url, 200, type, data)
        } else {
            reply(task, url, 404, "text/plain", Data())
        }
    }

    func webView(_ webView: WKWebView, stop task: WKURLSchemeTask) {} // Every request is answered at once

    /// Asked for only when the page cannot use WebGL 2, as on macOS 11.
    private func stillPicture() -> Data? {
        guard let model = model, let picture = ModelPicture.draw(model, pixels: 1024) else { return nil }
        return NSBitmapImageRep(cgImage: picture).representation(using: .png, properties: [:])
    }

    private func reply(_ task: WKURLSchemeTask, _ url: URL, _ status: Int, _ type: String, _ data: Data) {
        let headers = ["Content-Type": type, "Content-Length": String(data.count), "Cache-Control": "no-store"]
        task.didReceive(HTTPURLResponse(url: url, statusCode: status, httpVersion: "HTTP/1.1", headerFields: headers)!)
        task.didReceive(data)
        task.didFinish()
    }
}

/// Where the bundled viewer files live.
enum ViewerFiles {
    /// The extension holds the viewer files; the app borrows them from its built-in extension.
    static let root: URL = {
        let own = Bundle.main.bundleURL.appendingPathComponent("Contents/Resources/viewer")
        if FileManager.default.fileExists(atPath: own.path) { return own }
        return Bundle.main.bundleURL
            .appendingPathComponent("Contents/PlugIns/Chirami3DPreview.appex/Contents/Resources/viewer")
    }()
}
