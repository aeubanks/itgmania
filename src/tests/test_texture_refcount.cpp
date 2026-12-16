#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include "ActorMultiVertex.h"
#include "RageTexture.h"
#include "RageTextureID.h"
#include "RageTextureManager.h"
#include "RageUtil.h"
#include "Sprite.h"
#include "global.h"

namespace {

class ScopedTextureManager {
 public:
  ScopedTextureManager() {
    ASSERT(TEXTUREMAN == nullptr);
    TEXTUREMAN = new RageTextureManager;
  }

  ~ScopedTextureManager() { RageUtil::SafeDelete(TEXTUREMAN); }

  ScopedTextureManager(const ScopedTextureManager&) = delete;
  ScopedTextureManager& operator=(const ScopedTextureManager&) = delete;
};

class FakeTexture : public RageTexture {
 public:
  explicit FakeTexture(RageTextureID id) : RageTexture(id) {
    source_width_ = texture_width_ = image_width_ = 4;
    source_height_ = texture_height_ = image_height_ = 2;
    CreateFrameRects();
    ref_count_ = 0;
  }

  uintptr_t GetTexHandle() const override { return 1; }
};

FakeTexture* RegisterFakeTexture(const std::string& filename) {
  RageTextureID adjusted_id(filename);
  TEXTUREMAN->AdjustTextureID(adjusted_id);
  auto* texture = new FakeTexture(adjusted_id);
  TEXTUREMAN->RegisterTexture(RageTextureID(filename), texture);
  return texture;
}

TEST(TextureRefcountTest, SpriteRepeatedLoadDoesNotLeakRefcount) {
  ScopedTextureManager texture_manager;

  const RageTextureID unadjusted_id("fake_sprite 2x1.png");
  FakeTexture* fake_texture = RegisterFakeTexture(unadjusted_id.filename_);
  EXPECT_NE(fake_texture->GetID(), unadjusted_id);

  {
    Sprite sprite;
    sprite.Load(unadjusted_id);
    EXPECT_EQ(sprite.GetTexture(), fake_texture);
    EXPECT_EQ(fake_texture->ref_count_, 1);

    sprite.Load(unadjusted_id);
    EXPECT_EQ(sprite.GetTexture(), fake_texture);
    EXPECT_EQ(fake_texture->ref_count_, 1);

    sprite.UnloadTexture();
    EXPECT_EQ(fake_texture->ref_count_, 0);
  }
  EXPECT_EQ(fake_texture->ref_count_, 0);

  RageTexture* default_texture = nullptr;
  {
    Sprite sprite;
    const RageTextureID default_id = TEXTUREMAN->GetDefaultTextureID();
    sprite.Load(default_id);
    default_texture = sprite.GetTexture();
    ASSERT_NE(default_texture, nullptr);
    EXPECT_EQ(default_texture->ref_count_, 1);

    sprite.Load(default_id);
    EXPECT_EQ(sprite.GetTexture(), default_texture);
    EXPECT_EQ(default_texture->ref_count_, 1);
  }
  EXPECT_EQ(default_texture->ref_count_, 0);
}

TEST(TextureRefcountTest, SpriteSelfSetTextureReleasesDuplicateAndKeepsState) {
  ScopedTextureManager texture_manager;

  const RageTextureID unadjusted_id("fake_sprite_state 2x1.png");
  FakeTexture* fake_texture = RegisterFakeTexture(unadjusted_id.filename_);

  {
    Sprite sprite;
    sprite.Load(unadjusted_id);
    ASSERT_EQ(sprite.GetNumStates(), 2);
    sprite.SetState(1);
    EXPECT_EQ(sprite.GetState(), 1);
    EXPECT_EQ(fake_texture->ref_count_, 1);

    sprite.SetTexture(TEXTUREMAN->CopyTexture(fake_texture));
    EXPECT_EQ(sprite.GetTexture(), fake_texture);
    EXPECT_EQ(fake_texture->ref_count_, 1);
    EXPECT_EQ(sprite.GetState(), 1);
  }
  EXPECT_EQ(fake_texture->ref_count_, 0);
}

TEST(TextureRefcountTest, ActorMultiVertexReloadAndSelfSetDoNotLeakRefcount) {
  ScopedTextureManager texture_manager;

  const RageTextureID unadjusted_id("fake_amv.png");
  FakeTexture* fake_texture = RegisterFakeTexture(unadjusted_id.filename_);
  EXPECT_NE(fake_texture->GetID(), unadjusted_id);

  {
    ActorMultiVertex amv;
    amv.LoadFromTexture(unadjusted_id);
    EXPECT_EQ(amv.GetTexture(), fake_texture);
    EXPECT_EQ(fake_texture->ref_count_, 1);

    amv.LoadFromTexture(unadjusted_id);
    EXPECT_EQ(amv.GetTexture(), fake_texture);
    EXPECT_EQ(fake_texture->ref_count_, 1);

    amv.SetTexture(TEXTUREMAN->CopyTexture(fake_texture));
    EXPECT_EQ(amv.GetTexture(), fake_texture);
    EXPECT_EQ(fake_texture->ref_count_, 1);
  }
  EXPECT_EQ(fake_texture->ref_count_, 0);
}

}  // namespace
