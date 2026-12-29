// Compares SmallJPEG with macOS's own decoder, then feeds it damaged files. A crash fails the test.
// Build together with Sources/SmallJPEG.swift, with this file named main.swift. usage: jpeg FOLDER
import CoreGraphics
import Foundation
import ImageIO

func pixels(_ image: CGImage) -> [UInt8] {
    var out = [UInt8](repeating: 0, count: image.width * image.height * 4)
    let context = CGContext(data: &out, width: image.width, height: image.height, bitsPerComponent: 8, bytesPerRow: image.width * 4,
                            space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
    context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
    return out
}

/// Mean difference per channel between a small picture and the averages of the full one.
func difference(_ small: CGImage, _ full: CGImage) -> Double {
    let a = pixels(small), b = pixels(full)
    var sum = 0.0, count = 0.0
    for y in 0..<full.height / 8 {
        for x in 0..<full.width / 8 {
            for c in 0..<3 {
                var total = 0
                for i in 0..<64 { total += Int(b[((y * 8 + i / 8) * full.width + x * 8 + i % 8) * 4 + c]) }
                sum += abs(Double(a[(y * small.width + x) * 4 + c]) - Double(total) / 64)
                count += 1
            }
        }
    }
    return sum / count
}

let folder = URL(fileURLWithPath: CommandLine.arguments[1])
var failed = false, samples: [Data] = []
for file in try FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil).sorted(by: { $0.path < $1.path }) where file.pathExtension == "jpg" {
    let name = file.lastPathComponent, data = try Data(contentsOf: file)
    let mine = SmallJPEG.decode(data, side: 1)
    if name.hasPrefix("progressive") {
        if mine != nil { failed = true; print("FAIL \(name) should be left to ImageIO") }
        continue
    }
    guard let mine else { failed = true; print("FAIL \(name) not decoded"); continue }
    samples.append(data)
    let full = CGImageSourceCreateImageAtIndex(CGImageSourceCreateWithData(data as CFData, nil)!, 0, nil)!
    let error = difference(mine, full), good = error < 5
    failed = failed || !good
    print("\(good ? "PASS" : "FAIL") \(name) \(mine.width)x\(mine.height) difference \(String(format: "%.1f", error))")
}

var state: UInt64 = 7
func random(_ limit: Int) -> Int {
    state = state &* 6364136223846793005 &+ 1442695040888963407
    return Int((state >> 33) % UInt64(limit))
}
var refused = 0
for round in 0..<6000 {
    var copy = samples[round % samples.count]
    for _ in 0...random(6) { copy[random(round % 2 == 0 ? min(700, copy.count) : copy.count)] = UInt8(random(256)) }
    if round % 9 == 0 { copy = Data(copy.prefix(random(copy.count))) }
    if SmallJPEG.decode(copy, side: 1) == nil { refused += 1 }
}
print("PASS survived 6000 damaged pictures, refused \(refused)")
exit(failed ? 1 : 0)
