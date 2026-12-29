// Reads a .glb or self-contained .gltf file and draws a still picture of it, without a graphics card.
// Plain C++ with no Windows code, so it can be tested anywhere.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace chirami {

struct Image {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba; // 4 bytes per pixel, not premultiplied
    bool empty() const { return rgba.empty(); }
};

/// Turns PNG, JPEG or other image bytes into pixels. `side` is the smallest useful size of the longer edge.
using ImageDecoder = std::function<Image(const uint8_t* data, size_t size, int side)>;

/// Draws the model on a transparent background. The result is empty when the file cannot be drawn.
/// Files can come from anywhere, so nothing in them is trusted.
Image drawModel(const uint8_t* data, size_t size, int pixels, const ImageDecoder& decode);

} // namespace chirami
