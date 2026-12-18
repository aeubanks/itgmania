#include <gtest/gtest.h>

#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "RageFileManager.h"
#include "RageTextureID.h"
#include "RageTextureManager.h"
#include "StdString.h"

namespace {

struct ScopedTextureManager {
  RageTextureManager mgr;
  RageTextureManager* prev;
  ScopedTextureManager() : prev(TEXTUREMAN) { TEXTUREMAN = &mgr; }
  ~ScopedTextureManager() { TEXTUREMAN = prev; }
};

}  // namespace

TEST(CaseInsensitiveStringTest, EqualsAndCompareNoCase) {
  EXPECT_TRUE(EqualsNoCase("", ""));
  EXPECT_TRUE(EqualsNoCase("/Songs/Pack/Banner.PNG", "/songs/pack/banner.png"));
  EXPECT_FALSE(EqualsNoCase("abc", "abcd"));
  EXPECT_FALSE(EqualsNoCase("abc", "abd"));

  EXPECT_EQ(CompareNoCase("Banner.PNG", "banner.png"), 0);
  EXPECT_LT(CompareNoCase("abc", "abd"), 0);
  EXPECT_GT(CompareNoCase("abd", "abc"), 0);
  EXPECT_LT(CompareNoCase("abc", "ABCD"), 0);
  EXPECT_GT(CompareNoCase("ABCD", "abc"), 0);

  // Characters in the ASCII gap between 'Z' (90) and 'a' (97), e.g. '_' (95),
  // sort consistently before both uppercase and lowercase letters once folded.
  EXPECT_LT(CompareNoCase("_", "A"), 0);
  EXPECT_LT(CompareNoCase("_", "a"), 0);
  EXPECT_LT(CompareNoCase("_", "Z"), 0);

  // Embedded NULs are compared length-safely.
  const std::string nul_a("a\0b", 3);
  const std::string nul_A("A\0B", 3);
  const std::string nul_c("a\0c", 3);
  EXPECT_TRUE(EqualsNoCase(nul_a, nul_A));
  EXPECT_FALSE(EqualsNoCase(nul_a, nul_c));
  EXPECT_EQ(CompareNoCase(nul_a, nul_A), 0);
  EXPECT_LT(CompareNoCase(nul_a, nul_c), 0);

  // Non-ASCII UTF-8 bytes are untouched and sort after ASCII.
  const std::string utf8_upper = "/Songs/A\xC3\x89.png";
  const std::string utf8_lower = "/songs/a\xC3\x89.png";
  EXPECT_TRUE(EqualsNoCase(utf8_upper, utf8_lower));
  EXPECT_EQ(CompareNoCase(utf8_upper, utf8_lower), 0);
  EXPECT_LT(CompareNoCase("z", "\xC3\x89"), 0);

  // ssicmp matches unsigned-byte ASCII case-insensitive ordering.
  EXPECT_EQ(ssicmp("Banner.PNG", "banner.png"), 0);
  EXPECT_LT(ssicmp("_", "A"), 0);
  EXPECT_LT(ssicmp("z", "\xC3\x89"), 0);
  EXPECT_GT(ssicmp("\xC3\x89", "z"), 0);
}

TEST(CaseInsensitiveStringTest, StrictWeakOrdering) {
  const std::vector<std::string> keys = {
      "",  "_",  "A",  "a",         "B",         "b",       "Z",
      "z", "ab", "AB", "a\xC3\x89", "A\xC3\x89", "\xC3\x89"};
  StdStringLessNoCase less;
  StdStringEqualNoCase eq;
  for (const auto& x : keys) {
    EXPECT_FALSE(less(x, x));  // irreflexivity
    for (const auto& y : keys) {
      if (less(x, y)) {
        EXPECT_FALSE(less(y, x));  // asymmetry
      }
      EXPECT_EQ(eq(x, y), !less(x, y) && !less(y, x));
      for (const auto& z : keys) {
        if (less(x, y) && less(y, z)) {
          EXPECT_TRUE(less(x, z));  // transitivity
        }
      }
    }
  }
}

TEST(CaseInsensitiveStringTest, OrderedMapPreservesOriginalKeyCase) {
  std::map<std::string, int, StdStringLessNoCase> m;
  m["/Songs/Pack/Banner.PNG"] = 42;

  auto it = m.find("/songs/pack/banner.png");
  ASSERT_NE(it, m.end());
  EXPECT_EQ(it->first, "/Songs/Pack/Banner.PNG");
  EXPECT_EQ(it->second, 42);

  // Transparent lookup with std::string_view avoids allocating a std::string.
  const std::string_view sv = "/SONGS/PACK/BANNER.PNG";
  auto sv_it = m.find(sv);
  ASSERT_NE(sv_it, m.end());
  EXPECT_EQ(sv_it->first, "/Songs/Pack/Banner.PNG");
  EXPECT_EQ(sv_it->second, 42);

  m["/SONGS/PACK/BANNER.png"] = 99;
  EXPECT_EQ(m.size(), 1u);
  EXPECT_EQ(m.begin()->first, "/Songs/Pack/Banner.PNG");
  EXPECT_EQ(m.begin()->second, 99);
}

TEST(CaseInsensitiveStringTest, UnorderedMapAndSetHashConsistency) {
  StdStringHashNoCase hasher;
  EXPECT_EQ(hasher("/Songs/Pack/Banner.PNG"), hasher("/songs/pack/banner.png"));
  EXPECT_EQ(hasher("/Songs/\xC3\x89/A.png"), hasher("/songs/\xC3\x89/a.png"));

  const std::string nul_a("a\0b", 3);
  const std::string nul_A("A\0B", 3);
  EXPECT_EQ(hasher(nul_a), hasher(nul_A));

  std::unordered_map<
      std::string, int, StdStringHashNoCase, StdStringEqualNoCase>
      umap;
  umap["/Songs/Pack/Banner.PNG"] = 7;

  auto it = umap.find("/songs/pack/banner.png");
  ASSERT_NE(it, umap.end());
  EXPECT_EQ(it->first, "/Songs/Pack/Banner.PNG");
  EXPECT_EQ(it->second, 7);

  std::unordered_set<std::string, StdStringHashNoCase, StdStringEqualNoCase>
      uset;
  EXPECT_TRUE(uset.insert("/Cache/Banner/Songs_Pack_Banner.PNG").second);
  EXPECT_FALSE(uset.insert("/cache/banner/songs_pack_banner.png").second);
  EXPECT_EQ(uset.size(), 1u);
}

TEST(CaseInsensitiveTextureIDTest, EqualityAndOrdering) {
  ScopedTextureManager scoped;

  RageTextureID upper("/Songs/Pack/Banner.PNG");
  RageTextureID lower("/songs/pack/banner.png");

  EXPECT_EQ(upper, lower);
  EXPECT_FALSE(upper != lower);
  EXPECT_FALSE(upper < lower);
  EXPECT_FALSE(lower < upper);
  EXPECT_FALSE(upper > lower);
  EXPECT_LE(upper, lower);
  EXPECT_GE(upper, lower);

  // Case-insensitive filename ordering ("a" < "B").
  RageTextureID id_a("/a.png");
  RageTextureID id_B("/B.png");
  EXPECT_LT(id_a, id_B);
  EXPECT_GT(id_B, id_a);

  // Policy is ignored for equality and ordering.
  lower.policy_ = RageTextureID::TEX_VOLATILE;
  EXPECT_EQ(upper, lower);
  EXPECT_FALSE(upper < lower);
  EXPECT_FALSE(lower < upper);

  // Tie-breaking on non-filename fields when filenames differ only in case.
  RageTextureID smaller_max = upper;
  smaller_max.max_size_ = 512;
  RageTextureID larger_max = lower;
  larger_max.max_size_ = 1024;
  EXPECT_NE(smaller_max, larger_max);
  EXPECT_LT(smaller_max, larger_max);
  EXPECT_GT(larger_max, smaller_max);

  // Works as std::map key without duplicating differing-case filenames.
  std::map<RageTextureID, int> tex_map;
  tex_map[upper] = 1;
  auto it = tex_map.find(lower);
  ASSERT_NE(it, tex_map.end());
  EXPECT_EQ(it->first.filename_, "/Songs/Pack/Banner.PNG");
  EXPECT_EQ(it->second, 1);
}

TEST(CaseInsensitiveFileManagerTest, ProtectPathIsCaseInsensitive) {
  FILEMAN->ProtectPath("/UnitTest_Protected/SubDir/File.SM");
  EXPECT_TRUE(FILEMAN->IsPathProtected("/unittest_protected/subdir/file.sm"));
  EXPECT_TRUE(FILEMAN->IsPathProtected("/UNITTEST_PROTECTED/SUBDIR/FILE.SM"));
  EXPECT_FALSE(FILEMAN->IsPathProtected("/unittest_protected/other.sm"));
}
