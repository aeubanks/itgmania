#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "LuaManager.h"
#include "RageFile.h"
#include "RageFileManager.h"
#include "ThemeManager.h"

namespace {

constexpr const char* kProbeFile = "theme_manager_run_lua_scripts.probe";
constexpr const char* kGlobalProbePath =
    "/Scripts/theme_manager_run_lua_scripts.probe";
constexpr const char* kFallbackThemeProbePath =
    "/Themes/_fallback/Scripts/theme_manager_run_lua_scripts.probe";
constexpr const char* kChildThemeName = "unit_test_child_theme";
constexpr const char* kChildThemeDir = "/Themes/unit_test_child_theme/";
constexpr const char* kChildThemeProbePath =
    "/Themes/unit_test_child_theme/Scripts/"
    "theme_manager_run_lua_scripts.probe";

void WriteFile(const std::string& path, const std::string& contents) {
  RageFile file;
  ASSERT_TRUE(file.Open(path, RageFile::WRITE)) << "Failed to open " << path;
  ASSERT_EQ(file.Write(contents), static_cast<int>(contents.size()));
  file.Close();
}

std::vector<std::string> ReadLuaStringList(const char* global_name) {
  Lua* L = LUA->Get();
  lua_getglobal(L, global_name);
  std::vector<std::string> out;
  if (lua_istable(L, -1)) {
    const size_t len = lua_objlen(L, -1);
    out.reserve(len);
    for (size_t i = 1; i <= len; ++i) {
      lua_rawgeti(L, -1, static_cast<int>(i));
      if (lua_isstring(L, -1)) {
        out.emplace_back(lua_tostring(L, -1));
      }
      lua_pop(L, 1);
    }
  }
  lua_pop(L, 1);
  LUA->Release(L);
  return out;
}

class ThemeManagerRunLuaScriptsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    Cleanup();

    WriteFile(
        kGlobalProbePath,
        "__tm_test_global_runs = __tm_test_global_runs or {}\n"
        "table.insert(__tm_test_global_runs, THEME:GetCurThemeName())\n");
    WriteFile(
        kFallbackThemeProbePath,
        "__tm_test_theme_runs = __tm_test_theme_runs or {}\n"
        "table.insert(__tm_test_theme_runs, 'fallback:' .. "
        "THEME:GetCurThemeName())\n");
    WriteFile(
        std::string(kChildThemeDir) + "metrics.ini",
        "[Global]\nFallbackTheme=_fallback\n");
    WriteFile(
        kChildThemeProbePath,
        "__tm_test_theme_runs = __tm_test_theme_runs or {}\n"
        "table.insert(__tm_test_theme_runs, 'child:' .. "
        "THEME:GetCurThemeName())\n");

    FILEMAN->FlushDirCache("/Scripts/");
    FILEMAN->FlushDirCache("/Themes/");
    FILEMAN->FlushDirCache("/Themes/_fallback/Scripts/");
    FILEMAN->FlushDirCache(kChildThemeDir);

    THEME->SwitchThemeAndLanguage(kChildThemeName, "en", false);
    ASSERT_EQ(THEME->GetCurThemeName(), kChildThemeName);
  }

  void TearDown() override {
    Cleanup();
    THEME->LoadFallbackTheme();
  }

 private:
  static void Cleanup() {
    LUA->UnsetGlobal("__tm_test_global_runs");
    LUA->UnsetGlobal("__tm_test_theme_runs");

    FILEMAN->Remove(kGlobalProbePath);
    FILEMAN->Remove(kFallbackThemeProbePath);
    FILEMAN->FlushDirCache(kChildThemeDir);
    FILEMAN->DeleteRecursive(kChildThemeDir);
    FILEMAN->FlushDirCache("/Scripts/");
    FILEMAN->FlushDirCache("/Themes/");
    FILEMAN->FlushDirCache("/Themes/_fallback/Scripts/");
  }
};

TEST_F(
    ThemeManagerRunLuaScriptsTest, GlobalScriptsRunOnceWithoutThemeMutation) {
  THEME->RunLuaScripts(kProbeFile, false);

  EXPECT_EQ(THEME->GetCurThemeName(), kChildThemeName);
  const std::vector<std::string> runs =
      ReadLuaStringList("__tm_test_global_runs");
  EXPECT_EQ(runs, (std::vector<std::string>{kChildThemeName}));
}

TEST_F(ThemeManagerRunLuaScriptsTest, ThemeScriptsRunFallbackToChildOrder) {
  THEME->RunLuaScripts(kProbeFile, true);

  EXPECT_EQ(THEME->GetCurThemeName(), kChildThemeName);
  const std::vector<std::string> runs =
      ReadLuaStringList("__tm_test_theme_runs");
  EXPECT_EQ(
      runs, (std::vector<std::string>{
                "fallback:_fallback",
                std::string("child:") + kChildThemeName,
            }));
}

}  // namespace
