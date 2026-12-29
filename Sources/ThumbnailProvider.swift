import Cocoa
import QuickLookThumbnailing

/// macOS calls this when Finder needs an icon. On any error the file keeps its normal icon.
@objc(ThumbnailProvider)
final class ThumbnailProvider: QLThumbnailProvider {
    private static let maximumBytes = 300_000_000

    /// Icons are prepared side by side, but not so many at once that a folder of large files fills the memory.
    private static let queue: OperationQueue = {
        let queue = OperationQueue()
        queue.qualityOfService = .userInitiated
        queue.maxConcurrentOperationCount = min(max(ProcessInfo.processInfo.activeProcessorCount - 1, 2), 6)
        return queue
    }()

    override func provideThumbnail(for request: QLFileThumbnailRequest, _ handler: @escaping (QLThumbnailReply?, Error?) -> Void) {
        Self.queue.addOperation {
            autoreleasepool {
                do { handler(try Self.reply(to: request), nil) } catch { handler(nil, error) }
            }
        }
    }

    private static func reply(to request: QLFileThumbnailRequest) throws -> QLThumbnailReply {
        let size = try request.fileURL.resourceValues(forKeys: [.fileSizeKey]).fileSize ?? 0
        guard size <= maximumBytes else { throw CocoaError(.fileReadTooLarge) }
        let data = try Data(contentsOf: request.fileURL, options: .mappedIfSafe)
        let side = min(request.maximumSize.width, request.maximumSize.height)
        guard side > 0, let picture = ModelPicture.draw(data, pixels: Int(min(max(side * request.scale, 64), 1024))) else {
            throw CocoaError(.fileReadCorruptFile)
        }
        let area = CGSize(width: side, height: side)
        let image = NSImage(cgImage: picture, size: area)
        return QLThumbnailReply(contextSize: area, currentContextDrawing: {
            image.draw(in: CGRect(origin: .zero, size: area))
            return true
        })
    }
}
