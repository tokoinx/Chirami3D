import Foundation
import simd

/// Reads a .glb or self-contained .gltf file into triangles in world space.
/// Files can come from anywhere, so every offset and index is checked before use.
struct ModelFile {
    enum Problem: Error { case notAModel, damaged, tooLarge, unsupported }

    struct Part {
        var positions: [SIMD3<Float>] = []
        var normals: [SIMD3<Float>] = []
        var uvs: [Float]?      // 2 per vertex
        var colors: [Float]?   // 4 per vertex
        var indices: [UInt32] = []
        var material: Document.Material?
    }

    private(set) var parts: [Part] = []
    private let document: Document
    private var buffers: [Data] = []

    private static let maximumTriangles = 4_000_000
    /// Files that require any other extension (such as Draco or Meshopt compression) are refused.
    private static let readableExtensions: Set<String> = [
        "KHR_mesh_quantization", "KHR_texture_transform", "KHR_texture_basisu", "EXT_texture_webp",
        "KHR_materials_unlit", "KHR_materials_emissive_strength", "KHR_materials_specular", "KHR_materials_ior",
        "KHR_materials_clearcoat", "KHR_materials_sheen", "KHR_materials_transmission", "KHR_materials_volume",
        "KHR_materials_variants", "KHR_lights_punctual",
    ]

    init(data: Data) throws {
        var json = data
        var binary: Data?
        if data.starts(with: Array("glTF".utf8)) {
            guard Self.word(data, 4) == 2 else { throw Problem.unsupported }
            var offset = 12
            var chunks: [UInt32: Data] = [:]
            while let length = Self.word(data, offset), let kind = Self.word(data, offset + 4) {
                let start = offset + 8, end = start + Int(length)
                guard end <= data.count else { throw Problem.damaged }
                if chunks[kind] == nil { chunks[kind] = data.dropFirst(start).prefix(Int(length)) }
                offset = end
            }
            guard let text = chunks[0x4E4F534A] else { throw Problem.damaged }
            json = text
            binary = chunks[0x004E4942]
        }
        do { document = try JSONDecoder().decode(Document.self, from: json) } catch { throw Problem.notAModel }
        guard Self.readableExtensions.isSuperset(of: document.extensionsRequired ?? []) else { throw Problem.unsupported }

        for (index, buffer) in (document.buffers ?? []).enumerated() {
            if let uri = buffer.uri {
                buffers.append(try Self.embedded(uri))
            } else if index == 0, let binary {
                buffers.append(binary)
            } else {
                throw Problem.damaged
            }
        }
        try readScene()
        guard parts.contains(where: { !$0.indices.isEmpty }) else { throw Problem.notAModel }
    }

    /// The encoded bytes of the image behind a texture, or nil when it is not a readable kind.
    func imageData(texture index: Int) -> Data? {
        guard let texture = try? item(document.textures, index),
              let source = texture.source ?? texture.extensions?.webp?.source,
              let image = try? item(document.images, source) else { return nil }
        if let uri = image.uri { return try? Self.embedded(uri) }
        guard let view = image.bufferView else { return nil }
        return try? bytes(view: view)
    }

    func sampler(texture index: Int) -> Document.Sampler? {
        guard let texture = try? item(document.textures, index), let sampler = texture.sampler else { return nil }
        return try? item(document.samplers, sampler)
    }

    // MARK: Scene

    private mutating func readScene() throws {
        let nodes = document.nodes ?? []
        let children = Set(nodes.flatMap { $0.children ?? [] })
        var roots = nodes.indices.filter { !children.contains($0) }
        if let scenes = document.scenes, !scenes.isEmpty { roots = try item(scenes, document.scene ?? 0).nodes ?? [] }

        var world: [Int: simd_float4x4] = [:]
        var order: [Int] = []
        var waiting: [(Int, simd_float4x4)] = roots.map { ($0, matrix_identity_float4x4) }
        while let (index, parent) = waiting.popLast() {
            guard world[index] == nil else { continue } // also stops loops in a damaged file
            let node = try item(nodes, index)
            let transform = parent * node.transform
            world[index] = transform
            order.append(index)
            for child in node.children ?? [] { waiting.append((child, transform)) }
        }

        var triangles = 0
        for index in order {
            let node = nodes[index]
            guard let mesh = node.mesh else { continue }
            for primitive in try item(document.meshes, mesh).primitives {
                guard var part = try read(primitive) else { continue }
                triangles += part.indices.count / 3
                guard triangles <= Self.maximumTriangles else { throw Problem.tooLarge }
                if let skin = node.skin, try pose(&part, primitive, item(document.skins, skin), world) {
                    // A skinned mesh is placed by its joints, not by its own node
                } else {
                    Self.move(&part, by: world[index]!)
                }
                parts.append(part)
            }
        }
    }

    private func read(_ primitive: Document.Primitive) throws -> Part? {
        let mode = primitive.mode ?? 4
        guard (4...6).contains(mode), let positionIndex = primitive.attributes["POSITION"] else { return nil }
        var part = Part()
        part.positions = try vectors(positionIndex)
        let count = part.positions.count

        var order: [UInt32]
        if let index = primitive.indices { order = try integers(index) } else { order = (0..<UInt32(count)).map { $0 } }
        guard order.allSatisfy({ $0 < count }) else { throw Problem.damaged }
        if mode != 4, order.count >= 3 { // strips and fans
            var list: [UInt32] = []
            for i in 0..<order.count - 2 {
                let swap = mode == 5 && i % 2 == 1
                list.append(mode == 6 ? order[0] : order[swap ? i + 1 : i])
                list.append(mode == 5 && swap ? order[i] : order[i + 1])
                list.append(order[i + 2])
            }
            order = list
        }
        part.indices = Array(order.prefix(order.count / 3 * 3))

        if let index = primitive.attributes["TEXCOORD_0"] {
            let (values, width) = try numbers(index)
            if width == 2, values.count == count * 2 { part.uvs = values }
        }
        if let index = primitive.attributes["COLOR_0"] {
            let (values, width) = try numbers(index)
            if width == 4, values.count == count * 4 { part.colors = values }
            if width == 3, values.count == count * 3 {
                var colors: [Float] = []
                for start in stride(from: 0, to: values.count, by: 3) { colors += values[start..<start + 3]; colors.append(1) }
                part.colors = colors
            }
        }
        if let index = primitive.attributes["NORMAL"] {
            part.normals = try vectors(index)
            guard part.normals.count == count else { throw Problem.damaged }
        } else {
            part.normals = Self.smoothNormals(part)
        }
        if let index = primitive.material { part.material = try item(document.materials, index) }
        return part
    }

    /// Bends the mesh into its resting pose. Returns false when the file lacks the data for it.
    private func pose(_ part: inout Part, _ primitive: Document.Primitive, _ skin: Document.Skin,
                      _ world: [Int: simd_float4x4]) throws -> Bool {
        guard let jointIndex = primitive.attributes["JOINTS_0"], let weightIndex = primitive.attributes["WEIGHTS_0"] else { return false }
        let count = part.positions.count
        let (joints, jointWidth) = try numbers(jointIndex, scaled: false)
        let (weights, weightWidth) = try numbers(weightIndex)
        guard jointWidth == 4, weightWidth == 4, joints.count == count * 4, weights.count == count * 4 else { throw Problem.damaged }

        var matrices = skin.joints.map { world[$0] ?? matrix_identity_float4x4 }
        if let index = skin.inverseBindMatrices {
            let (values, width) = try numbers(index)
            guard width == 16, values.count >= matrices.count * 16 else { throw Problem.damaged }
            for i in matrices.indices { matrices[i] *= simd_float4x4(Array(values[i * 16..<i * 16 + 16])) }
        }
        for v in 0..<count {
            var blend = simd_float4x4()
            var total: Float = 0
            for k in v * 4..<v * 4 + 4 where weights[k] > 0 {
                guard joints[k] >= 0, joints[k] < Float(matrices.count) else { throw Problem.damaged }
                blend += weights[k] * matrices[Int(joints[k])]
                total += weights[k]
            }
            guard total > 0 else { continue }
            let p = blend * SIMD4(part.positions[v], 1), n = blend * SIMD4(part.normals[v], 0)
            part.positions[v] = SIMD3(p.x, p.y, p.z) / total
            part.normals[v] = Self.unit(SIMD3(n.x, n.y, n.z))
        }
        return true
    }

    private static func move(_ part: inout Part, by m: simd_float4x4) {
        func axis(_ i: Int) -> SIMD3<Float> { SIMD3<Float>(m[i].x, m[i].y, m[i].z) }
        let linear = simd_float3x3(axis(0), axis(1), axis(2))
        let determinant = linear.determinant
        let normalMatrix = abs(determinant) > 1e-20 ? linear.inverse.transpose : linear
        for v in part.positions.indices {
            let p = m * SIMD4(part.positions[v], 1)
            part.positions[v] = SIMD3(p.x, p.y, p.z)
            part.normals[v] = unit(normalMatrix * part.normals[v])
        }
        if determinant < 0 { // a mirrored node turns its triangles inside out
            for i in stride(from: 0, to: part.indices.count, by: 3) { part.indices.swapAt(i, i + 1) }
        }
    }

    private static func smoothNormals(_ part: Part) -> [SIMD3<Float>] {
        var normals = [SIMD3<Float>](repeating: .zero, count: part.positions.count)
        for i in stride(from: 0, to: part.indices.count, by: 3) {
            let (a, b, c) = (Int(part.indices[i]), Int(part.indices[i + 1]), Int(part.indices[i + 2]))
            let n = simd_cross(part.positions[b] - part.positions[a], part.positions[c] - part.positions[a])
            normals[a] += n; normals[b] += n; normals[c] += n
        }
        return normals.map(unit)
    }

    private static func unit(_ v: SIMD3<Float>) -> SIMD3<Float> {
        let length = simd_length(v)
        return length > 0 && length.isFinite ? v / length : SIMD3(0, 1, 0)
    }

    // MARK: Raw data

    private func item<T>(_ list: [T]?, _ index: Int) throws -> T {
        guard let list, list.indices.contains(index) else { throw Problem.damaged }
        return list[index]
    }

    private static func word(_ data: Data, _ offset: Int) -> UInt32? {
        guard offset + 4 <= data.count else { return nil }
        return data.withUnsafeBytes { UInt32(littleEndian: $0.loadUnaligned(fromByteOffset: offset, as: UInt32.self)) }
    }

    /// Only data: addresses can be read; the sandbox hides neighboring files.
    private static func embedded(_ uri: String) throws -> Data {
        guard uri.hasPrefix("data:"), let comma = uri.firstIndex(of: ","), uri[..<comma].hasSuffix(";base64"),
              let data = Data(base64Encoded: String(uri[uri.index(after: comma)...])) else { throw Problem.unsupported }
        return data
    }

    private func bytes(view index: Int) throws -> Data {
        let view = try item(document.bufferViews, index)
        let buffer = try item(buffers, view.buffer)
        let start = view.byteOffset ?? 0
        guard start >= 0, start <= buffer.count, view.byteLength >= 0, view.byteLength <= buffer.count - start else { throw Problem.damaged }
        return buffer.dropFirst(start).prefix(view.byteLength)
    }

    private func vectors(_ index: Int) throws -> [SIMD3<Float>] {
        let (values, width) = try numbers(index)
        guard width == 3 else { throw Problem.damaged }
        var result: [SIMD3<Float>] = []
        result.reserveCapacity(values.count / 3)
        for i in stride(from: 0, to: values.count, by: 3) { result.append(SIMD3<Float>(values[i], values[i + 1], values[i + 2])) }
        return result
    }

    private func numbers(_ index: Int, scaled: Bool = true) throws -> (values: [Float], width: Int) {
        let accessor = try item(document.accessors, index)
        let scale = scaled && accessor.normalized == true
        var values: [Float] = []
        values.reserveCapacity(min(max(accessor.count, 0), 1_000_000) * 4)
        let width = try visit(accessor) { raw, offset, type in
            switch type {
            case 5120: let v = Float(raw.loadUnaligned(fromByteOffset: offset, as: Int8.self)); values.append(scale ? max(v / 127, -1) : v)
            case 5121: let v = Float(raw.loadUnaligned(fromByteOffset: offset, as: UInt8.self)); values.append(scale ? v / 255 : v)
            case 5122: let v = Float(raw.loadUnaligned(fromByteOffset: offset, as: Int16.self)); values.append(scale ? max(v / 32767, -1) : v)
            case 5123: let v = Float(raw.loadUnaligned(fromByteOffset: offset, as: UInt16.self)); values.append(scale ? v / 65535 : v)
            case 5125: values.append(Float(raw.loadUnaligned(fromByteOffset: offset, as: UInt32.self)))
            default:
                let v = raw.loadUnaligned(fromByteOffset: offset, as: Float.self)
                values.append(v.isFinite ? v : 0)
            }
        }
        return (values, width)
    }

    private func integers(_ index: Int) throws -> [UInt32] {
        var values: [UInt32] = []
        _ = try visit(try item(document.accessors, index)) { raw, offset, type in
            switch type {
            case 5121: values.append(UInt32(raw.loadUnaligned(fromByteOffset: offset, as: UInt8.self)))
            case 5123: values.append(UInt32(raw.loadUnaligned(fromByteOffset: offset, as: UInt16.self)))
            case 5125: values.append(raw.loadUnaligned(fromByteOffset: offset, as: UInt32.self))
            default: break
            }
        }
        return values
    }

    /// Calls `body` for each number of an accessor and returns how many numbers make one element.
    private func visit(_ accessor: Document.Accessor, _ body: (UnsafeRawBufferPointer, Int, Int) -> Void) throws -> Int {
        let sizes = [5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4]
        let widths = ["SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16]
        guard accessor.sparse == nil, let view = accessor.bufferView else { throw Problem.unsupported }
        guard let size = sizes[accessor.componentType], let width = widths[accessor.type] else { throw Problem.damaged }
        let data = try bytes(view: view)
        let step = try item(document.bufferViews, view).byteStride.flatMap { $0 > 0 ? $0 : nil } ?? size * width
        let start = accessor.byteOffset ?? 0
        guard accessor.count >= 0, accessor.count <= data.count, step >= size * width, step <= 4096, start >= 0, start <= data.count,
              accessor.count == 0 || (accessor.count - 1) * step + size * width <= data.count - start else { throw Problem.damaged }
        data.withUnsafeBytes { raw in
            for element in 0..<accessor.count {
                for part in 0..<width { body(raw, start + element * step + part * size, accessor.componentType) }
            }
        }
        return width
    }
}

/// The parts of the glTF 2.0 format that icons need.
struct Document: Decodable {
    var extensionsRequired: [String]?
    var scene: Int?
    var scenes: [Scene]?
    var nodes: [Node]?
    var meshes: [Mesh]?
    var skins: [Skin]?
    var materials: [Material]?
    var textures: [Texture]?
    var images: [Image]?
    var samplers: [Sampler]?
    var accessors: [Accessor]?
    var bufferViews: [BufferView]?
    var buffers: [Buffer]?

    struct Scene: Decodable { var nodes: [Int]? }
    struct Mesh: Decodable { var primitives: [Primitive] }
    struct Primitive: Decodable { var attributes: [String: Int]; var indices: Int?; var material: Int?; var mode: Int? }
    struct Skin: Decodable { var joints: [Int]; var inverseBindMatrices: Int? }
    struct Image: Decodable { var uri: String?; var bufferView: Int? }
    struct Sampler: Decodable { var wrapS: Int?; var wrapT: Int? }
    struct Buffer: Decodable { var uri: String? }
    struct BufferView: Decodable { var buffer: Int; var byteOffset: Int?; var byteLength: Int; var byteStride: Int? }
    struct Present: Decodable {}
    struct Accessor: Decodable {
        var bufferView: Int?; var byteOffset: Int?; var componentType: Int
        var normalized: Bool?; var count: Int; var type: String; var sparse: Present?
    }

    struct Node: Decodable {
        var children: [Int]?; var mesh: Int?; var skin: Int?
        var matrix: [Float]?; var translation: [Float]?; var rotation: [Float]?; var scale: [Float]?

        var transform: simd_float4x4 {
            if let matrix, matrix.count == 16 { return simd_float4x4(matrix) }
            var m = matrix_identity_float4x4
            if let r = rotation, r.count == 4 { m = simd_float4x4(simd_quatf(ix: r[0], iy: r[1], iz: r[2], r: r[3])) }
            if let s = scale, s.count == 3 { m[0] *= s[0]; m[1] *= s[1]; m[2] *= s[2] }
            if let t = translation, t.count == 3 { m[3] = SIMD4(t[0], t[1], t[2], 1) }
            return m
        }
    }

    struct Texture: Decodable {
        var source: Int?; var sampler: Int?; var extensions: Extensions?
        struct Extensions: Decodable {
            var webp: Webp?
            enum CodingKeys: String, CodingKey { case webp = "EXT_texture_webp" }
        }
        struct Webp: Decodable { var source: Int? }
    }

    struct TextureUse: Decodable {
        var index: Int; var texCoord: Int?; var extensions: Extensions?
        struct Extensions: Decodable {
            var transform: Transform?
            enum CodingKeys: String, CodingKey { case transform = "KHR_texture_transform" }
        }
        struct Transform: Decodable { var offset: [Float]?; var rotation: Float?; var scale: [Float]? }
    }

    struct Material: Decodable {
        var pbrMetallicRoughness: Surface?
        var emissiveFactor: [Float]?; var emissiveTexture: TextureUse?
        var alphaMode: String?; var alphaCutoff: Float?; var doubleSided: Bool?
        var extensions: Extensions?
        struct Surface: Decodable {
            var baseColorFactor: [Float]?; var baseColorTexture: TextureUse?
            var metallicFactor: Float?; var roughnessFactor: Float?; var metallicRoughnessTexture: TextureUse?
        }
        struct Extensions: Decodable {
            var unlit: Present?
            enum CodingKeys: String, CodingKey { case unlit = "KHR_materials_unlit" }
        }
    }
}

private extension simd_float4x4 {
    /// 16 numbers in column order, as glTF stores them.
    init(_ v: [Float]) {
        self.init(SIMD4(v[0], v[1], v[2], v[3]), SIMD4(v[4], v[5], v[6], v[7]),
                  SIMD4(v[8], v[9], v[10], v[11]), SIMD4(v[12], v[13], v[14], v[15]))
    }
}
