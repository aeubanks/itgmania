#include <gtest/gtest.h>

#include <string>
#include <utility>

#include "Course.h"
#include "CryptManager.h"
#include "Difficulty.h"
#include "GameConstantsAndTypes.h"
#include "Grade.h"
#include "HighScore.h"
#include "LuaManager.h"
#include "Profile.h"
#include "ProfileManager.h"
#include "RageUtil.h"
#include "Song.h"
#include "Steps.h"
#include "Trail.h"

namespace {

HighScore MakeScore(Grade grade, unsigned int score, float dp) {
  HighScore hs;
  hs.SetName("TEST");
  hs.SetGrade(grade);
  hs.SetScore(score);
  hs.SetPercentDP(dp);
  return hs;
}

class ProfileHighScoreLookupTest : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    CRYPTMAN = new CryptManager;
    PROFILEMAN = new ProfileManager;
  }

  static void TearDownTestSuite() {
    RageUtil::SafeDelete(PROFILEMAN);
    RageUtil::SafeDelete(CRYPTMAN);
  }

  void SetUp() override {
    song_.SetSongDir("/Songs/TestPack/TestSong/");
    steps_hard_.steps_type_ = StepsType_dance_single;
    steps_hard_.SetDifficulty(Difficulty_Hard);
    steps_challenge_.steps_type_ = StepsType_dance_single;
    steps_challenge_.SetDifficulty(Difficulty_Challenge);

    course_.path_ = "/Courses/TestPack/TestCourse.crs";
    course_.is_autogen_ = false;
    trail_medium_.steps_type_ = StepsType_dance_single;
    trail_medium_.course_difficulty_ = Difficulty_Medium;
    trail_hard_.steps_type_ = StepsType_dance_single;
    trail_hard_.course_difficulty_ = Difficulty_Hard;
  }

  template <typename Item, typename Chart>
  std::pair<int, int> QueryLuaHighScoreLists(
      Profile& profile, Item& item, Chart& chart) {
    static const std::string kScript =
        "local profile, item, chart = ...\n"
        "local hsl = profile:GetHighScoreList(item, chart)\n"
        "local if_exists = profile:GetHighScoreListIfExists(item, chart)\n"
        "return #hsl:GetHighScores(), "
        "if_exists ~= nil and #if_exists:GetHighScores() or -1\n";

    Lua* L = LUA->Get();
    profile.PushSelf(L);
    item.PushSelf(L);
    chart.PushSelf(L);

    std::string error;
    const bool ok =
        LuaHelpers::RunScript(L, kScript, "test_profile", error, 3, 2, false);
    EXPECT_TRUE(ok) << error;

    const int list_count = static_cast<int>(lua_tointeger(L, -2));
    const int if_exists_count = static_cast<int>(lua_tointeger(L, -1));
    lua_pop(L, 2);
    LUA->Release(L);
    return {list_count, if_exists_count};
  }

  Profile profile_;
  Song song_;
  Steps steps_hard_{&song_};
  Steps steps_challenge_{&song_};
  Course course_;
  Trail trail_medium_;
  Trail trail_hard_;
};

TEST_F(ProfileHighScoreLookupTest, MissingLookupsDoNotInsertEntries) {
  const Profile& const_profile = profile_;

  const HighScoreList& steps_hsl =
      profile_.GetStepsHighScoreList(&song_, &steps_hard_);
  EXPECT_EQ(steps_hsl.high_grade_, Grade_NoData);
  EXPECT_EQ(steps_hsl.GetNumTimesPlayed(), 0);
  EXPECT_TRUE(steps_hsl.high_scores_.empty());
  EXPECT_EQ(profile_.FindStepsHighScoreList(&song_, &steps_hard_), nullptr);
  EXPECT_EQ(
      const_profile.FindStepsHighScoreList(&song_, &steps_hard_), nullptr);
  EXPECT_FALSE(profile_.HasPassedSteps(&song_, &steps_hard_));
  EXPECT_TRUE(profile_.song_high_scores_.empty());

  const HighScoreList& course_hsl =
      profile_.GetCourseHighScoreList(&course_, &trail_medium_);
  EXPECT_EQ(course_hsl.high_grade_, Grade_NoData);
  EXPECT_EQ(course_hsl.GetNumTimesPlayed(), 0);
  EXPECT_TRUE(course_hsl.high_scores_.empty());
  EXPECT_EQ(
      profile_.FindCourseHighScoreList(&course_, &trail_medium_), nullptr);
  EXPECT_EQ(
      const_profile.FindCourseHighScoreList(&course_, &trail_medium_), nullptr);
  EXPECT_TRUE(profile_.course_high_scores_.empty());
}

TEST_F(
    ProfileHighScoreLookupTest,
    MutationsInsertWhileUnplayedSiblingLookupsStayAbsent) {
  int steps_index = -1;
  profile_.AddStepsHighScore(
      &song_, &steps_hard_, MakeScore(Grade_Tier01, 95000, 0.95f), steps_index);
  profile_.IncrementStepsPlayCount(&song_, &steps_hard_);

  ASSERT_EQ(steps_index, 0);
  ASSERT_EQ(profile_.song_high_scores_.size(), 1u);
  const auto& song_scores = profile_.song_high_scores_.begin()->second;
  ASSERT_EQ(song_scores.steps_high_scores_.size(), 1u);

  const HighScoreList& steps_hsl =
      profile_.GetStepsHighScoreList(&song_, &steps_hard_);
  ASSERT_EQ(steps_hsl.high_scores_.size(), 1u);
  EXPECT_EQ(steps_hsl.high_scores_[0].GetScore(), 95000u);
  EXPECT_EQ(steps_hsl.GetNumTimesPlayed(), 1);
  EXPECT_TRUE(profile_.HasPassedSteps(&song_, &steps_hard_));
  EXPECT_EQ(profile_.FindStepsHighScoreList(&song_, &steps_hard_), &steps_hsl);

  EXPECT_EQ(
      profile_.GetStepsHighScoreList(&song_, &steps_challenge_).high_grade_,
      Grade_NoData);
  EXPECT_EQ(
      profile_.FindStepsHighScoreList(&song_, &steps_challenge_), nullptr);
  EXPECT_FALSE(profile_.HasPassedSteps(&song_, &steps_challenge_));
  EXPECT_EQ(song_scores.steps_high_scores_.size(), 1u);

  int course_index = -1;
  profile_.AddCourseHighScore(
      &course_, &trail_medium_, MakeScore(Grade_Tier02, 88000, 0.88f),
      course_index);
  profile_.IncrementCoursePlayCount(&course_, &trail_medium_);

  ASSERT_EQ(course_index, 0);
  ASSERT_EQ(profile_.course_high_scores_.size(), 1u);
  const auto& course_scores = profile_.course_high_scores_.begin()->second;
  ASSERT_EQ(course_scores.trail_high_scores_.size(), 1u);

  const HighScoreList& course_hsl =
      profile_.GetCourseHighScoreList(&course_, &trail_medium_);
  ASSERT_EQ(course_hsl.high_scores_.size(), 1u);
  EXPECT_EQ(course_hsl.high_scores_[0].GetScore(), 88000u);
  EXPECT_EQ(course_hsl.GetNumTimesPlayed(), 1);
  EXPECT_EQ(
      profile_.FindCourseHighScoreList(&course_, &trail_medium_), &course_hsl);

  EXPECT_EQ(
      profile_.GetCourseHighScoreList(&course_, &trail_hard_).high_grade_,
      Grade_NoData);
  EXPECT_EQ(profile_.FindCourseHighScoreList(&course_, &trail_hard_), nullptr);
  EXPECT_EQ(course_scores.trail_high_scores_.size(), 1u);
}

TEST_F(
    ProfileHighScoreLookupTest, LuaLookupsDoNotInsertAndReflectStoredScores) {
  EXPECT_EQ(
      QueryLuaHighScoreLists(profile_, song_, steps_hard_),
      std::make_pair(0, -1));
  EXPECT_TRUE(profile_.song_high_scores_.empty());

  EXPECT_EQ(
      QueryLuaHighScoreLists(profile_, course_, trail_medium_),
      std::make_pair(0, -1));
  EXPECT_TRUE(profile_.course_high_scores_.empty());

  int index = -1;
  profile_.AddStepsHighScore(
      &song_, &steps_hard_, MakeScore(Grade_Tier01, 99000, 0.99f), index);
  profile_.AddCourseHighScore(
      &course_, &trail_medium_, MakeScore(Grade_Tier02, 91000, 0.91f), index);

  EXPECT_EQ(
      QueryLuaHighScoreLists(profile_, song_, steps_hard_),
      std::make_pair(1, 1));
  EXPECT_EQ(
      QueryLuaHighScoreLists(profile_, song_, steps_challenge_),
      std::make_pair(0, -1));
  EXPECT_EQ(
      profile_.song_high_scores_.begin()->second.steps_high_scores_.size(), 1u);

  EXPECT_EQ(
      QueryLuaHighScoreLists(profile_, course_, trail_medium_),
      std::make_pair(1, 1));
  EXPECT_EQ(
      QueryLuaHighScoreLists(profile_, course_, trail_hard_),
      std::make_pair(0, -1));
  EXPECT_EQ(
      profile_.course_high_scores_.begin()->second.trail_high_scores_.size(),
      1u);
}

}  // namespace
