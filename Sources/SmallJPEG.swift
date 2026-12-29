import CoreGraphics
import Foundation

/// Decodes a JPEG at 1/8 size, and nothing more.
///
/// A JPEG stores each 8x8 square as one average color followed by its details. Icons need only the averages,
/// so the details are skipped without being computed. Unlike ImageIO, several files can be decoded at the same time.
/// Returns nil for anything but a plain baseline JPEG; ImageIO handles the rest.
enum SmallJPEG {
    private struct Component {
        var id: UInt8 = 0, h = 1, v = 1, quantizer = 0, dcTable = 0, acTable = 0
        var stride = 0, plane: [UInt8] = [], last: Int32 = 0
    }

    /// Swift versions for macOS 11 have no loadUnaligned. This compiles to the same single load.
    @inline(__always)
    private static func eightBytes(_ source: UnsafeRawPointer) -> UInt64 {
        var value: UInt64 = 0
        memcpy(&value, source, 8)
        return value.bigEndian
    }

    /// `side` is the smallest useful size of the result; smaller pictures are left to ImageIO at once.
    static func decode(_ data: Data, side: Int) -> CGImage? {
        data.withUnsafeBytes { decode($0, side) }
    }

    private static func decode(_ bytes: UnsafeRawBufferPointer, _ side: Int) -> CGImage? {
        guard bytes.count > 4, bytes[0] == 0xFF, bytes[1] == 0xD8 else { return nil }
        var firstQuantizers = [Int32](repeating: 0, count: 4)
        var dc = [Codes?](repeating: nil, count: 4), ac = dc
        var components: [Component] = []
        var width = 0, height = 0, at = 2, interval = 0

        while at + 4 <= bytes.count, bytes[at] == 0xFF {
            let marker = bytes[at + 1]
            if marker == 0xFF { at += 1; continue }
            let length = Int(bytes[at + 2]) << 8 | Int(bytes[at + 3])
            let start = at + 4, end = at + 2 + length
            guard length >= 2, end <= bytes.count else { return nil }
            switch marker {
            case 0xDB: // quantizers
                var p = start
                while p < end {
                    let wide = bytes[p] >> 4 != 0, slot = Int(bytes[p] & 15)
                    guard slot < 4, p + (wide ? 129 : 65) <= end else { return nil }
                    firstQuantizers[slot] = wide ? Int32(bytes[p + 1]) << 8 | Int32(bytes[p + 2]) : Int32(bytes[p + 1])
                    p += wide ? 129 : 65
                }
            case 0xC4: // Huffman codes
                var p = start
                while p < end {
                    guard p + 17 <= end else { return nil }
                    let kind = bytes[p] >> 4, slot = Int(bytes[p] & 15)
                    let counts = (1...16).map { Int(bytes[p + $0]) }, total = counts.reduce(0, +)
                    guard kind < 2, slot < 4, total <= 256, p + 17 + total <= end else { return nil }
                    guard let codes = Codes(counts: counts, symbols: Array(bytes[p + 17..<p + 17 + total]), skipping: kind == 1) else { return nil }
                    if kind == 0 { dc[slot] = codes } else { ac[slot] = codes }
                    p += 17 + total
                }
            case 0xC0, 0xC1: // size
                guard components.isEmpty, end - start >= 6, bytes[start] == 8 else { return nil }
                height = Int(bytes[start + 1]) << 8 | Int(bytes[start + 2])
                width = Int(bytes[start + 3]) << 8 | Int(bytes[start + 4])
                guard max(width, height) / 8 >= side else { return nil }
                let count = Int(bytes[start + 5])
                guard count == 1 || count == 3, end - start >= 6 + count * 3, (1...32768).contains(width), (1...32768).contains(height) else { return nil }
                for i in 0..<count {
                    let p = start + 6 + i * 3
                    var c = Component()
                    c.id = bytes[p]
                    c.h = Int(bytes[p + 1] >> 4); c.v = Int(bytes[p + 1] & 15); c.quantizer = Int(bytes[p + 2])
                    guard (1...4).contains(c.h), (1...4).contains(c.v), c.quantizer < 4 else { return nil }
                    if count == 1 { c.h = 1; c.v = 1 }
                    components.append(c)
                }
            case 0xDD: // restart markers
                guard length == 4 else { return nil }
                interval = Int(bytes[start]) << 8 | Int(bytes[start + 1])
            case 0xEE: // Adobe: colors may be stored as plain RGB
                if end - start >= 12, bytes[start] == 0x41, bytes[start + 11] != 1 { return nil }
            case 0xDA: // the picture itself
                let count = components.count
                guard count > 0, end - start >= 1 + count * 2, Int(bytes[start]) == count else { return nil }
                for i in 0..<count {
                    guard bytes[start + 1 + i * 2] == components[i].id else { return nil }
                    let tables = bytes[start + 2 + i * 2]
                    components[i].dcTable = Int(tables >> 4); components[i].acTable = Int(tables & 15)
                    guard components[i].dcTable < 4, components[i].acTable < 4 else { return nil }
                }
                guard scan(UnsafeRawBufferPointer(rebasing: bytes[end...]), width, height, interval, &components, firstQuantizers, dc, ac) else { return nil }
                return image(width, height, components)
            case 0xC2...0xCF: return nil // progressive and other rare kinds
            default: break
            }
            at = end
        }
        return nil
    }

    /// Reads the averages of all squares into the planes.
    private static func scan(_ coded: UnsafeRawBufferPointer, _ width: Int, _ height: Int, _ interval: Int, _ components: inout [Component],
                             _ quantizers: [Int32], _ dc: [Codes?], _ ac: [Codes?]) -> Bool {
        // Remove the zero that follows each FF. The zeros at the end let the reader overrun by one square safely.
        let padding = 1024
        let clean = UnsafeMutableRawPointer.allocate(byteCount: coded.count + padding, alignment: 8)
        defer { clean.deallocate() }
        var size = 0, from = 0
        var restarts: [Int] = [] // where decoding starts afresh
        guard let base = coded.baseAddress else { return false }
        while from < coded.count {
            let next = memchr(base + from, 0xFF, coded.count - from).map { UnsafeRawPointer($0) - base } ?? coded.count
            memcpy(clean + size, base + from, next - from)
            size += next - from
            guard next + 1 < coded.count else { break }
            let marker = coded[next + 1]
            if interval > 0, (0xD0...0xD7).contains(marker) {
                restarts.append(size * 8)
                from = next + 2
                continue
            }
            if marker == 0xFF { from = next + 1; continue } // filler
            guard marker == 0 else { break } // any other marker ends the picture
            clean.storeBytes(of: 0xFF, toByteOffset: size, as: UInt8.self)
            size += 1
            from = next + 2
        }
        memset(clean + size, 0, padding)
        let endBit = size * 8

        let maxH = components.map(\.h).max()!, maxV = components.map(\.v).max()!
        let across = (width + 8 * maxH - 1) / (8 * maxH), down = (height + 8 * maxV - 1) / (8 * maxV)
        // Each square takes at least 2 bits, so a short file cannot claim a huge picture
        guard across * down * components.reduce(0, { $0 + $1.h * $1.v }) * 2 <= endBit + 64 else { return false }
        for i in components.indices {
            components[i].stride = across * components[i].h
            components[i].plane = [UInt8](repeating: 128, count: components[i].stride * down * components[i].v)
        }

        struct Work {
            let dc: UnsafePointer<UInt32>, ac: UnsafePointer<UInt32>, quick: UnsafePointer<UInt32>, plane: UnsafeMutablePointer<UInt8>
            let h: Int, v: Int, stride: Int, scale: Int32
            var last: Int32 = 0
        }
        var work: [Work] = []
        var owned: [UnsafeMutablePointer<UInt8>] = []
        defer { owned.forEach { $0.deallocate() } }
        for c in components {
            guard let d = dc[c.dcTable], let a = ac[c.acTable] else { return false }
            let plane = UnsafeMutablePointer<UInt8>.allocate(capacity: c.plane.count)
            plane.initialize(repeating: 128, count: c.plane.count)
            owned.append(plane)
            work.append(Work(dc: d.table, ac: a.table, quick: a.quick, plane: plane, h: c.h, v: c.v, stride: c.stride, scale: quantizers[c.quantizer]))
        }

        let source = UnsafeRawPointer(clean)
        let finished: Bool = work.withUnsafeMutableBufferPointer { work in
            var bit = 0, left = interval, restart = 0
            for row in 0..<down {
                for column in 0..<across {
                    if interval > 0 {
                        if left == 0 {
                            guard restart < restarts.count else { return false }
                            bit = restarts[restart]
                            restart += 1
                            left = interval
                            for i in 0..<work.count { work[i].last = 0 }
                        }
                        left -= 1
                    }
                    for i in 0..<work.count {
                        let c = work[i]
                        var last = c.last
                        for y in 0..<c.v {
                            for x in 0..<c.h {
                                guard bit <= endBit else { return false }
                                // The average, stored as the difference from the previous one
                                var window = eightBytes(source + (bit >> 3)) << UInt64(bit & 7)
                                let entry = c.dc[Int(window >> 48)]
                                let codeLength = Int(entry & 0xFF), bits = Int(entry >> 8)
                                guard codeLength > 0 else { return false }
                                if bits > 0 {
                                    let raw = Int32(truncatingIfNeeded: (window << UInt64(codeLength)) >> UInt64(64 - bits))
                                    last = last &+ (raw < (1 << Int32(bits - 1)) ? raw - (1 << Int32(bits)) + 1 : raw)
                                }
                                bit += codeLength + bits
                                let value = (last &* c.scale) >> 3 + 128
                                c.plane[(row * c.v + y) * c.stride + column * c.h + x] = UInt8(clamping: value)

                                // The details: only their lengths matter
                                var k = 1
                                while k < 64 {
                                    window = eightBytes(source + (bit >> 3)) << UInt64(bit & 7)
                                    for _ in 0..<2 { // one load holds at least two steps
                                        let steps = c.quick[Int(window >> 52)]
                                        var length = Int(steps & 0xFF), places = Int(steps >> 8 & 0xFF)
                                        if k + Int(steps >> 24) >= 64 || steps == 0 { // the last step, or a long code
                                            let step = c.ac[Int(window >> 48)]
                                            guard step != 0 else { return false }
                                            length = Int(step & 0xFF)
                                            places = Int(step >> 8)
                                        }
                                        bit += length
                                        k += places
                                        if k >= 64 { break }
                                        window <<= UInt64(length)
                                    }
                                }
                            }
                        }
                        work[i].last = last
                    }
                }
            }
            return true
        }
        guard finished else { return false }
        for i in components.indices { components[i].plane = Array(UnsafeBufferPointer(start: owned[i], count: components[i].plane.count)) }
        return true
    }

    private static func image(_ width: Int, _ height: Int, _ components: [Component]) -> CGImage? {
        let maxH = components.map(\.h).max()!, maxV = components.map(\.v).max()!
        let w = (width + 7) / 8, h = (height + 7) / 8
        var pixels = Data(count: w * h * 4)
        pixels.withUnsafeMutableBytes { (out: UnsafeMutableRawBufferPointer) in
            // Colors are often stored at half the resolution of the light, so blend between neighbors
            func sample(_ c: Component, _ x: Int, _ y: Int) -> Int {
                if c.h == maxH, c.v == maxV { return Int(c.plane[y * c.stride + x]) }
                let rows = c.plane.count / c.stride
                let fx = max(0, (2 * x + 1) * c.h * 128 / maxH - 128), fy = max(0, (2 * y + 1) * c.v * 128 / maxV - 128) // in 1/256
                let x0 = min(fx >> 8, c.stride - 1), y0 = min(fy >> 8, rows - 1)
                let x1 = min(x0 + 1, c.stride - 1), y1 = min(y0 + 1, rows - 1), a = fx & 255, b = fy & 255
                let top = Int(c.plane[y0 * c.stride + x0]) * (256 - a) + Int(c.plane[y0 * c.stride + x1]) * a
                let bottom = Int(c.plane[y1 * c.stride + x0]) * (256 - a) + Int(c.plane[y1 * c.stride + x1]) * a
                return (top * (256 - b) + bottom * b + 32768) >> 16
            }
            for y in 0..<h {
                for x in 0..<w {
                    let light = sample(components[0], x, y), at = (y * w + x) * 4
                    if components.count == 3 {
                        let blue = sample(components[1], x, y) - 128, red = sample(components[2], x, y) - 128
                        out[at] = UInt8(clamping: light + (91881 * red + 32768) >> 16)
                        out[at + 1] = UInt8(clamping: light - (22554 * blue + 46802 * red + 32768) >> 16)
                        out[at + 2] = UInt8(clamping: light + (116130 * blue + 32768) >> 16)
                    } else {
                        out[at] = UInt8(light); out[at + 1] = UInt8(light); out[at + 2] = UInt8(light)
                    }
                    out[at + 3] = 255
                }
            }
        }
        guard let provider = CGDataProvider(data: pixels as CFData), let space = CGColorSpace(name: CGColorSpace.sRGB) else { return nil }
        return CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: w * 4, space: space,
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipLast.rawValue), provider: provider,
                       decode: nil, shouldInterpolate: true, intent: .defaultIntent)
    }

    /// Answers "which code comes next?" for any 16 bits.
    private final class Codes {
        let table: UnsafePointer<UInt32>
        /// The same for the next 12 bits, small enough for the fastest memory and taking two short codes in one step:
        /// total length, total places, length of the first, places of the first.
        let quick: UnsafePointer<UInt32>
        private let quickStorage: UnsafeMutablePointer<UInt32>
        private let storage: UnsafeMutablePointer<UInt32>

        /// Averages: length of the code, then number of value bits. Details (`skipping`): length of code and value
        /// together, then how many of the 63 places it covers. Zero marks an invalid code.
        init?(counts: [Int], symbols: [UInt8], skipping: Bool) {
            storage = .allocate(capacity: 65536)
            storage.initialize(repeating: 0, count: 65536)
            table = UnsafePointer(storage)
            quickStorage = .allocate(capacity: 4096)
            quickStorage.initialize(repeating: 0, count: 4096)
            quick = UnsafePointer(quickStorage)
            var codeLengths = [UInt8](repeating: 0, count: skipping ? 4096 : 0) // for codes of up to 12 bits
            var next = 0, symbol = 0
            for length in 1...16 {
                for _ in 0..<counts[length - 1] {
                    let span = 1 << (16 - length)
                    guard next + span <= 65536 else { return nil }
                    let s = Int(symbols[symbol]), run = s >> 4, bits = s & 15
                    var entry = UInt32(length | s << 8)
                    if skipping { entry = UInt32(length + bits | (bits > 0 ? run + 1 : run == 15 ? 16 : 64) << 8) }
                    else if s > 11 { entry = 0 }
                    for i in next..<next + span { storage[i] = entry }
                    if skipping, length <= 12 { for i in next >> 4..<(next + span) >> 4 { codeLengths[i] = UInt8(length) } }
                    next += span
                    symbol += 1
                }
            }
            guard skipping else { return }
            for i in 0..<4096 where codeLengths[i] > 0 {
                let first = storage[i << 4], length = first & 0xFF, places = first >> 8
                var total = length, reach = places
                if length < 12, places < 64 {
                    let rest = (i << Int(length)) & 4095
                    if codeLengths[rest] > 0, Int(codeLengths[rest]) <= 12 - Int(length) {
                        total += storage[rest << 4] & 0xFF
                        reach += storage[rest << 4] >> 8
                    }
                }
                quickStorage[i] = total | reach << 8 | length << 16 | places << 24
            }
        }

        deinit { storage.deallocate(); quickStorage.deallocate() }
    }
}
