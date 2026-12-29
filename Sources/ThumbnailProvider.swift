import Cocoa
import QuickLookThumbnailing

/// macOS calls this when Finder needs an icon. On any error the file keeps its normal icon.
@objc(ThumbnailProvider)
final class ThumbnailProvider: QLThumbnailProvider {
    private static let maximumBytes = 300_000_000

    override func provideThumbnail(for request: QLFileThumbnailRequest, _ handler: @escaping (QLThumbnailReply?, Error?) -> Void) {
        autoreleasepool {
            do {
                let size = try request.fileURL.resourceValues(forKeys: [.fileSizeKey]).fileSize ?? 0
                guard size <= Self.maximumBytes else { throw ModelFile.Problem.tooLarge }
                let model = try ModelFile(data: Data(contentsOf: request.fileURL, options: .mappedIfSafe))
                let side = min(request.maximumSize.width, request.maximumSize.height)
                guard side > 0, let image = ModelPicture.draw(model, pixels: min(max(side * request.scale, 64), 1024)) else {
                    throw ModelFile.Problem.unsupported
                }
                let area = CGSize(width: side, height: side)
                handler(QLThumbnailReply(contextSize: area, currentContextDrawing: {
                    image.draw(in: CGRect(origin: .zero, size: area))
                    return true
                }), nil)
            } catch {
                handler(nil, error)
            }
        }
    }
}
