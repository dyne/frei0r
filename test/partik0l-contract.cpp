extern "C" {
#include "frei0r.h"
}

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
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

bool check_path() {
  f0r_param_info_t info{};
  f0r_get_param_info(&info, 2);
  if (info.type != F0R_PARAM_STRING || !info.name || std::string(info.name) != "path")
    return false;

  constexpr unsigned int width = 96;
  constexpr unsigned int height = 64;
  const std::unique_ptr<void, decltype(&f0r_destruct)>
    instance(f0r_construct(width, height), f0r_destruct);
  if (!instance)
    return false;

  alignas(16) std::array<uint32_t, width * height> frame;
  const auto set_path = [&](const std::string& text) {
    f0r_param_string value = const_cast<char*>(text.c_str());
    f0r_set_param_value(instance.get(), &value, 2);
  };
  const auto render = [&](double time) {
    f0r_update(instance.get(), time, nullptr, frame.data());
  };
  const auto pixel = [&](unsigned int x, unsigned int y) {
    return frame[y * width + x];
  };

  render(0.25);
  const auto blossom = frame;
  set_path(" 0.25 + 0.25 * sin(pi / 2 + t) ; -0.5 * cos(pi) ");
  render(0.0);
  if (!pixel(72, 48) || pixel(60, 48))
    return false;
  render(1.5707963267948966);
  if (!pixel(60, 48) || pixel(72, 48))
    return false;

  set_path("cos(a) / 2; sin(a) / 2");
  render(0.25);
  if (!pixel(72, 32) || !pixel(48, 16) || pixel(48, 32))
    return false;

  set_path("abs(-3); -sqrt(4)");
  render(0.25);
  if (!pixel(width - 1, 0) || pixel(width / 2, height / 2))
    return false;

  set_path("mix(-1,1,smoothstep(0,1,fract(-.25))); clamp(pow(2,2),0,1)/2");
  render(0.25);
  if (!pixel(81, 48) || pixel(72, 48))
    return false;

  set_path("min(.5,tan(pi/4)); max(-.5,floor(-.25))");
  render(0.25);
  if (!pixel(72, 16) || pixel(72, 32))
    return false;

  set_path("atan2(1,0)/pi; tau/pi-2");
  render(0.25);
  if (!pixel(72, 32))
    return false;

  set_path("smoothstep(-pow(10,308),pow(10,308),0); mix(-.5,0,2)");
  render(0.25);
  if (!pixel(72, 48))
    return false;

  const char* const undefined[] = {"0; 1/t", "clamp(0,1,-1); 0",
                                   "smoothstep(1,0,.5); 0", "pow(-1,.5); 0"};
  for (const char* text : undefined) {
    set_path(text);
    render(0.0);
    if (std::any_of(frame.begin(), frame.end(), [](uint32_t value) { return value != 0; }))
      return false;
  }

  const std::string invalid[] = {"sin(; cos(a)", "a; t extra", "a; sqrt(-t",
                                "mix(0,1);0", "min(0,1,2);0", "clamp(0,1,);0",
                                std::string(513, '1'), std::string(40, '(') + "0;0", ""};
  for (const auto& text : invalid) {
    set_path(text);
    render(0.25);
    if (frame != blossom)
      return false;
  }
  return true;
}

} // namespace

int main() {
  if (!f0r_init())
    return 1;
  const bool passed = check_frames(8, 8) && check_frames(8, 64) &&
                      check_frames(64, 8) && check_frames(320, 184) &&
                      check_frames(184, 320);
  const bool path_passed = check_path();
  if (!path_passed)
    std::fprintf(stderr, "Partik0l formula path contract failed\n");
  f0r_deinit();
  return passed && path_passed ? 0 : 1;
}
