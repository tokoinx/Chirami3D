// Reads a 3D model and draws a still picture of it, without a graphics card.
// Shared by the macOS and Windows icons. Plain C so that Swift can call it.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int width, height;
    uint8_t* rgba; // 4 bytes per pixel, not premultiplied; allocated with malloc
} ChiramiImage;

/// Turns PNG, JPEG or other image bytes into pixels. `side` is the smallest useful size of the longer edge.
/// Returns an image without pixels when it cannot.
typedef ChiramiImage (*ChiramiDecoder)(const uint8_t* data, size_t size, int side, void* context);

/// Draws a .glb, self-contained .gltf or .fbx file on a transparent background.
/// The result has no pixels when the file cannot be drawn. Files can come from anywhere, so nothing in them is trusted.
ChiramiImage chirami_draw(const uint8_t* data, size_t size, int pixels, ChiramiDecoder decode, void* context);

#ifdef __cplusplus
}
#endif
