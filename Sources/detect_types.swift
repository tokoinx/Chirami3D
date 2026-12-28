// Build-time helper: prints the type names (UTIs) this Mac assigns to each file extension.
import Foundation
import UniformTypeIdentifiers

for ext in ["glb", "gltf", "fbx"] {
    for type in UTType.types(tag: ext, tagClass: .filenameExtension, conformingTo: nil) where !type.isDynamic {
        print(type.identifier)
    }
}
