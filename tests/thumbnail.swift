// Asks macOS for the icon of a file, the way Finder does, and saves it as a PNG.
// usage: thumbnail model.glb icon.png
import Cocoa
import QuickLookThumbnailing

let source = URL(fileURLWithPath: CommandLine.arguments[1])
let request = QLThumbnailGenerator.Request(fileAt: source, size: CGSize(width: 256, height: 256), scale: 1, representationTypes: .thumbnail)
QLThumbnailGenerator.shared.generateBestRepresentation(for: request) { result, error in
    guard let result else { print("no icon: \(error?.localizedDescription ?? "")"); exit(1) }
    let bitmap = NSBitmapImageRep(cgImage: result.cgImage)
    try! bitmap.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: CommandLine.arguments[2]))
    var orange = 0, blue = 0, clear = 0
    for y in 0..<bitmap.pixelsHigh {
        for x in 0..<bitmap.pixelsWide {
            guard let c = bitmap.colorAt(x: x, y: y)?.usingColorSpace(.sRGB) else { continue }
            if c.alphaComponent < 0.1 { clear += 1 }
            else if c.redComponent > c.blueComponent + 0.25 { orange += 1 }
            else if c.blueComponent > c.redComponent + 0.25 { blue += 1 }
        }
    }
    let total = bitmap.pixelsWide * bitmap.pixelsHigh
    print("size \(bitmap.pixelsWide)x\(bitmap.pixelsHigh) orange \(orange * 100 / total)% blue \(blue * 100 / total)% clear \(clear * 100 / total)%")
    exit(0)
}
RunLoop.main.run()
