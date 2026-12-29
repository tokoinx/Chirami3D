import Cocoa
import ImageIO

/// Draws a still picture of a model. The drawing itself is in core/, shared with the Windows version.
enum ModelPicture {
    static func draw(_ data: Data, pixels: Int) -> NSImage? {
        let picture = data.withUnsafeBytes { bytes in
            chirami_draw(bytes.bindMemory(to: UInt8.self).baseAddress, bytes.count, Int32(pixels), { data, size, side, _ in
                guard let data else { return ChiramiImage() }
                let encoded = Data(bytesNoCopy: UnsafeMutableRawPointer(mutating: data), count: size, deallocator: .none)
                return ModelPicture.pixels(of: ModelPicture.decode(encoded, side: Int(side)))
            }, nil)
        }
        guard let rgba = picture.rgba, let space = CGColorSpace(name: CGColorSpace.sRGB) else { return nil }
        let width = Int(picture.width), height = Int(picture.height)
        let result = Data(bytesNoCopy: rgba, count: width * height * 4, deallocator: .free)
        guard let provider = CGDataProvider(data: result as CFData),
              let image = CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: width * 4, space: space,
                                  bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.last.rawValue), provider: provider,
                                  decode: nil, shouldInterpolate: true, intent: .defaultIntent) else { return nil }
        return NSImage(cgImage: image, size: NSSize(width: width, height: height))
    }

    /// Decodes a texture no larger than an icon needs.
    private static func decode(_ data: Data, side: Int) -> CGImage? {
        if let small = SmallJPEG.decode(data, side: side) { return small }
        guard let source = CGImageSourceCreateWithData(data as CFData, [kCGImageSourceShouldCache: false] as CFDictionary) else { return nil }
        let info = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any]
        let longest = max(info?[kCGImagePropertyPixelWidth] as? Int ?? 0, info?[kCGImagePropertyPixelHeight] as? Int ?? 0)
        let factor = [8, 4, 2].first { longest / $0 >= side } ?? 1 // skips work for large images
        let options: [CFString: Any] = [kCGImageSourceSubsampleFactor: factor, kCGImageSourceShouldCacheImmediately: true]
        return CGImageSourceCreateImageAtIndex(source, 0, options as CFDictionary)
    }

    private static func pixels(of image: CGImage?) -> ChiramiImage {
        guard let image, let space = CGColorSpace(name: CGColorSpace.sRGB), (1...32768).contains(image.width), (1...32768).contains(image.height),
              let memory = calloc(image.width * image.height, 4) else { return ChiramiImage() }
        let opaque = [.none, .noneSkipFirst, .noneSkipLast].contains(image.alphaInfo)
        guard let context = CGContext(data: memory, width: image.width, height: image.height, bitsPerComponent: 8, bytesPerRow: image.width * 4, space: space,
                                      bitmapInfo: (opaque ? CGImageAlphaInfo.noneSkipLast : .premultipliedLast).rawValue) else {
            free(memory)
            return ChiramiImage()
        }
        context.setBlendMode(.copy)
        context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
        let rgba = memory.assumingMemoryBound(to: UInt8.self)
        for i in stride(from: 0, to: image.width * image.height * 4, by: 4) {
            let alpha = Int(rgba[i + 3])
            if opaque { rgba[i + 3] = 255 }
            else if alpha > 0, alpha < 255 { for c in i..<i + 3 { rgba[c] = UInt8(min(255, (Int(rgba[c]) * 255 + alpha / 2) / alpha)) } }
        }
        return ChiramiImage(width: Int32(image.width), height: Int32(image.height), rgba: rgba)
    }
}
