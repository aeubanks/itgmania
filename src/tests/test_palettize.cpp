#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <memory>
#include <set>
#include <vector>

#include "RageSurface.h"
#include "RageSurfaceUtils_Palettize.h"
#include "RageUtil/Endian.h"

namespace {

template <typename PixelFn>
std::unique_ptr<RageSurface> MakeRgbaSurface(
    int width, int height, PixelFn pixel_fn) {
  std::unique_ptr<RageSurface> surface(CreateSurface(
      width, height, 32, Swap32BE(0xFF000000), Swap32BE(0x00FF0000),
      Swap32BE(0x0000FF00), Swap32BE(0x000000FF)));
  for (int y = 0; y < height; ++y) {
    uint8_t* row = surface->pixels_ + y * surface->pitch_;
    for (int x = 0; x < width; ++x) {
      const RageSurfaceColor c = pixel_fn(x, y);
      row[x * 4 + 0] = c.r_;
      row[x * 4 + 1] = c.g_;
      row[x * 4 + 2] = c.b_;
      row[x * 4 + 3] = c.a_;
    }
  }
  return surface;
}

void PalettizeSurface(
    std::unique_ptr<RageSurface>& surface, int colors, bool dither) {
  RageSurface* raw = surface.release();
  RageSurfaceUtils::Palettize(raw, colors, dither);
  surface.reset(raw);
}

TEST(PalettizeTest, PreservesExactPaletteWithinColorLimit) {
  const std::array<RageSurfaceColor, 4> expected_colors = {{
      {255, 0, 0, 255},
      {0, 255, 0, 200},
      {0, 0, 255, 128},
      {255, 255, 0, 64},
  }};
  auto color_at = [&](int x, int y) {
    return expected_colors[(y * 4 + x) % expected_colors.size()];
  };

  auto surface = MakeRgbaSurface(4, 4, color_at);
  PalettizeSurface(surface, 256, false);

  ASSERT_NE(surface, nullptr);
  EXPECT_EQ(surface->w_, 4);
  EXPECT_EQ(surface->h_, 4);
  EXPECT_EQ(surface->format_->bits_per_pixel_, 8);
  EXPECT_EQ(surface->format_->bytes_per_pixel_, 1);
  ASSERT_NE(surface->format_->palette_, nullptr);
  ASSERT_EQ(surface->format_->palette_->ncolors_, 4);

  const RageSurfacePalette& pal = *surface->format_->palette_;
  for (int y = 0; y < surface->h_; ++y) {
    const uint8_t* row = surface->pixels_ + y * surface->pitch_;
    for (int x = 0; x < surface->w_; ++x) {
      ASSERT_LT(row[x], pal.ncolors_);
      EXPECT_EQ(pal.colors_[row[x]], color_at(x, y));
    }
  }
}

TEST(PalettizeTest, MedianCutReducesColorsWithAndWithoutDither) {
  constexpr int kWidth = 32;
  constexpr int kHeight = 16;
  constexpr int kTargetColors = 16;
  auto gradient = [](int x, int y) {
    return RageSurfaceColor(
        static_cast<uint8_t>(x * 8), static_cast<uint8_t>(y * 16),
        static_cast<uint8_t>((x + y) * 5), 255);
  };

  std::vector<uint8_t> undithered_pixels;
  std::vector<uint8_t> dithered_pixels;

  for (bool dither : {false, true}) {
    auto surface = MakeRgbaSurface(kWidth, kHeight, gradient);
    PalettizeSurface(surface, kTargetColors, dither);

    ASSERT_NE(surface, nullptr);
    EXPECT_EQ(surface->w_, kWidth);
    EXPECT_EQ(surface->h_, kHeight);
    EXPECT_EQ(surface->format_->bits_per_pixel_, 8);
    ASSERT_NE(surface->format_->palette_, nullptr);
    ASSERT_EQ(surface->format_->palette_->ncolors_, kTargetColors);

    std::set<uint8_t> used_indices;
    std::vector<uint8_t>& out = dither ? dithered_pixels : undithered_pixels;
    out.reserve(kWidth * kHeight);
    for (int y = 0; y < kHeight; ++y) {
      const uint8_t* row = surface->pixels_ + y * surface->pitch_;
      for (int x = 0; x < kWidth; ++x) {
        ASSERT_LT(row[x], kTargetColors);
        used_indices.insert(row[x]);
        out.push_back(row[x]);
      }
    }
    EXPECT_GT(used_indices.size(), 1u);
  }

  EXPECT_NE(undithered_pixels, dithered_pixels);
}

TEST(PalettizeTest, HighColorCountHalvesMaxvalRetryLoop) {
  constexpr int kWidth = 200;
  constexpr int kHeight = 200;
  // 40,000 unique (r, g) pairs exceed MAXCOLORS (32,767), forcing maxval
  // halving and the std::nullopt retry path.
  auto surface = MakeRgbaSurface(kWidth, kHeight, [](int x, int y) {
    const int idx = y * kWidth + x;
    return RageSurfaceColor(
        static_cast<uint8_t>(idx & 0xFF),
        static_cast<uint8_t>((idx >> 8) & 0xFF),
        static_cast<uint8_t>((x * 3 + y * 5) & 0xFF), 255);
  });

  PalettizeSurface(surface, 256, true);

  ASSERT_NE(surface, nullptr);
  EXPECT_EQ(surface->w_, kWidth);
  EXPECT_EQ(surface->h_, kHeight);
  EXPECT_EQ(surface->format_->bits_per_pixel_, 8);
  ASSERT_NE(surface->format_->palette_, nullptr);
  ASSERT_GT(surface->format_->palette_->ncolors_, 1);
  ASSERT_LE(surface->format_->palette_->ncolors_, 256);

  const int ncolors = surface->format_->palette_->ncolors_;
  for (int y = 0; y < kHeight; ++y) {
    const uint8_t* row = surface->pixels_ + y * surface->pitch_;
    for (int x = 0; x < kWidth; ++x) {
      ASSERT_LT(row[x], ncolors);
    }
  }
}

}  // namespace
