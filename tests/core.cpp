// Tests core/ without any system around it. Build with sanitizers and run from the repository folder.
//   core MODEL...    draws each file, then thousands of damaged copies of it; a crash or memory error fails
#include "../core/chirami_core.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

static ChiramiImage noPicture(const uint8_t*, size_t, int, void*) { return {}; }

static uint64_t state = 9;
static size_t pick(size_t limit) {
    state = state * 6364136223846793005u + 1442695040888963407u;
    return static_cast<size_t>((state >> 33) % limit);
}

int main(int count, char** names) {
    bool failed = false;
    for (int n = 1; n < count; n++) {
        std::ifstream file(names[n], std::ios::binary);
        const std::vector<uint8_t> original(std::istreambuf_iterator<char>(file), {});
        ChiramiImage image = chirami_draw(original.data(), original.size(), 64, noPicture, nullptr);
        int visible = 0;
        for (int i = 0; i < image.width * image.height; i++) visible += image.rgba[i * 4 + 3] > 127;
        std::free(image.rgba);
        bool good = visible > 64 * 64 / 10;
        failed = failed || !good;

        const bool glb = original.size() > 20 && !std::memcmp(original.data(), "glTF", 4);
        const size_t text = glb ? 20 + (original[12] | original[13] << 8 | original[14] << 16) : original.size();
        const int rounds = glb ? 600 : 60;
        int refused = 0;
        for (int round = 0; round < rounds; round++) {
            std::vector<uint8_t> copy = original;
            for (size_t i = 0, changes = 1 + pick(5); i < changes; i++) {
                size_t at = round % 2 && glb ? 20 + pick(text - 20) : pick(copy.size());
                bool digit = copy[at] >= '0' && copy[at] <= '9'; // keeps many copies readable, with wrong numbers
                copy[at] = static_cast<uint8_t>(digit ? '0' + pick(10) : pick(256));
            }
            if (round % 7 == 0) copy.resize(pick(copy.size()));
            copy.shrink_to_fit();
            ChiramiImage result = chirami_draw(copy.data(), copy.size(), 24, noPicture, nullptr);
            if (!result.rgba) refused++;
            std::free(result.rgba);
        }
        std::printf("%s %s, survived %d damaged copies, refused %d\n", good ? "PASS" : "FAIL", names[n], rounds, refused);
    }
    return failed;
}
