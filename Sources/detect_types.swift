// この Mac で .glb などに割り当てられている種類名（UTI）を調べて出力する（組み立て時だけ使う）
import Foundation
import UniformTypeIdentifiers

for ext in ["glb", "gltf", "fbx"] {
    for type in UTType.types(tag: ext, tagClass: .filenameExtension, conformingTo: nil) where !type.isDynamic {
        print(type.identifier)
    }
}
