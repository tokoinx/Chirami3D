// Prints the text visible in a screenshot. CI uses it to check that a preview really appeared.
import Foundation
import Vision

let request = VNRecognizeTextRequest()
request.recognitionLevel = .accurate
request.recognitionLanguages = [CommandLine.arguments[2]]
request.usesLanguageCorrection = false
try VNImageRequestHandler(url: URL(fileURLWithPath: CommandLine.arguments[1])).perform([request])
for line in request.results ?? [] { print(line.topCandidates(1).first?.string ?? "") }
