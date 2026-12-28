import Foundation

/// Text in the user's language, shared with the viewer page.
/// Each file in Resources/viewer/locales is one language; adding a file adds a language.
enum Strings {
    static let available: [String] = {
        let folder = ViewerFiles.root.appendingPathComponent("locales")
        let files = (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []
        return files.filter { $0.hasSuffix(".json") }.map { String($0.dropLast(5)) }.sorted()
    }()

    static let language: String = {
        // Asking one preference at a time makes an unsupported first choice fall through
        // to the next one instead of to an arbitrary language.
        for preference in Locale.preferredLanguages {
            let code = Locale.Language(identifier: preference).languageCode
            let sameLanguage = available.filter { Locale.Language(identifier: $0).languageCode == code }
            if let match = Bundle.preferredLocalizations(from: sameLanguage, forPreferences: [preference]).first,
               sameLanguage.contains(match) {
                return match
            }
        }
        return "en"
    }()

    private static let table: [String: String] = {
        let file = ViewerFiles.root.appendingPathComponent("locales/\(language).json")
        guard let data = try? Data(contentsOf: file) else { return [:] }
        return (try? JSONDecoder().decode([String: String].self, from: data)) ?? [:]
    }()

    static subscript(key: String) -> String {
        (table[key] ?? key).replacingOccurrences(of: "{app}", with: "Chirami3D")
    }
}
