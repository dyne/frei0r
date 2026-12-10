extern "C" {
#include "frei0r.h"
}

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

namespace {

bool check_frames(unsigned int width, unsigned int height) {
  const std::unique_ptr<void, decltype(&f0r_destruct)>
    instance(f0r_construct(width, height), f0r_destruct);
  if (!instance) {
    std::fprintf(stderr, "Could not construct Partik0l at %ux%u\n", width, height);
    return false;
  }

  constexpr uint32_t guard = 0x5ca7a93du;
  const std::size_t pixels = static_cast<std::size_t>(width) * height;
  std::vector<uint32_t> frame(pixels + 12, guard);
  const auto address = reinterpret_cast<std::uintptr_t>(frame.data());
  const auto padding = ((16 - address % 16) % 16) / sizeof(uint32_t);
  uint32_t* const output = frame.data() + 4 + padding;
  const auto guard_is_intact = [](uint32_t pixel) { return pixel == guard; };

  f0r_update(instance.get(), 0.25, nullptr, output);
  const std::vector<uint32_t> reference(output, output + pixels);
  bool moved = false;
  for (const double time : {0.25, 0.50, 0.75, 1.25, 1.75, 0.25}) {
    std::fill_n(output, pixels, guard);
    f0r_update(instance.get(), time, nullptr, output);

    if (!std::all_of(frame.data(), output, guard_is_intact) ||
        !std::all_of(output + pixels, frame.data() + frame.size(), guard_is_intact)) {
      std::fprintf(stderr, "Partik0l touched the frame guard at %ux%u\n", width, height);
      return false;
    }

    const auto grayscale = [](uint32_t pixel) {
      return pixel == (pixel & 0xFFu) * 0x01010101u;
    };
    if (!std::all_of(output, output + pixels, grayscale) ||
        std::none_of(output, output + pixels, [](uint32_t pixel) { return pixel != 0; })) {
      std::fprintf(stderr, "Partik0l did not draw grayscale particles at %ux%u\n", width, height);
      return false;
    }

    const bool matches = std::equal(reference.begin(), reference.end(), output);
    if (time == 0.25 && !matches) {
      std::fprintf(stderr, "Partik0l changed when returning to the same time at %ux%u\n",
                   width, height);
      return false;
    }
    moved = moved || !matches;
  }
  if (!moved)
    std::fprintf(stderr, "Partik0l did not animate at %ux%u\n", width, height);
  return moved;
}

} // namespace

int main() {
  if (!f0r_init())
    return 1;
  const bool passed = check_frames(8, 8) && check_frames(8, 64) &&
                      check_frames(64, 8) && check_frames(320, 184) &&
                      check_frames(184, 320);
  f0r_deinit();
  return passed ? 0 : 1;
}
