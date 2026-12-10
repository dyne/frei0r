/*
 *  Particle generator
 *  (c) Copyright 2004-2007 Denis Roio aka jaromil <jaromil@dyne.org>
 *
 *  blossom original algo is (c) 2003 by ragnar (waves 1.2)
 *  http://home.uninet.ee/~ragnar/waves
 *  further optimizations and changes followed
 *
 * This source code is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Public License as published 
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 *
 * This source code is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * Please refer to the GNU Public License for more details.
 *
 * You should have received a copy of the GNU Public License along with
 * this source code; if not, write to:
 * Free Software Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *
 * "$Id: gen_layer.cpp 845 2007-04-03 07:04:47Z jaromil $"
 *
 */

#include "frei0r.hpp"
#include "particle-path.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <limits>

namespace {

constexpr double tau = 6.283185307179586;
constexpr double motion_speed = 0.38;
constexpr int primary_primes[] = {2, 3, 5, 7};
constexpr int detail_primes[] = {11, 13, 17, 19, 23, 29, 31};

using Tint = std::array<unsigned char, 3>;

double unit_value(double value) {
  return std::max(0.0, std::min(value, 1.0));
}

unsigned char color_byte(float value) {
  return static_cast<unsigned char>(unit_value(value) * 255.0 + 0.5);
}

class Partik0l : public frei0r::source {
public:
  Partik0l(unsigned int, unsigned int);
  void update(double time, uint32_t* out) override;

private:
  void blossom_recal(bool simpler);
  void blossom(uint32_t* out, double time, double phase, bool custom_path) const;
  void blob(uint32_t* out, double x, double y, double core, double aura,
            double intensity, const Tint& tint) const;
  uint32_t next_random();

  double up = 0.0;
  double down = 0.0;
  double blend = 1.0;
  int primary_x, primary_y, detail_x, detail_y;
  uint32_t random_state;
  std::string path;
  ParticlePath path_expression;
  f0r_param_color_t color{1.0f, 1.0f, 1.0f};
  double core_size = 0.2;
  double aura_size = 0.8;
};

Partik0l::Partik0l(unsigned int, unsigned int)
  : random_state(static_cast<uint32_t>(std::time(nullptr))) {
  register_param(up, "up", "blossom on a higher prime number");
  register_param(down, "down", "blossom on a lower prime number");
  register_param(path, "path", "Optional x; y formulas using a (angle) and t (seconds)");
  register_param(color, "color", "Particle tint");
  register_param(core_size, "core size", "Radius of the bright particle core");
  register_param(aura_size, "aura size", "Width of the soft fade outside the core");
  blossom_recal(true);
}

uint32_t Partik0l::next_random() {
  random_state = random_state * 1073741789u + 32749u;
  return random_state >> 16;
}

void Partik0l::blossom_recal(bool simpler) {
  constexpr unsigned int primary_count = sizeof(primary_primes) / sizeof(*primary_primes);
  constexpr unsigned int detail_count = sizeof(detail_primes) / sizeof(*detail_primes);
  const auto x_index = next_random() % primary_count;
  const auto y_index = (x_index + 1 + next_random() % (primary_count - 1)) % primary_count;
  primary_x = primary_primes[x_index];
  primary_y = primary_primes[y_index];
  detail_x = detail_primes[next_random() % detail_count];
  detail_y = detail_primes[next_random() % detail_count];
  blend = simpler ? std::min(1.0, blend + 0.1) : std::max(0.1, blend - 0.1);
}

void Partik0l::update(double time, uint32_t* out) {
  if (width == 0 || height == 0 ||
      width > std::numeric_limits<std::size_t>::max() / sizeof(*out) / height)
    return;

  if (up) {
    blossom_recal(false);
    up = 0.0;
  } else if (down) {
    blossom_recal(true);
    down = 0.0;
  }

  std::fill_n(out, static_cast<std::size_t>(width) * height, 0u);
  const double seconds = std::isfinite(time) ? time : 0.0;
  const double phase = std::remainder(seconds, tau / motion_speed) * motion_speed;
  blossom(out, seconds, phase, path_expression.prepare(path));
}

void Partik0l::blossom(uint32_t* out, double time, double phase, bool custom_path) const {
  const unsigned int short_edge = std::min(width, height);
  const unsigned int count = 2 * std::min(short_edge, 96u);
  const double size_scale = std::min(8.0, std::max(1.25, short_edge / 8.0));
  const double core = size_scale * unit_value(core_size);
  const double aura = size_scale * unit_value(aura_size);
  if (core == 0.0 && aura == 0.0)
    return;

  const Tint tint{{color_byte(color.b), color_byte(color.g), color_byte(color.r)}};
  const double span = custom_path ? 0.5 : 0.43 + 0.02 * std::sin(2.0 * phase);

  for (unsigned int i = 0; i < count; ++i) {
    const double position = tau * i / count;
    const double pulse = 0.5 + 0.5 * std::sin(5.0 * position - 4.0 * phase);
    double x, y;
    if (custom_path) {
      if (!path_expression.sample(position, time, x, y))
        continue;
      x = std::max(-1.0, std::min(1.0, x));
      y = std::max(-1.0, std::min(1.0, y));
    } else {
      const double angle = position + phase;
      x = blend * std::sin(primary_x * angle + phase) +
          (1.0 - blend) * std::sin(detail_x * angle - phase);
      y = blend * std::cos(primary_y * angle - phase) +
          (1.0 - blend) * std::cos(detail_y * angle + phase);
    }
    const double scale = 0.60 + 0.40 * pulse;
    blob(out, width * (0.5 + span * x), height * (0.5 + span * y),
         core * scale, aura * scale, 90.0 + 100.0 * pulse, tint);
  }
}

void Partik0l::blob(uint32_t* out, double x, double y, double core, double aura,
                    double intensity, const Tint& tint) const {
  const double radius = core + aura;
  const double core_squared = core * core;
  const double radius_squared = radius * radius;
  const auto clip = [](double edge, unsigned int limit) {
    return static_cast<unsigned int>(std::max(0.0, std::min<double>(edge, limit)));
  };
  const auto left = clip(std::floor(x - radius), width);
  const auto top = clip(std::floor(y - radius), height);
  const auto right = clip(std::ceil(x + radius), width);
  const auto bottom = clip(std::ceil(y + radius), height);

  for (unsigned int row = top; row < bottom; ++row) {
    uint32_t* line = out + static_cast<std::size_t>(row) * width;
    const double dy = row + 0.5 - y;
    const double dy_squared = dy * dy;
    for (unsigned int column = left; column < right; ++column) {
      const double dx = column + 0.5 - x;
      const double distance_squared = dx * dx + dy_squared;
      if (distance_squared >= radius_squared)
        continue;

      const double falloff = distance_squared <= core_squared ? 1.0 :
        (radius_squared - distance_squared) / (radius_squared - core_squared);
      const auto glow = static_cast<unsigned int>(intensity * falloff * falloff + 0.5);
      if (glow == 0)
        continue;

      // BGRA8888 uses straight alpha. The glow changes coverage while the
      // selected tint stays constant through the core and aura.
      auto* pixel = reinterpret_cast<unsigned char*>(line + column);
      std::copy(tint.begin(), tint.end(), pixel);
      pixel[3] = static_cast<unsigned char>(std::min(255u, pixel[3] + glow));
    }
  }
}

} // namespace

static frei0r::construct<Partik0l> plugin("Partik0l",
				 "Particles generated on prime number sinusoidal blossoming",
				 "Jaromil",
				 0,3);
