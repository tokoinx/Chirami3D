// Asks for the icons of every file in a folder at once, as Finder does, and reports how long they took.
// usage: speed FOLDER SECONDS    fails when an icon is missing or the total exceeds SECONDS
import Cocoa
import QuickLookThumbnailing

let folder = URL(fileURLWithPath: CommandLine.arguments[1]), limit = Double(CommandLine.arguments[2])!
let files = try FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil).filter { $0.pathExtension == "glb" }
let start = Date()
var times: [Double] = [], failures = 0
for file in files {
    let request = QLThumbnailGenerator.Request(fileAt: file, size: CGSize(width: 128, height: 128), scale: 2, representationTypes: .thumbnail)
    QLThumbnailGenerator.shared.generateBestRepresentation(for: request) { result, _ in
        DispatchQueue.main.async {
            if result == nil { failures += 1 } else { times.append(Date().timeIntervalSince(start)) }
            guard times.count + failures == files.count else { return }
            let total = Date().timeIntervalSince(start)
            print(String(format: "SPEED %d files, first %.2fs, half %.2fs, all %.2fs, missing %d", files.count,
                         times.first ?? 0, times.isEmpty ? 0 : times[times.count / 2], total, failures))
            exit(failures == 0 && total <= limit ? 0 : 1)
        }
    }
}
DispatchQueue.main.asyncAfter(deadline: .now() + 600) { print("SPEED timeout: \(times.count) of \(files.count)"); exit(1) }
RunLoop.main.run()
