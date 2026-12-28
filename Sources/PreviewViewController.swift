import Cocoa
import Quartz

/// Finder でスペースキーを押したときに、macOS から呼ばれる
@objc(PreviewViewController)
final class PreviewViewController: NSViewController, QLPreviewingController {
    private let modelView = ModelView(frame: NSRect(x: 0, y: 0, width: 900, height: 650))

    override func loadView() {
        view = modelView
        preferredContentSize = NSSize(width: 900, height: 650)
    }

    // 開発ツールの版で型の書き方が変わっても必ず呼ばれるよう、名前を明示する
    @objc(preparePreviewOfFileAtURL:completionHandler:)
    func preparePreviewOfFile(at url: URL, completionHandler handler: @escaping (Error?) -> Void) {
        DispatchQueue.global(qos: .userInitiated).async {
            let result = Result { try Data(contentsOf: url, options: .mappedIfSafe) }
            DispatchQueue.main.async {
                switch result {
                case .success(let data):
                    // 描く前に合図すると真っ白になるため、画面の準備を待ってから知らせる
                    self.modelView.show(data: data, fileName: url.lastPathComponent) { handler(nil) }
                case .failure(let error):
                    handler(error)
                }
            }
        }
    }
}
