import Cocoa
import ImageIO
import SceneKit

/// Draws a still picture of a model on a transparent background.
enum ModelPicture {
    /// One renderer for every icon: starting SceneKit costs far more than drawing a picture.
    private static let renderer: SCNRenderer? = MTLCreateSystemDefaultDevice().map { SCNRenderer(device: $0, options: nil) }
    private static let light = studio()
    private static let turn = NSLock()

    static func draw(_ model: ModelFile, pixels: CGFloat) -> NSImage? {
        guard let renderer, let frame = Frame(model) else { return nil }
        let scene = SCNScene()
        scene.background.contents = NSColor.clear
        scene.lightingEnvironment.contents = light
        scene.lightingEnvironment.intensity = 1.3

        let holder = SCNNode()
        holder.simdScale = SIMD3(repeating: 1 / frame.radius)
        holder.simdPosition = -frame.center / frame.radius
        scene.rootNode.addChildNode(holder)
        var pictures = Pictures(model: model, side: min(max(Int(pixels) * 2, 512), 1024))
        for part in model.parts where !part.indices.isEmpty {
            let shape = geometry(part)
            shape.materials = [material(part, &pictures)]
            holder.addChildNode(SCNNode(geometry: shape))
        }

        let sun = SCNNode()
        sun.light = SCNLight()
        sun.light!.type = .directional
        sun.light!.intensity = 700
        sun.simdPosition = SIMD3(3, 5, 4)
        sun.simdLook(at: .zero)
        scene.rootNode.addChildNode(sun)

        let camera = SCNNode()
        camera.camera = SCNCamera()
        camera.camera!.fieldOfView = CGFloat(Frame.fieldOfView)
        camera.camera!.zNear = 0.02
        camera.camera!.zFar = 60
        camera.simdPosition = frame.target + Frame.direction * frame.distance
        camera.simdLook(at: frame.target)
        scene.rootNode.addChildNode(camera)

        turn.lock() // files are read in parallel, but the renderer draws one icon at a time
        defer {
            renderer.scene = nil // frees the model
            turn.unlock()
        }
        renderer.scene = scene
        renderer.pointOfView = camera
        return renderer.snapshot(atTime: 0, with: CGSize(width: pixels, height: pixels), antialiasingMode: .multisampling4X)
    }

    /// Finds the camera position that fills the picture, looking from the same side as the viewer.
    private struct Frame {
        static let fieldOfView: Float = 30
        static let direction = simd_normalize(SIMD3<Float>(0.55, 0.35, 1))
        let center: SIMD3<Float>
        let radius: Float
        var target = SIMD3<Float>.zero
        var distance: Float = 0

        init?(_ model: ModelFile) {
            var low = SIMD3<Float>(repeating: .infinity), high = -low
            for part in model.parts {
                for index in part.indices { low = simd_min(low, part.positions[Int(index)]); high = simd_max(high, part.positions[Int(index)]) }
            }
            center = (low + high) / 2
            radius = simd_length(high - low) / 2
            guard radius > 0, radius.isFinite else { return nil }

            let right = simd_normalize(simd_cross(SIMD3(0, 1, 0), Self.direction)), up = simd_cross(Self.direction, right)
            let total = model.parts.reduce(0) { $0 + $1.indices.count }
            let step = max(1, total / 60_000) // a sample is enough to frame a large model
            var points: [SIMD3<Float>] = []
            for part in model.parts {
                for i in stride(from: 0, to: part.indices.count, by: step) {
                    let p = (part.positions[Int(part.indices[i])] - center) / radius
                    points.append(SIMD3(simd_dot(p, right), simd_dot(p, up), simd_dot(p, Self.direction)))
                }
            }
            let halfAngle: Float = Self.fieldOfView * Float.pi / 360
            let slope: Float = tan(halfAngle) * 0.94 // leaves a small margin
            var x: Float = 0, y: Float = 0
            for _ in 0..<6 {
                distance = Self.reach(points, x, y, slope)
                var left: Float = .infinity, rightmost = -left, bottom: Float = .infinity, top = -bottom
                for p in points {
                    let depth = distance - p.z
                    left = min(left, (p.x - x) / depth); rightmost = max(rightmost, (p.x - x) / depth)
                    bottom = min(bottom, (p.y - y) / depth); top = max(top, (p.y - y) / depth)
                }
                x += (left + rightmost) / 2 * distance
                y += (bottom + top) / 2 * distance
            }
            distance = Self.reach(points, x, y, slope)
            target = right * x + up * y
        }

        /// How far the camera must stand to see every point when aimed at (x, y).
        private static func reach(_ points: [SIMD3<Float>], _ x: Float, _ y: Float, _ slope: Float) -> Float {
            var result: Float = 0.1
            for p in points {
                let side: Float = max(abs(p.x - x), abs(p.y - y))
                result = max(result, p.z + side / slope)
            }
            return result
        }
    }

    private static func geometry(_ part: ModelFile.Part) -> SCNGeometry {
        func source(_ data: Data, _ semantic: SCNGeometrySource.Semantic, _ count: Int, _ width: Int, _ stride: Int) -> SCNGeometrySource {
            SCNGeometrySource(data: data, semantic: semantic, vectorCount: count, usesFloatComponents: true,
                              componentsPerVector: width, bytesPerComponent: 4, dataOffset: 0, dataStride: stride)
        }
        func bytes<T>(_ values: [T]) -> Data { values.withUnsafeBytes { Data($0) } }
        let count = part.positions.count, step = MemoryLayout<SIMD3<Float>>.stride
        var sources = [source(bytes(part.positions), .vertex, count, 3, step), source(bytes(part.normals), .normal, count, 3, step)]
        if let uvs = part.uvs { sources.append(source(bytes(uvs), .texcoord, count, 2, 8)) }
        if let colors = part.colors { sources.append(source(bytes(colors), .color, count, 4, 16)) }
        let element = SCNGeometryElement(data: bytes(part.indices), primitiveType: .triangles,
                                         primitiveCount: part.indices.count / 3, bytesPerIndex: 4)
        return SCNGeometry(sources: sources, elements: [element])
    }

    /// Decodes each texture once, no larger than an icon needs.
    private struct Pictures {
        let model: ModelFile
        let side: Int
        private var decoded: [Int: CGImage] = [:]

        init(model: ModelFile, side: Int) {
            self.model = model
            self.side = side
        }

        mutating func image(_ index: Int) -> CGImage? {
            if let image = decoded[index] { return image }
            guard let data = model.imageData(texture: index) else { return nil }
            if let small = SmallJPEG.decode(data, side: side) {
                decoded[index] = small
                return small
            }
            guard let source = CGImageSourceCreateWithData(data as CFData, [kCGImageSourceShouldCache: false] as CFDictionary) else { return nil }
            let info = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any]
            let longest = max(info?[kCGImagePropertyPixelWidth] as? Int ?? 0, info?[kCGImagePropertyPixelHeight] as? Int ?? 0)
            let factor = [8, 4, 2].first { longest / $0 >= side } ?? 1 // skips work for large images
            let options: [CFString: Any] = [kCGImageSourceSubsampleFactor: factor, kCGImageSourceShouldCacheImmediately: true]
            decoded[index] = CGImageSourceCreateImageAtIndex(source, 0, options as CFDictionary)
            return decoded[index]
        }
    }

    private static func material(_ part: ModelFile.Part, _ pictures: inout Pictures) -> SCNMaterial {
        let result = SCNMaterial(), material = part.material, surface = material?.pbrMetallicRoughness
        result.lightingModel = material?.extensions?.unlit == nil ? .physicallyBased : .constant
        result.isDoubleSided = material?.doubleSided ?? false

        func apply(_ use: Document.TextureUse?, to property: SCNMaterialProperty, _ pictures: inout Pictures) -> Bool {
            guard let use, (use.texCoord ?? 0) == 0, part.uvs != nil else { return false }
            guard let image = pictures.image(use.index) else { return false }
            let sampler = pictures.model.sampler(texture: use.index)
            property.contents = image
            property.wrapS = wrap(sampler?.wrapS)
            property.wrapT = wrap(sampler?.wrapT)
            property.mipFilter = .linear
            if let t = use.extensions?.transform {
                let s = t.scale ?? [1, 1], o = t.offset ?? [0, 0], c = cos(t.rotation ?? 0), n = sin(t.rotation ?? 0)
                if s.count == 2, o.count == 2 {
                    var m = SCNMatrix4Identity
                    m.m11 = CGFloat(c * s[0]); m.m12 = CGFloat(-n * s[0])
                    m.m21 = CGFloat(n * s[1]); m.m22 = CGFloat(c * s[1])
                    m.m41 = CGFloat(o[0]); m.m42 = CGFloat(o[1])
                    property.contentsTransform = m
                }
            }
            return true
        }

        let factor = surface?.baseColorFactor ?? [1, 1, 1, 1]
        let base = color(factor)
        if apply(surface?.baseColorTexture, to: result.diffuse, &pictures) {
            result.multiply.contents = base
        } else {
            result.diffuse.contents = base
        }
        let metal = CGFloat(surface?.metallicFactor ?? 1), rough = CGFloat(surface?.roughnessFactor ?? 1)
        if apply(surface?.metallicRoughnessTexture, to: result.metalness, &pictures) {
            result.metalness.textureComponents = .blue
            result.metalness.intensity = metal
            _ = apply(surface?.metallicRoughnessTexture, to: result.roughness, &pictures)
            result.roughness.textureComponents = .green
            result.roughness.intensity = rough
        } else {
            // A material with no settings at all would be a dark mirror; show it as plain clay
            result.metalness.contents = NSNumber(value: Double(surface == nil ? 0 : metal))
            result.roughness.contents = NSNumber(value: Double(rough))
        }
        let glow = material?.emissiveFactor ?? [0, 0, 0]
        if glow.contains(where: { $0 > 0 }), !apply(material?.emissiveTexture, to: result.emission, &pictures) {
            result.emission.contents = color(glow + [1])
        }

        switch material?.alphaMode {
        case "BLEND":
            if factor.count == 4 { result.transparency = CGFloat(factor[3]) }
            result.writesToDepthBuffer = false
        case "MASK":
            let cutoff = min(max(material?.alphaCutoff ?? 0.5, 0), 1)
            result.shaderModifiers = [.surface: "if (_surface.diffuse.a < \(cutoff)) { discard_fragment(); } _surface.diffuse.a = 1.0;"]
        default:
            // Opaque materials ignore transparency in the image. Most images have none, and a custom shader is slow to build
            guard let use = surface?.baseColorTexture, let image = pictures.image(use.index), image.hasAlpha else { break }
            result.shaderModifiers = [.surface: "_surface.diffuse.a = 1.0;"]
        }
        return result
    }

    private static func color(_ v: [Float]) -> NSColor {
        guard v.count >= 3, let space = CGColorSpace(name: CGColorSpace.linearSRGB),
              let linear = CGColor(colorSpace: space, components: [CGFloat(v[0]), CGFloat(v[1]), CGFloat(v[2]), 1]) else { return .white }
        return NSColor(cgColor: linear)?.usingColorSpace(.sRGB) ?? .white
    }

    private static func wrap(_ mode: Int?) -> SCNWrapMode {
        switch mode {
        case 33071: return .clamp
        case 33648: return .mirror
        default: return .repeat
        }
    }

    /// Soft light from above, so that shiny surfaces have something to reflect.
    private static func studio() -> CGImage? {
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        guard let context = CGContext(data: nil, width: 256, height: 128, bitsPerComponent: 8, bytesPerRow: 0, space: space,
                                      bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue),
              let gradient = CGGradient(colorsSpace: space, colors: [CGColor(gray: 0.32, alpha: 1), CGColor(gray: 0.62, alpha: 1),
                                                                    CGColor(gray: 0.98, alpha: 1)] as CFArray, locations: [0, 0.5, 1]) else { return nil }
        context.drawLinearGradient(gradient, start: .zero, end: CGPoint(x: 0, y: 128), options: [])
        context.setFillColor(CGColor(gray: 1, alpha: 1))
        for x in [20, 105, 190] { context.fill(CGRect(x: x, y: 78, width: 38, height: 30)) }
        return context.makeImage()
    }
}

private extension CGImage {
    var hasAlpha: Bool { ![.none, .noneSkipFirst, .noneSkipLast].contains(alphaInfo) }
}
