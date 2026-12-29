// Feeds thousands of damaged copies of a model to the reader. A crash fails the test.
// Build together with Sources/ModelFile.swift, with this file named main.swift.
import Foundation

let original = try Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[1]))
_ = try ModelFile(data: original)
var state: UInt64 = 42
func random(_ limit: Int) -> Int {
    state = state &* 6364136223846793005 &+ 1442695040888963407
    return Int((state >> 33) % UInt64(limit))
}
let jsonEnd = 20 + Int(original[12]) + Int(original[13]) << 8 + Int(original[14]) << 16
var refused = 0
for round in 0..<4000 {
    var copy = original
    for _ in 0...random(4) {
        let place = round % 4 == 0 ? random(copy.count) : 20 + random(jsonEnd - 20)
        let digit = (48...57).contains(copy[place])
        copy[place] = UInt8(digit ? 48 + random(10) : random(256)) // keeps many copies valid JSON with wrong numbers
    }
    if round % 7 == 0 { copy = copy.prefix(random(copy.count)) }
    do { _ = try ModelFile(data: Data(copy)) } catch { refused += 1 }
}
print("survived 4000 damaged files, refused \(refused)")
