#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "Font.h"
#include "FontManager.h"
#include "MessageManager.h"
#include "RageDisplay.h"
#include "RageDisplay_Null.h"
#include "RageFile.h"
#include "RageFileManager.h"
#include "RageLog.h"
#include "RageTexture.h"
#include "RageTextureID.h"
#include "RageTextureManager.h"
#include "RageUtil.h"
#include "ThemeManager.h"

namespace {

constexpr const char* kTestDir = "/unit_test_font/";

void RemoveTestDir() {
  FILEMAN->FlushDirCache(kTestDir);
  FILEMAN->DeleteRecursive(kTestDir);
}

void WriteFile(const std::string& path, const std::string& contents) {
  RageFile file;
  ASSERT_TRUE(file.Open(path, RageFile::WRITE));
  ASSERT_EQ(file.Write(contents), static_cast<int>(contents.size()));
  file.Close();
  FILEMAN->FlushDirCache(kTestDir);
}

void CopyFile(const std::string& src_path, const std::string& dst_path) {
  RageFile in;
  ASSERT_TRUE(in.Open(src_path, RageFile::READ));
  std::string data;
  ASSERT_NE(in.Read(data), -1);
  in.Close();
  WriteFile(dst_path, data);
}

class ScopedFontSubsystems {
 public:
  ScopedFontSubsystems() {
    DISPLAY = new RageDisplay_Null;
    TEXTUREMAN = new RageTextureManager;
    FONT = new FontManager;
  }

  ~ScopedFontSubsystems() {
    RageUtil::SafeDelete(FONT);
    RageUtil::SafeDelete(TEXTUREMAN);
    LOG->UnmapLog("renderer");
    RageUtil::SafeDelete(DISPLAY);
  }

  ScopedFontSubsystems(const ScopedFontSubsystems&) = delete;
  ScopedFontSubsystems& operator=(const ScopedFontSubsystems&) = delete;
};

class ScriptErrorCapture : public MessageSubscriber {
 public:
  ScriptErrorCapture() { SubscribeToMessage("ScriptError"); }
  ~ScriptErrorCapture() override { UnsubscribeAll(); }

  void HandleMessage(const Message& msg) override {
    std::string message;
    if (msg.GetParam("message", message)) {
      errors_.push_back(message);
    }
  }

  bool HasErrorContaining(const std::string& needle) const {
    for (const std::string& err : errors_) {
      if (err.find(needle) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  const std::vector<std::string>& errors() const { return errors_; }

 private:
  std::vector<std::string> errors_;
};

class FontTest : public ::testing::Test {
 protected:
  void SetUp() override { RemoveTestDir(); }
  void TearDown() override { RemoveTestDir(); }

 private:
  ScopedFontSubsystems subsystems_;
};

}  // namespace

TEST_F(FontTest, UnloadReleasesSharedSubfontAndExpiresWeakCache) {
  const std::string path1 = THEME->GetPathF("Common", "Normal");
  const std::string path2 = THEME->GetPathF("Common", "Bold");
  ASSERT_NE(path1, path2);

  Font* f1 = FONT->LoadFont(path1);
  Font* f2 = FONT->LoadFont(path2);

  const glyph* shared_default = &f1->GetGlyph(FONT_DEFAULT_GLYPH);
  RageTexture* shared_texture =
      shared_default->font_page_textures_.texture_main_;
  ASSERT_NE(shared_texture, nullptr);
  const RageTextureID shared_id = shared_texture->GetID();

  EXPECT_EQ(&f2->GetGlyph(FONT_DEFAULT_GLYPH), shared_default);
  EXPECT_EQ(shared_texture->ref_count_, 1);
  EXPECT_TRUE(TEXTUREMAN->IsTextureRegistered(shared_id));
  EXPECT_NE(&f1->GetGlyph(L'A'), &f2->GetGlyph(L'A'));

  // Unloading f1 keeps f2's shared glyphs and textures alive.
  FONT->UnloadFont(f1);
  EXPECT_EQ(&f2->GetGlyph(FONT_DEFAULT_GLYPH), shared_default);
  EXPECT_EQ(shared_texture->ref_count_, 1);
  EXPECT_TRUE(TEXTUREMAN->IsTextureRegistered(shared_id));

  // Unloading the last referencing font releases the shared subfont so
  // delayed texture garbage collection unregisters the shared texture.
  FONT->UnloadFont(f2);
  TEXTUREMAN->DoDelayedDelete();
  EXPECT_FALSE(TEXTUREMAN->IsTextureRegistered(shared_id));

  // Reloading after weak_ptr expiration succeeds.
  Font* reloaded = FONT->LoadFont(path1);
  const glyph& reloaded_default = reloaded->GetGlyph(FONT_DEFAULT_GLYPH);
  ASSERT_NE(reloaded_default.font_page_textures_.texture_main_, nullptr);
  EXPECT_EQ(reloaded_default.font_page_textures_.texture_main_->ref_count_, 1);
  EXPECT_TRUE(TEXTUREMAN->IsTextureRegistered(shared_id));

  FONT->UnloadFont(reloaded);
}

TEST_F(FontTest, PerFontOverridesAndCapitalsOnlyDoNotMutateSharedSubfont) {
  const std::string caps_ini = std::string(kTestDir) + "caps_override.ini";
  const std::string caps_png = std::string(kTestDir) + "caps_override 2x1.png";
  const std::string plain_ini = std::string(kTestDir) + "plain_consumer.ini";

  CopyFile("/Themes/_fallback/Fonts/Common default 2x1.png", caps_png);
  WriteFile(
      caps_ini,
      "[common]\n"
      "CapitalsOnly=1\n"
      "[main]\n"
      "import=_open sans semibold 24px\n"
      "Line 0=AB\n");
  WriteFile(
      plain_ini,
      "[main]\n"
      "import=_open sans semibold 24px\n");

  Font* f_caps = FONT->LoadFont(caps_ini);
  Font* f_plain = FONT->LoadFont(plain_ini);

  // Unmodified imported glyphs are shared between both top-level fonts.
  EXPECT_EQ(&f_caps->GetGlyph(L'C'), &f_plain->GetGlyph(L'C'));
  EXPECT_EQ(
      &f_caps->GetGlyph(FONT_DEFAULT_GLYPH),
      &f_plain->GetGlyph(FONT_DEFAULT_GLYPH));

  // CapitalsOnly=1 remaps lowercase to uppercase on f_caps only.
  EXPECT_EQ(&f_caps->GetGlyph(L'a'), &f_caps->GetGlyph(L'A'));
  EXPECT_EQ(&f_caps->GetGlyph(L'c'), &f_caps->GetGlyph(L'C'));

  // Per-font overrides and CapitalsOnly=1 on f_caps do not leak to f_plain.
  EXPECT_NE(&f_caps->GetGlyph(L'A'), &f_plain->GetGlyph(L'A'));
  EXPECT_NE(&f_caps->GetGlyph(L'B'), &f_plain->GetGlyph(L'B'));
  EXPECT_NE(&f_plain->GetGlyph(L'a'), &f_plain->GetGlyph(L'A'));
  EXPECT_NE(&f_plain->GetGlyph(L'c'), &f_plain->GetGlyph(L'C'));

  FONT->UnloadFont(f_caps);
  FONT->UnloadFont(f_plain);
}

TEST_F(FontTest, RecursiveImportDetectedWhenAlreadyCached) {
  ScriptErrorCapture capture;

  // Load a top-level font first so "Common default" is live in the import
  // cache.
  Font* primer = FONT->LoadFont(THEME->GetPathF("Common", "Normal"));
  EXPECT_TRUE(capture.errors().empty());

  // Loading "Common default" directly as a top-level font puts it on LoadStack
  // and immediately attempts to import "Common default" again.
  const std::string common_default_path = THEME->GetPathF("", "Common default");
  Font* direct_default = FONT->LoadFont(common_default_path);

  EXPECT_TRUE(capture.HasErrorContaining("Font import recursion detected"));

  FONT->UnloadFont(direct_default);
  FONT->UnloadFont(primer);
}
