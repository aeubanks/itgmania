#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <string_view>

#include "CryptManager.h"
#include "DateTime.h"
#include "GameConstantsAndTypes.h"
#include "Grade.h"
#include "HighScore.h"
#include "LuaManager.h"
#include "Preference.h"
#include "Profile.h"
#include "ProfileManager.h"
#include "RadarValues.h"
#include "RageFile.h"
#include "RageFileManager.h"
#include "RageUtil.h"
#include "XmlStream.h"

namespace {

class ScopedCompressPref {
 public:
  explicit ScopedCompressPref(bool value)
      : pref_(Preference<bool>::GetPreferenceByName("ProfileDataCompress")),
        prev_(pref_->Get()) {
    pref_->Set(value);
  }
  ~ScopedCompressPref() { pref_->Set(prev_); }

 private:
  Preference<bool>* pref_;
  bool prev_;
};

DateTime MakeDateTime(int y, int m, int d, int h = 0, int mi = 0, int s = 0) {
  DateTime dt;
  dt.tm_year_ = y - 1900;
  dt.tm_mon_ = m - 1;
  dt.tm_mday_ = d;
  dt.tm_hour_ = h;
  dt.tm_min_ = mi;
  dt.tm_sec_ = s;
  return dt;
}

HighScore MakeSampleHighScore(bool routine) {
  HighScore hs;
  hs.SetName("AAA");
  hs.SetGrade(Grade_Tier02);
  hs.SetScore(987654);
  hs.SetPercentDP(0.985f);
  hs.SetAliveSeconds(123.5f);
  hs.SetMaxCombo(420);
  hs.SetStageAward(StageAward_FullComboW2);
  hs.SetPeakComboAward(PeakComboAward_1000);
  hs.SetModifiers("1.5x, Overhead & <Mirror> 'Test'");
  hs.SetDateTime(MakeDateTime(2025, 4, 17, 19, 28, 37));
  hs.SetPlayerGuid("player-guid-1234");
  hs.SetMachineGuid("machine-guid-5678");
  hs.SetProductID(7);
  hs.SetTapNoteScore(TNS_W1, 300);
  hs.SetTapNoteScore(TNS_W2, 50);
  hs.SetTapNoteScore(TNS_W3, 10);
  hs.SetTapNoteScore(TNS_Miss, 2);
  hs.SetHoldNoteScore(HNS_Held, 25);
  hs.SetHoldNoteScore(HNS_LetGo, 1);

  RadarValues rv;
  rv.Zero();
  rv[RadarCategory_Stream] = 0.75f;
  rv[RadarCategory_Voltage] = 0.5f;
  rv[RadarCategory_TapsAndHolds] = 362;
  rv[RadarCategory_Jumps] = 14;
  rv[RadarCategory_Holds] = 26;
  rv[RadarCategory_Mines] = 5;
  hs.SetRadarValues(rv);

  hs.SetLifeRemainingSeconds(12.25f);
  hs.SetDisqualified(true);

  if (routine) {
    hs.SetRoutine(true);
    hs.SetPlayerGrade(PLAYER_1, Grade_Tier01);
    hs.SetPlayerScore(PLAYER_1, 500000);
    hs.SetPlayerPercentDP(PLAYER_1, 0.99f);
    hs.SetPlayerMaxCombo(PLAYER_1, 210);
    hs.SetPlayerGuid(PLAYER_1, "routine-p1-guid");
    hs.SetPlayerTapNoteScore(PLAYER_1, TNS_W1, 180);
    hs.SetPlayerHoldNoteScore(PLAYER_1, HNS_Held, 12);

    hs.SetPlayerGrade(PLAYER_2, Grade_Tier03);
    hs.SetPlayerScore(PLAYER_2, 487654);
    hs.SetPlayerPercentDP(PLAYER_2, 0.97f);
    hs.SetPlayerMaxCombo(PLAYER_2, 190);
    hs.SetPlayerGuid(PLAYER_2, "routine-p2-guid");
    hs.SetPlayerTapNoteScore(PLAYER_2, TNS_W2, 40);
    hs.SetPlayerHoldNoteScore(PLAYER_2, HNS_LetGo, 2);
  }
  return hs;
}

template <typename T>
T LoadXmlId(std::string_view xml) {
  XmlReader reader(xml);
  EXPECT_TRUE(reader.NextRoot());
  T id;
  EXPECT_TRUE(id.LoadFromXml(reader));
  return id;
}

class ProfileStatsXmlTest : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    if (CRYPTMAN == nullptr) {
      CRYPTMAN = new CryptManager;
      owns_cryptman_ = true;
    }
    if (PROFILEMAN == nullptr) {
      PROFILEMAN = new ProfileManager;
      owns_profileman_ = true;
    }
  }

  static void TearDownTestSuite() {
    if (owns_profileman_) {
      RageUtil::SafeDelete(PROFILEMAN);
      owns_profileman_ = false;
    }
    if (owns_cryptman_) {
      RageUtil::SafeDelete(CRYPTMAN);
      owns_cryptman_ = false;
    }
  }

  void SetUp() override {
    dir_ = "/unit_test_profile_stats/";
    FILEMAN->FlushDirCache("");
    FILEMAN->DeleteRecursive(dir_);
    FILEMAN->CreateDir(dir_);
    FILEMAN->FlushDirCache("");
  }

  void TearDown() override {
    FILEMAN->FlushDirCache("");
    FILEMAN->DeleteRecursive(dir_);
    FILEMAN->FlushDirCache("");
  }

  void WriteFile(
      const std::string& content, const std::string& name = "Stats.xml") {
    RageFile f;
    ASSERT_TRUE(f.Open(dir_ + name, RageFile::WRITE));
    ASSERT_EQ(f.Write(content), static_cast<int>(content.size()));
    ASSERT_NE(f.Flush(), -1);
    f.Close();
    ASSERT_TRUE(FILEMAN->IsAFile(dir_ + name));
  }

  std::string dir_;

 private:
  static bool owns_cryptman_;
  static bool owns_profileman_;
};

bool ProfileStatsXmlTest::owns_cryptman_ = false;
bool ProfileStatsXmlTest::owns_profileman_ = false;

TEST(DateTimeAndGradeTest, DateTimeRoundTripAndEdgeCases) {
  DateTime def;
  EXPECT_EQ(def.GetString(), "1900-01-00");
  DateTime parsed;
  ASSERT_TRUE(parsed.FromString(def.GetString()));
  EXPECT_EQ(parsed, def);

  DateTime date_only = MakeDateTime(2024, 3, 5);
  EXPECT_EQ(date_only.GetString(), "2024-03-05");
  ASSERT_TRUE(parsed.FromString("2024-03-05"));
  EXPECT_EQ(parsed, date_only);
  ASSERT_TRUE(parsed.FromString("2024-3-5"));
  EXPECT_EQ(parsed, date_only);

  DateTime full = MakeDateTime(2025, 12, 31, 8, 9, 10);
  EXPECT_EQ(full.GetString(), "2025-12-31 08:09:10");
  ASSERT_TRUE(parsed.FromString("  2025-12-31  08:09:10 "));
  EXPECT_EQ(parsed, full);

  // Partial time preserves parsed date and keeps time zeroed.
  ASSERT_TRUE(parsed.FromString("2024-03-05 12:34"));
  EXPECT_EQ(parsed, date_only);

  EXPECT_FALSE(parsed.FromString(""));
  EXPECT_EQ(parsed, DateTime());
  EXPECT_FALSE(parsed.FromString("not-a-date"));
  EXPECT_EQ(parsed, DateTime());
  EXPECT_FALSE(parsed.FromString("2024-03"));
  EXPECT_EQ(parsed, DateTime());
}

TEST(DateTimeAndGradeTest, GradeRoundTripAndEdgeCases) {
  FOREACH_ENUM(Grade, g) {
    std::string s = GradeToString(g);
    EXPECT_EQ(StringToGrade(s), g) << "Failed round-trip for " << s;
  }
  EXPECT_EQ(GradeToString(Grade_NoData), "NoData");
  EXPECT_EQ(StringToGrade("NoData"), Grade_NoData);
  EXPECT_EQ(StringToGrade("nodata"), Grade_NoData);
  EXPECT_EQ(StringToGrade("NODATA"), Grade_NoData);
  EXPECT_EQ(StringToGrade("failed"), Grade_Failed);
  EXPECT_EQ(StringToGrade("FAILED"), Grade_Failed);
  EXPECT_EQ(StringToGrade("Tier1"), Grade_Tier01);
  EXPECT_EQ(StringToGrade("Tier20"), Grade_Tier20);

  // Invalid strings map to Grade_NoData.
  EXPECT_EQ(StringToGrade(""), Grade_NoData);
  EXPECT_EQ(StringToGrade("Tier00"), Grade_NoData);
  EXPECT_EQ(StringToGrade("Tier21"), Grade_NoData);
  EXPECT_EQ(StringToGrade("tier01"), Grade_NoData);
  EXPECT_EQ(StringToGrade("TierXX"), Grade_NoData);
  EXPECT_EQ(StringToGrade("Garbage"), Grade_NoData);
}

TEST_F(ProfileStatsXmlTest, FullRoundTripAllSectionsAndEditablePreservation) {
  Profile src;
  src.display_name_ = "SavedName";
  src.character_id_ = "saved_char";
  src.last_used_high_score_name_ = "SAV";
  src.weight_pounds_ = 165;
  src.voomax_ = 48.5f;
  src.birth_year_ = 1994;
  src.ignore_step_count_calories_ = true;
  src.is_male_ = false;

  src.guid_ = "0123456789abcdef";
  src.sort_order_ = SORT_TITLE;
  src.last_difficulty_ = Difficulty_Hard;
  src.last_course_difficulty_ = Difficulty_Medium;
  src.last_steps_type_ = StepsType_dance_single;
  src.last_song_.FromString("Songs/PackA/SongOne/");
  src.last_course_.FromPath("Courses/Default/TestCourse.crs");
  src.current_combo_ = 99;
  src.total_sessions_ = 12;
  src.total_session_seconds_ = 3600;
  src.total_gameplay_seconds_ = 2400;
  src.total_calories_burned_ = 512.75f;
  src.goal_type_ = GoalType_Time;
  src.goal_calories_ = 300;
  src.goal_seconds_ = 1800;
  src.last_played_machine_guid_ = "fedcba9876543210";
  src.last_played_date_ = MakeDateTime(2025, 6, 1, 14, 15, 16);
  src.total_dance_points_ = 123456;
  src.num_extra_stages_passed_ = 3;
  src.num_extra_stages_failed_ = 1;
  src.num_toasties_ = 4;
  src.total_taps_and_holds_ = 10000;
  src.total_jumps_ = 500;
  src.total_holds_ = 400;
  src.total_rolls_ = 50;
  src.total_mines_ = 20;
  src.total_hands_ = 15;
  src.total_lifts_ = 10;
  src.default_modifiers_["dance"] = "1.5x, overhead";
  src.unlocked_entry_ids_.insert("unlock_a");
  src.unlocked_entry_ids_.insert("unlock_b");
  src.num_songs_played_by_play_mode_[PLAY_MODE_REGULAR] = 42;
  StyleID single_style =
      LoadXmlId<StyleID>("<Style Game='dance' Style='single'/>");
  src.num_songs_played_by_style_[single_style] = 40;
  src.num_songs_played_by_difficulty_[Difficulty_Challenge] = 17;
  src.num_songs_played_by_meter_[11] = 9;
  src.num_total_songs_played_ = 42;
  src.num_stages_passed_by_play_mode_[PLAY_MODE_REGULAR] = 39;
  src.num_stages_passed_by_grade_[Grade_Tier02] = 15;

  // Populate UserTable with nested Lua values.
  {
    Lua* L = LUA->Get();
    lua_newtable(L);
    lua_pushstring(L, "hello & <world>");
    lua_setfield(L, -2, "Greeting");
    lua_newtable(L);
    lua_pushstring(L, "nested_val");
    lua_setfield(L, -2, "Inner");
    lua_setfield(L, -2, "Sub");
    src.user_table_.SetFromStack(L);
    LUA->Release(L);
  }

  // SongScores: regular chart (with RoutineData + fill-in marker) and Edit
  // chart.
  SongID song_id;
  song_id.FromString("Songs/PackA/SongOne/");
  StepsID hard_id =
      LoadXmlId<StepsID>("<Steps StepsType='dance-single' Difficulty='Hard'/>");
  StepsID edit_id = LoadXmlId<StepsID>(
      "<Steps StepsType='dance-single' Difficulty='Edit' Description='My Edit' "
      "Hash='305419896'/>");
  int idx = 0;
  HighScore routine_hs = MakeSampleHighScore(/*routine=*/true);
  HighScore fillin_hs = MakeSampleHighScore(/*routine=*/false);
  fillin_hs.SetName(RANKING_TO_FILL_IN_MARKER[PLAYER_1]);
  fillin_hs.SetPercentDP(0.90f);
  auto& hard_hsl =
      src.song_high_scores_[song_id].steps_high_scores_[hard_id].hsl_;
  hard_hsl.AddHighScore(routine_hs, idx, false);
  hard_hsl.AddHighScore(fillin_hs, idx, false);
  hard_hsl.IncrementPlayCount(MakeDateTime(2025, 6, 1));
  hard_hsl.IncrementPlayCount(MakeDateTime(2025, 6, 2));

  auto& edit_hsl =
      src.song_high_scores_[song_id].steps_high_scores_[edit_id].hsl_;
  edit_hsl.AddHighScore(MakeSampleHighScore(/*routine=*/false), idx, false);
  edit_hsl.IncrementPlayCount(MakeDateTime(2025, 5, 20));

  // Unplayed song must not be written.
  SongID unplayed_song;
  unplayed_song.FromString("Songs/PackA/NeverPlayed/");
  src.song_high_scores_[unplayed_song].steps_high_scores_[hard_id];

  // CourseScores.
  CourseID course_id;
  course_id.FromPath("Courses/Default/TestCourse.crs");
  TrailID trail_id = LoadXmlId<TrailID>(
      "<Trail StepsType='dance-single' CourseDifficulty='Medium'/>");
  auto& course_hsl =
      src.course_high_scores_[course_id].trail_high_scores_[trail_id].hsl_;
  course_hsl.AddHighScore(MakeSampleHighScore(/*routine=*/false), idx, false);
  course_hsl.IncrementPlayCount(MakeDateTime(2025, 6, 3));

  // CategoryScores.
  auto& cat_hsl =
      src.GetCategoryHighScoreList(StepsType_dance_single, RANKING_A);
  cat_hsl.AddHighScore(MakeSampleHighScore(/*routine=*/false), idx, false);
  cat_hsl.IncrementPlayCount(MakeDateTime(2025, 6, 4));

  // ScreenshotData.
  Screenshot ss;
  ss.file_name_ = "screen00001.png";
  ss.md5_ = "d41d8cd98f00b204e9800998ecf8427e";
  ss.high_score_ = MakeSampleHighScore(/*routine=*/false);
  src.AddScreenshot(ss);

  // CalorieData.
  src.map_day_to_calories_burned_[MakeDateTime(2025, 6, 1)].cals_ = 250.5f;
  src.map_day_to_calories_burned_[MakeDateTime(2025, 6, 2)].cals_ = 175.25f;

  ASSERT_TRUE(src.SaveStatsXmlToDir(dir_, /*sign_data=*/false));
  EXPECT_TRUE(FILEMAN->IsAFile(dir_ + "Stats.xml"));

  // Pre-set Editable fields on destination profile to verify Stats.xml ignores
  // the write-only editable tags.
  Profile dst;
  dst.display_name_ = "FromEditableIni";
  dst.character_id_ = "editable_char";
  dst.last_used_high_score_name_ = "EDI";
  dst.weight_pounds_ = 140;
  dst.voomax_ = 55.0f;
  dst.birth_year_ = 1990;
  dst.ignore_step_count_calories_ = false;
  dst.is_male_ = true;

  ASSERT_EQ(
      dst.LoadStatsFromDir(dir_, /*require_signature=*/false),
      ProfileLoadResult_Success);

  // Editable preserved.
  EXPECT_EQ(dst.display_name_, "FromEditableIni");
  EXPECT_EQ(dst.character_id_, "editable_char");
  EXPECT_EQ(dst.last_used_high_score_name_, "EDI");
  EXPECT_EQ(dst.weight_pounds_, 140);
  EXPECT_FLOAT_EQ(dst.voomax_, 55.0f);
  EXPECT_EQ(dst.birth_year_, 1990);
  EXPECT_FALSE(dst.ignore_step_count_calories_);
  EXPECT_TRUE(dst.is_male_);

  // GeneralData.
  EXPECT_EQ(dst.guid_, src.guid_);
  EXPECT_EQ(dst.sort_order_, src.sort_order_);
  EXPECT_EQ(dst.last_difficulty_, src.last_difficulty_);
  EXPECT_EQ(dst.last_course_difficulty_, src.last_course_difficulty_);
  EXPECT_EQ(dst.last_steps_type_, src.last_steps_type_);
  EXPECT_EQ(dst.last_song_, src.last_song_);
  EXPECT_EQ(dst.last_course_.GetPath(), src.last_course_.GetPath());
  EXPECT_EQ(dst.current_combo_, src.current_combo_);
  EXPECT_EQ(dst.total_sessions_, src.total_sessions_);
  EXPECT_EQ(dst.total_session_seconds_, src.total_session_seconds_);
  EXPECT_EQ(dst.total_gameplay_seconds_, src.total_gameplay_seconds_);
  EXPECT_FLOAT_EQ(dst.total_calories_burned_, src.total_calories_burned_);
  EXPECT_EQ(dst.goal_type_, src.goal_type_);
  EXPECT_EQ(dst.goal_calories_, src.goal_calories_);
  EXPECT_EQ(dst.goal_seconds_, src.goal_seconds_);
  EXPECT_EQ(dst.last_played_machine_guid_, src.last_played_machine_guid_);
  EXPECT_EQ(dst.last_played_date_, src.last_played_date_);
  EXPECT_EQ(dst.total_dance_points_, src.total_dance_points_);
  EXPECT_EQ(dst.num_extra_stages_passed_, src.num_extra_stages_passed_);
  EXPECT_EQ(dst.num_extra_stages_failed_, src.num_extra_stages_failed_);
  EXPECT_EQ(dst.num_toasties_, src.num_toasties_);
  EXPECT_EQ(dst.total_taps_and_holds_, src.total_taps_and_holds_);
  EXPECT_EQ(dst.total_jumps_, src.total_jumps_);
  EXPECT_EQ(dst.total_holds_, src.total_holds_);
  EXPECT_EQ(dst.total_rolls_, src.total_rolls_);
  EXPECT_EQ(dst.total_mines_, src.total_mines_);
  EXPECT_EQ(dst.total_hands_, src.total_hands_);
  EXPECT_EQ(dst.total_lifts_, src.total_lifts_);
  EXPECT_EQ(dst.default_modifiers_, src.default_modifiers_);
  EXPECT_EQ(dst.unlocked_entry_ids_, src.unlocked_entry_ids_);
  EXPECT_EQ(dst.num_songs_played_by_play_mode_[PLAY_MODE_REGULAR], 42);
  EXPECT_EQ(dst.num_songs_played_by_style_.at(single_style), 40);
  EXPECT_EQ(dst.num_songs_played_by_difficulty_[Difficulty_Challenge], 17);
  EXPECT_EQ(dst.num_songs_played_by_meter_[11], 9);
  EXPECT_EQ(dst.num_total_songs_played_, 42);
  EXPECT_EQ(dst.num_stages_passed_by_play_mode_[PLAY_MODE_REGULAR], 39);
  EXPECT_EQ(dst.num_stages_passed_by_grade_[Grade_Tier02], 15);

  // UserTable.
  ASSERT_TRUE(dst.user_table_.IsSet());
  {
    Lua* L = LUA->Get();
    dst.user_table_.PushSelf(L);
    ASSERT_TRUE(lua_istable(L, -1));
    lua_getfield(L, -1, "Greeting");
    EXPECT_STREQ(lua_tostring(L, -1), "hello & <world>");
    lua_pop(L, 1);
    lua_getfield(L, -1, "Sub");
    ASSERT_TRUE(lua_istable(L, -1));
    lua_getfield(L, -1, "Inner");
    EXPECT_STREQ(lua_tostring(L, -1), "nested_val");
    lua_pop(L, 3);
    LUA->Release(L);
  }

  // SongScores.
  ASSERT_EQ(dst.song_high_scores_.size(), 1u);
  const auto& loaded_song = dst.song_high_scores_.at(song_id);
  ASSERT_EQ(loaded_song.steps_high_scores_.size(), 2u);
  const auto& loaded_hard = loaded_song.steps_high_scores_.at(hard_id).hsl_;
  EXPECT_EQ(loaded_hard.GetNumTimesPlayed(), 2);
  EXPECT_EQ(loaded_hard.GetLastPlayed(), MakeDateTime(2025, 6, 2));
  EXPECT_EQ(loaded_hard.high_grade_, Grade_Tier02);
  ASSERT_EQ(loaded_hard.high_scores_.size(), 2u);
  EXPECT_EQ(loaded_hard.high_scores_[0], routine_hs);
  EXPECT_TRUE(loaded_hard.high_scores_[0].IsRoutine());
  EXPECT_EQ(
      loaded_hard.high_scores_[0].GetPlayerGuid(PLAYER_1), "routine-p1-guid");
  EXPECT_EQ(
      loaded_hard.high_scores_[0].GetPlayerGuid(PLAYER_2), "routine-p2-guid");
  // Fill-in marker was written as empty string.
  EXPECT_EQ(loaded_hard.high_scores_[1].GetName(), "");
  EXPECT_FALSE(loaded_hard.high_scores_[1].IsRoutine());

  const auto& loaded_edit = loaded_song.steps_high_scores_.at(edit_id).hsl_;
  EXPECT_EQ(loaded_edit.GetNumTimesPlayed(), 1);
  ASSERT_EQ(loaded_edit.high_scores_.size(), 1u);

  // CourseScores.
  ASSERT_EQ(dst.course_high_scores_.size(), 1u);
  const auto& loaded_course = dst.course_high_scores_.at(course_id)
                                  .trail_high_scores_.at(trail_id)
                                  .hsl_;
  EXPECT_EQ(loaded_course.GetNumTimesPlayed(), 1);
  ASSERT_EQ(loaded_course.high_scores_.size(), 1u);
  EXPECT_EQ(loaded_course.high_scores_[0], MakeSampleHighScore(false));

  // CategoryScores.
  const auto& loaded_cat =
      dst.GetCategoryHighScoreList(StepsType_dance_single, RANKING_A);
  EXPECT_EQ(loaded_cat.GetNumTimesPlayed(), 1);
  ASSERT_EQ(loaded_cat.high_scores_.size(), 1u);

  // ScreenshotData.
  ASSERT_EQ(dst.screenshots_.size(), 1u);
  EXPECT_EQ(dst.screenshots_[0].file_name_, ss.file_name_);
  EXPECT_EQ(dst.screenshots_[0].md5_, ss.md5_);
  EXPECT_EQ(dst.screenshots_[0].high_score_, ss.high_score_);

  // CalorieData.
  EXPECT_FLOAT_EQ(
      dst.GetCaloriesBurnedForDay(MakeDateTime(2025, 6, 1)), 250.5f);
  EXPECT_FLOAT_EQ(
      dst.GetCaloriesBurnedForDay(MakeDateTime(2025, 6, 2)), 175.25f);
}

TEST_F(ProfileStatsXmlTest, CompressedStatsXmlGzRoundTripAndCleanup) {
  Profile src;
  src.guid_ = "gzip-test-guid";
  src.total_sessions_ = 77;
  src.map_day_to_calories_burned_[MakeDateTime(2025, 1, 2)].cals_ = 88.5f;

  // Save uncompressed first, then compressed (should remove stray Stats.xml).
  {
    ScopedCompressPref compress(false);
    ASSERT_TRUE(src.SaveStatsXmlToDir(dir_, false));
    EXPECT_TRUE(FILEMAN->IsAFile(dir_ + "Stats.xml"));
  }
  {
    ScopedCompressPref compress(true);
    ASSERT_TRUE(src.SaveStatsXmlToDir(dir_, false));
    FILEMAN->FlushDirCache(dir_);
    EXPECT_TRUE(FILEMAN->IsAFile(dir_ + "Stats.xml.gz"));
    EXPECT_FALSE(FILEMAN->IsAFile(dir_ + "Stats.xml"));
  }

  Profile dst;
  ASSERT_EQ(dst.LoadStatsFromDir(dir_, false), ProfileLoadResult_Success);
  EXPECT_EQ(dst.guid_, "gzip-test-guid");
  EXPECT_EQ(dst.total_sessions_, 77);
  EXPECT_FLOAT_EQ(dst.GetCaloriesBurnedForDay(MakeDateTime(2025, 1, 2)), 88.5f);

  // Saving uncompressed again should remove stray Stats.xml.gz.
  {
    ScopedCompressPref compress(false);
    ASSERT_TRUE(dst.SaveStatsXmlToDir(dir_, false));
    FILEMAN->FlushDirCache(dir_);
    EXPECT_TRUE(FILEMAN->IsAFile(dir_ + "Stats.xml"));
    EXPECT_FALSE(FILEMAN->IsAFile(dir_ + "Stats.xml.gz"));
  }
}

TEST_F(ProfileStatsXmlTest, HtmlPlaceholderAndNonStatsRoots) {
  Profile p;
  WriteFile("<html><body><p>Placeholder</p></body></html>");
  EXPECT_EQ(p.LoadStatsFromDir(dir_, false), ProfileLoadResult_FailedNoProfile);

  WriteFile("<NotStats><GeneralData/></NotStats>");
  EXPECT_EQ(p.LoadStatsFromDir(dir_, false), ProfileLoadResult_FailedTampered);

  WriteFile("");
  EXPECT_EQ(p.LoadStatsFromDir(dir_, false), ProfileLoadResult_FailedTampered);
}

struct MalformedStatsCase {
  const char* name;
  const char* xml;
};

class MalformedProfileStatsXmlTest
    : public ProfileStatsXmlTest,
      public ::testing::WithParamInterface<MalformedStatsCase> {};

TEST_P(MalformedProfileStatsXmlTest, ReturnsFailedTampered) {
  WriteFile(GetParam().xml);
  Profile p;
  EXPECT_EQ(p.LoadStatsFromDir(dir_, false), ProfileLoadResult_FailedTampered)
      << "Case: " << GetParam().name;
}

INSTANTIATE_TEST_SUITE_P(
    Cases, MalformedProfileStatsXmlTest,
    ::testing::Values(
        MalformedStatsCase{"TruncatedRoot", "<Stats><GeneralData/>"},
        MalformedStatsCase{"MismatchedClose", "<Stats><GeneralData/></Wrong>"},
        MalformedStatsCase{
            "TruncatedGeneralData",
            "<Stats><GeneralData><Guid>abc</Guid></Stats>"},
        MalformedStatsCase{
            "TruncatedHighScore",
            "<Stats><SongScores><Song Dir='Songs/A/B/'><Steps "
            "StepsType='dance-single' Difficulty='Hard'><HighScoreList>"
            "<HighScore><Name>A"},
        MalformedStatsCase{
            "MalformedUnknownSection",
            "<Stats><GeneralData/><UnknownSection><Broken"},
        MalformedStatsCase{
            "MalformedUserTable",
            "<Stats><GeneralData><UserTable><Broken/></GeneralData></Stats>"}));

TEST_F(ProfileStatsXmlTest, UnknownReorderedMissingTagsAndDefaults) {
  WriteFile(
      "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n"
      "<Stats>\n"
      "  <UnknownTopSection "
      "attr='1'><Nested>ignored</Nested></UnknownTopSection>\n"
      "  <CalorieData>\n"
      "    <CaloriesBurned Date='2025-07-08'>42.5</CaloriesBurned>\n"
      "  </CalorieData>\n"
      "  <SongScores>\n"
      "    <Song Dir='Songs/Pack/Track/'>\n"
      "      <UnknownChild/>\n"
      "      <Steps Description='ReorderedEdit' Hash='42' Difficulty='Edit' "
      "StepsType='dance-single'>\n"
      "        <ExtraTag>skip me</ExtraTag>\n"
      "        <HighScoreList>\n"
      "          <HighScore>\n"
      "            <Score>1234</Score>\n"
      "            <Name>XYZ</Name>\n"
      "            <UnknownField>foo</UnknownField>\n"
      "          </HighScore>\n"
      "          <NumTimesPlayed>3</NumTimesPlayed>\n"
      "        </HighScoreList>\n"
      "      </Steps>\n"
      "    </Song>\n"
      "  </SongScores>\n"
      "  <GeneralData>\n"
      "    <UnknownGeneral>123</UnknownGeneral>\n"
      "    <TotalSessions>5</TotalSessions>\n"
      "  </GeneralData>\n"
      "</Stats>\n");

  Profile p;
  ASSERT_EQ(p.LoadStatsFromDir(dir_, false), ProfileLoadResult_Success);
  EXPECT_EQ(p.total_sessions_, 5);
  EXPECT_FLOAT_EQ(p.GetCaloriesBurnedForDay(MakeDateTime(2025, 7, 8)), 42.5f);

  // Missing UserTable on non-machine profile initializes an empty Lua table.
  ASSERT_TRUE(p.user_table_.IsSet());
  {
    Lua* L = LUA->Get();
    p.user_table_.PushSelf(L);
    EXPECT_TRUE(lua_istable(L, -1));
    lua_pop(L, 1);
    LUA->Release(L);
  }

  SongID sid;
  sid.FromString("Songs/Pack/Track/");
  StepsID edit_id = LoadXmlId<StepsID>(
      "<Steps StepsType='dance-single' Difficulty='Edit' "
      "Description='ReorderedEdit' Hash='42'/>");
  const auto& hsl =
      p.song_high_scores_.at(sid).steps_high_scores_.at(edit_id).hsl_;
  EXPECT_EQ(hsl.GetNumTimesPlayed(), 3);
  ASSERT_EQ(hsl.high_scores_.size(), 1u);
  EXPECT_EQ(hsl.high_scores_[0].GetName(), "XYZ");
  EXPECT_EQ(hsl.high_scores_[0].GetScore(), 1234u);
  // Missing <Grade> clamps Grade_NoData to Grade_Failed; missing Disqualified
  // defaults to false.
  EXPECT_EQ(hsl.high_scores_[0].GetGrade(), Grade_Failed);
  EXPECT_FALSE(hsl.high_scores_[0].GetDisqualified());
  EXPECT_EQ(hsl.high_grade_, Grade_Failed);
}

TEST_F(ProfileStatsXmlTest, AdditionalSongsAndCoursesPrefixRewrites) {
  WriteFile(
      "<Stats>"
      "  <GeneralData>"
      "    <Song Dir='AdditionalSongs/Mix/Track/'/>"
      "    <Course FullTitle='IgnoredWhenPathPresent' "
      "Path='AdditionalCourses/Mix/C.crs'/>"
      "  </GeneralData>"
      "  <SongScores>"
      "    <Song Dir='AdditionalSongs/Mix/Track/'>"
      "      <Steps StepsType='dance-single' Difficulty='Easy'>"
      "        "
      "<HighScoreList><NumTimesPlayed>1</NumTimesPlayed></HighScoreList>"
      "      </Steps>"
      "    </Song>"
      "  </SongScores>"
      "  <CourseScores>"
      "    <Course Path='AdditionalCourses/Mix/C.crs'>"
      "      <Trail StepsType='dance-single' CourseDifficulty='Medium'>"
      "        "
      "<HighScoreList><NumTimesPlayed>2</NumTimesPlayed></HighScoreList>"
      "      </Trail>"
      "    </Course>"
      "  </CourseScores>"
      "  <CategoryScores/>"
      "  <ScreenshotData/>"
      "  <CalorieData/>"
      "</Stats>");

  Profile p;
  ASSERT_EQ(p.LoadStatsFromDir(dir_, false), ProfileLoadResult_Success);
  EXPECT_EQ(p.last_song_.ToString(), "Songs/Mix/Track/");
  EXPECT_EQ(p.last_course_.GetPath(), "Courses/Mix/C.crs");

  SongID expected_song;
  expected_song.FromString("Songs/Mix/Track/");
  ASSERT_EQ(p.song_high_scores_.count(expected_song), 1u);

  CourseID expected_course;
  expected_course.FromPath("Courses/Mix/C.crs");
  ASSERT_EQ(p.course_high_scores_.count(expected_course), 1u);
}

}  // namespace
