import Cocoa
import Quartz

/// macOS calls this when the Space bar is pressed in Finder.
@objc(PreviewViewController)
final class PreviewViewController: NSViewController, QLPreviewingController {
    private let modelView = ModelView(frame: NSRect(x: 0, y: 0, width: 900, height: 650))

    override func loadView() {
        view = modelView
        preferredContentSize = NSSize(width: 900, height: 650)
    }

    // The explicit selector keeps this callable even if an SDK changes the Swift signature
    @objc(preparePreviewOfFileAtURL:completionHandler:)
    func preparePreviewOfFile(at url: URL, completionHandler handler: @escaping (Error?) -> Void) {
        DispatchQueue.global(qos: .userInitiated).async {
            let result = Result { try Data(contentsOf: url, options: .mappedIfSafe) }
            DispatchQueue.main.async {
                switch result {
                case .success(let data):
                    // Reporting too early leaves a blank preview, so wait until the page is ready
                    self.modelView.show(data: data, fileName: url.lastPathComponent) { handler(nil) }
                case .failure(let error):
                    handler(error)
                }
            }
        }
    }
}
