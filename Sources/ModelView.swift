import Cocoa
import WebKit

/// 3D モデルを表示する部品。クイックルック拡張とアプリ本体の両方で使う。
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

    required init?(coder: NSCoder) { fatalError("init(coder:) は使わない") }

    /// onReady は、画面の準備ができたとき（遅くとも 3 秒後）に 1 度だけ呼ばれる。
    func show(data: Data, fileName: String, onReady: (() -> Void)? = nil) {
        self.onReady = onReady
        handler.model = data

        var parts = URLComponents()
        parts.scheme = ModelSchemeHandler.scheme
        parts.host = "app"
        parts.path = "/index.html"
        parts.queryItems = [URLQueryItem(name: "file", value: fileName)]
        // URLComponents は "+" を残すが、JavaScript 側では空白と読まれるため置き換える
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
        showMessage("表示処理が途中で終了しました。ファイルが大きすぎる可能性があります。")
    }

    /// 自分の画面以外への移動はすべて断る
    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction) async -> WKNavigationActionPolicy {
        action.request.url?.scheme == ModelSchemeHandler.scheme ? .allow : .cancel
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

/// ドラッグで窓が動かず、モデルが回るようにする
final class DraggableWebView: WKWebView {
    override var mouseDownCanMoveWindow: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
}

/// peek3d://app/… を、同梱の画面ファイルと、選ばれたモデル 1 つだけに対応させる
final class ModelSchemeHandler: NSObject, WKURLSchemeHandler {
    static let scheme = "peek3d"
    var model: Data?

    // ここに無い名前は、すべて 404 にする
    private static let files: [String: String] = [
        "/index.html": "text/html; charset=utf-8",
        "/viewer.js": "text/javascript; charset=utf-8",
        "/libs/draco/draco_decoder.js": "text/javascript; charset=utf-8",
        "/libs/draco/draco_wasm_wrapper.js": "text/javascript; charset=utf-8",
        "/libs/draco/draco_decoder.wasm": "application/wasm",
        "/libs/basis/basis_transcoder.js": "text/javascript; charset=utf-8",
        "/libs/basis/basis_transcoder.wasm": "application/wasm",
    ]

    /// 拡張の中では自分の Resources、アプリ本体では内蔵の拡張の Resources を見る
    private static let root: URL = {
        let own = Bundle.main.bundleURL.appendingPathComponent("Contents/Resources/viewer")
        if FileManager.default.fileExists(atPath: own.path) { return own }
        return Bundle.main.bundleURL
            .appendingPathComponent("Contents/PlugIns/Peek3DPreview.appex/Contents/Resources/viewer")
    }()

    func webView(_ webView: WKWebView, start task: WKURLSchemeTask) {
        guard let url = task.request.url else { return }
        // モデルとして渡すのは、画面が開いているファイル自身だけ（隣のファイルは読めない）
        if url.path.hasPrefix("/model/") {
            if let model, url.path == "/model/current" {
                reply(task, url, 200, "application/octet-stream", model)
            } else {
                reply(task, url, 404, "text/plain", Data())
            }
            return
        }
        if let type = Self.files[url.path],
           let data = try? Data(contentsOf: Self.root.appendingPathComponent(url.path)) {
            reply(task, url, 200, type, data)
        } else {
            reply(task, url, 404, "text/plain", Data())
        }
    }

    func webView(_ webView: WKWebView, stop task: WKURLSchemeTask) {} // すべて即答するので、することがない

    private func reply(_ task: WKURLSchemeTask, _ url: URL, _ status: Int, _ type: String, _ data: Data) {
        let headers = ["Content-Type": type, "Content-Length": String(data.count), "Cache-Control": "no-store"]
        task.didReceive(HTTPURLResponse(url: url, statusCode: status, httpVersion: "HTTP/1.1", headerFields: headers)!)
        task.didReceive(data)
        task.didFinish()
    }
}
