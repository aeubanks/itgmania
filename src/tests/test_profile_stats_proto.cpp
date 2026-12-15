#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <protozero/pbf_writer.hpp>
#include <string>
#include <vector>

#include "Bookkeeper.h"
#include "CourseUtil.h"
#include "CryptManager.h"
#include "DateTime.h"
#include "Difficulty.h"
#include "EnumHelper.h"
#include "GameConstantsAndTypes.h"
#include "Grade.h"
#include "HighScore.h"
#include "LuaManager.h"
#include "PlayerNumber.h"
#include "PrefsManager.h"
#include "Profile.h"
#include "ProfileManager.h"
#include "ProfileStatsProto.h"
#include "RadarValues.h"
#include "RageFile.h"
#include "RageFileManager.h"
#include "RageUtil.h"
#include "SongUtil.h"
#include "StepsUtil.h"
#include "StyleUtil.h"
#include "TrailUtil.h"
#include "XmlFile.h"
#include "XmlFileUtil.h"

namespace {

const char* kTestRoot = "/unit_test_profile_stats_proto/";

DateTime MakeDateTime(
    int year, int month, int day, int hour = 0, int min = 0, int sec = 0) {
  DateTime dt;
  dt.tm_year_ = year - 1900;
  dt.tm_mon_ = month - 1;
  dt.tm_mday_ = day;
  dt.tm_hour_ = hour;
  dt.tm_min_ = min;
  dt.tm_sec_ = sec;
  return dt;
}

HighScore MakeSampleHighScore(
    const std::string& name, Grade grade, unsigned score, float percent_dp,
    bool routine = false) {
  HighScore hs;
  hs.SetName(name);
  hs.SetGrade(grade);
  hs.SetScore(score);
  hs.SetPercentDP(percent_dp);
  hs.SetAliveSeconds(123.5f);
  hs.SetMaxCombo(456);
  hs.SetStageAward(StageAward_FullComboW2);
  hs.SetPeakComboAward(PeakComboAward_2000);
  hs.SetModifiers("1.5x, Overhead, C600");
  hs.SetDateTime(MakeDateTime(2026, 4, 15, 18, 30, 45));
  hs.SetPlayerGuid("player-guid-01");
  hs.SetMachineGuid("machine-guid-01");
  hs.SetProductID(42);
  hs.SetTapNoteScore(TNS_HitMine, 1);
  hs.SetTapNoteScore(TNS_AvoidMine, 2);
  hs.SetTapNoteScore(TNS_CheckpointMiss, 3);
  hs.SetTapNoteScore(TNS_Miss, 4);
  hs.SetTapNoteScore(TNS_W5, 5);
  hs.SetTapNoteScore(TNS_W4, 6);
  hs.SetTapNoteScore(TNS_W3, 7);
  hs.SetTapNoteScore(TNS_W2, 80);
  hs.SetTapNoteScore(TNS_W1, 350);
  hs.SetTapNoteScore(TNS_CheckpointHit, 9);
  hs.SetHoldNoteScore(HNS_LetGo, 2);
  hs.SetHoldNoteScore(HNS_Held, 40);
  hs.SetHoldNoteScore(HNS_Missed, 1);

  RadarValues rv;
  rv[RadarCategory_Stream] = 0.75f;
  rv[RadarCategory_Voltage] = 0.5f;
  rv[RadarCategory_Air] = 0.25f;
  rv[RadarCategory_Freeze] = 0.125f;
  rv[RadarCategory_Chaos] = 0.0f;
  rv[RadarCategory_Notes] = 512.0f;
  rv[RadarCategory_TapsAndHolds] = 500;
  rv[RadarCategory_Jumps] = 12;
  rv[RadarCategory_Holds] = 43;
  rv[RadarCategory_Mines] = 3;
  rv[RadarCategory_Hands] = 2;
  rv[RadarCategory_Rolls] = 5;
  rv[RadarCategory_Lifts] = -1;  // RADAR_VAL_UNKNOWN
  rv[RadarCategory_Fakes] = 0;
  hs.SetRadarValues(rv);

  hs.SetLifeRemainingSeconds(12.25f);
  hs.SetDisqualified(true);
  hs.SetRoutine(routine);
  if (routine) {
    hs.SetPlayerName(PLAYER_1, "P1Name");
    hs.SetPlayerGrade(PLAYER_1, Grade_Tier02);
    hs.SetPlayerScore(PLAYER_1, 900000);
    hs.SetPlayerPercentDP(PLAYER_1, 0.985f);
    hs.SetPlayerMaxCombo(PLAYER_1, 210);
    hs.SetPlayerGuid(PLAYER_1, "routine-p1-guid");
    hs.SetPlayerTapNoteScore(PLAYER_1, TNS_W1, 180);
    hs.SetPlayerTapNoteScore(PLAYER_1, TNS_W2, 30);
    hs.SetPlayerHoldNoteScore(PLAYER_1, HNS_Held, 15);

    hs.SetPlayerName(PLAYER_2, "P2Name");
    hs.SetPlayerGrade(PLAYER_2, Grade_Tier03);
    hs.SetPlayerScore(PLAYER_2, 850000);
    hs.SetPlayerPercentDP(PLAYER_2, 0.95f);
    hs.SetPlayerMaxCombo(PLAYER_2, 190);
    hs.SetPlayerGuid(PLAYER_2, "routine-p2-guid");
    hs.SetPlayerTapNoteScore(PLAYER_2, TNS_W1, 150);
    hs.SetPlayerTapNoteScore(PLAYER_2, TNS_Miss, 4);
    hs.SetPlayerHoldNoteScore(PLAYER_2, HNS_LetGo, 3);
  }
  return hs;
}

void PopulateRichProfile(Profile& p, bool set_user_table = true) {
  p.InitAll();
  p.display_name_ = "TestPlayer";
  p.character_id_ = "default_char";
  p.last_used_high_score_name_ = "TSTP";
  p.weight_pounds_ = 155;
  p.voomax_ = 48.5f;
  p.birth_year_ = 1994;
  p.ignore_step_count_calories_ = true;
  p.is_male_ = false;

  p.guid_ = "0123456789abcdef";
  p.sort_order_ = SORT_TITLE;
  p.last_difficulty_ = Difficulty_Hard;
  p.last_course_difficulty_ = Difficulty_Challenge;
  p.last_steps_type_ = StepsType_dance_single;
  p.last_song_.FromData("Songs/PackA/SongOne/");
  p.last_course_.FromData("Courses/Default/MyCourse.crs", "");
  p.current_combo_ = 321;
  p.total_sessions_ = 17;
  p.total_session_seconds_ = 36000;
  p.total_gameplay_seconds_ = 24000;
  p.total_calories_burned_ = 1234.5f;
  p.goal_type_ = GoalType_Time;
  p.goal_calories_ = 500;
  p.goal_seconds_ = 1800;
  p.last_played_machine_guid_ = "fedcba9876543210";
  p.last_played_date_ = MakeDateTime(2026, 4, 15, 20, 10, 5);
  p.total_dance_points_ = 98765;
  p.num_extra_stages_passed_ = 4;
  p.num_extra_stages_failed_ = 2;
  p.num_toasties_ = 19;
  p.total_taps_and_holds_ = 100000;
  p.total_jumps_ = 5000;
  p.total_holds_ = 4000;
  p.total_rolls_ = 300;
  p.total_mines_ = 200;
  p.total_hands_ = 100;
  p.total_lifts_ = 50;
  p.num_total_songs_played_ = 250;

  p.default_modifiers_["dance"] = "1.5x, Overhead";
  p.default_modifiers_["pump"] = "2x";
  p.unlocked_entry_ids_.insert("unlock_alpha");
  p.unlocked_entry_ids_.insert("unlock_beta");

  p.num_songs_played_by_play_mode_[PLAY_MODE_REGULAR] = 200;
  p.num_songs_played_by_play_mode_[PLAY_MODE_NONSTOP] = 50;

  StyleID style1;
  style1.FromData("dance", "single");
  p.num_songs_played_by_style_[style1] = 180;
  StyleID style2;
  style2.FromData("dance", "double");
  p.num_songs_played_by_style_[style2] = 70;

  p.num_songs_played_by_difficulty_[Difficulty_Hard] = 120;
  p.num_songs_played_by_difficulty_[Difficulty_Challenge] = 130;
  p.num_songs_played_by_meter_[10] = 40;
  p.num_songs_played_by_meter_[15] = 60;
  p.num_stages_passed_by_play_mode_[PLAY_MODE_REGULAR] = 195;
  p.num_stages_passed_by_grade_[Grade_Tier01] = 20;
  p.num_stages_passed_by_grade_[Grade_Tier03] = 80;
  p.num_stages_passed_by_grade_[Grade_Failed] = 5;

  // Song scores: regular chart + edit chart (with description & hash) +
  // routine chart.
  {
    SongID song1;
    song1.FromData("Songs/PackA/SongOne/");

    StepsID hard_steps;
    hard_steps.FromData(StepsType_dance_single, Difficulty_Hard, "", 0);
    HighScoreList& hsl_hard =
        p.song_high_scores_[song1].steps_high_scores_[hard_steps].hsl_;
    hsl_hard.SetPlayCount(5, MakeDateTime(2026, 4, 14, 12, 0, 0));
    hsl_hard.high_grade_ = Grade_Tier01;
    hsl_hard.high_scores_.push_back(
        MakeSampleHighScore("AAA", Grade_Tier01, 1000000, 1.0f));
    hsl_hard.high_scores_.push_back(
        MakeSampleHighScore("BBB", Grade_Tier03, 950000, 0.945f));

    StepsID edit_steps;
    edit_steps.FromData(
        StepsType_dance_single, Difficulty_Edit, "Custom Edit", 0xDEADBEEFu);
    HighScoreList& hsl_edit =
        p.song_high_scores_[song1].steps_high_scores_[edit_steps].hsl_;
    hsl_edit.SetPlayCount(2, MakeDateTime(2026, 4, 15, 9, 15, 30));
    hsl_edit.high_grade_ = Grade_Tier02;
    hsl_edit.high_scores_.push_back(
        MakeSampleHighScore("EDT", Grade_Tier02, 990000, 0.99f));

    StepsID routine_steps;
    routine_steps.FromData(
        StepsType_dance_routine, Difficulty_Challenge, "", 0);
    HighScoreList& hsl_routine =
        p.song_high_scores_[song1].steps_high_scores_[routine_steps].hsl_;
    hsl_routine.SetPlayCount(1, MakeDateTime(2026, 4, 15, 19, 0, 0));
    hsl_routine.high_grade_ = Grade_Tier02;
    hsl_routine.high_scores_.push_back(
        MakeSampleHighScore("RTN", Grade_Tier02, 980000, 0.98f, true));
  }

  // Course scores: file path course + autogen full-title course.
  {
    CourseID course1;
    course1.FromData("Courses/Default/MyCourse.crs", "");
    TrailID trail1;
    trail1.FromData(StepsType_dance_single, Difficulty_Hard);
    HighScoreList& hsl =
        p.course_high_scores_[course1].trail_high_scores_[trail1].hsl_;
    hsl.SetPlayCount(3, MakeDateTime(2026, 4, 10, 14, 0, 0));
    hsl.high_grade_ = Grade_Tier02;
    hsl.high_scores_.push_back(
        MakeSampleHighScore("CRS", Grade_Tier02, 975000, 0.975f));

    CourseID autogen_course;
    autogen_course.FromData("", "Autogen Best");
    TrailID trail2;
    trail2.FromData(StepsType_dance_double, Difficulty_Medium);
    HighScoreList& hsl2 =
        p.course_high_scores_[autogen_course].trail_high_scores_[trail2].hsl_;
    hsl2.SetPlayCount(1, MakeDateTime(2026, 4, 11, 15, 0, 0));
    hsl2.high_grade_ = Grade_Tier04;
    hsl2.high_scores_.push_back(
        MakeSampleHighScore("AUT", Grade_Tier04, 880000, 0.88f));
  }

  // Category scores.
  {
    HighScoreList& cat =
        p.GetCategoryHighScoreList(StepsType_dance_single, RANKING_C);
    cat.SetPlayCount(4, MakeDateTime(2026, 4, 12, 16, 0, 0));
    cat.high_grade_ = Grade_Tier02;
    cat.high_scores_.push_back(
        MakeSampleHighScore("CAT", Grade_Tier02, 960000, 0.96f));
  }

  // Screenshots.
  {
    Screenshot ss;
    ss.file_name_ = "2026-04-15_183045.png";
    ss.md5_ = "d41d8cd98f00b204e9800998ecf8427e";
    ss.high_score_ = MakeSampleHighScore("SCR", Grade_Tier01, 1000000, 1.0f);
    p.AddScreenshot(ss);
  }

  // Calorie data.
  p.map_day_to_calories_burned_[MakeDateTime(2026, 4, 14)].cals_ = 320.5f;
  p.map_day_to_calories_burned_[MakeDateTime(2026, 4, 15)].cals_ = 415.25f;

  // UserTable with string, number, bool, nested table, and numeric keys.
  if (set_user_table) {
    Lua* L = LUA->Get();
    lua_newtable(L);
    lua_pushstring(L, "str_val");
    lua_setfield(L, -2, "greeting");
    lua_pushnumber(L, 42.5);
    lua_setfield(L, -2, "answer");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "flag_true");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "flag_false");
    lua_pushstring(L, "first");
    lua_rawseti(L, -2, 1);
    lua_pushnumber(L, 0.0);
    lua_rawseti(L, -2, 2);

    lua_newtable(L);
    lua_pushstring(L, "inner");
    lua_setfield(L, -2, "nested_key");
    lua_setfield(L, -2, "nested");

    p.user_table_.SetFromStack(L);
    LUA->Release(L);
  }
}

void ExpectHighScoreEqual(
    const HighScore& expected, const HighScore& actual,
    bool check_routine_names = true) {
  EXPECT_EQ(expected.GetName(), actual.GetName());
  EXPECT_EQ(expected.GetGrade(), actual.GetGrade());
  EXPECT_EQ(expected.GetScore(), actual.GetScore());
  EXPECT_FLOAT_EQ(expected.GetPercentDP(), actual.GetPercentDP());
  EXPECT_FLOAT_EQ(expected.GetSurviveSeconds(), actual.GetSurviveSeconds());
  EXPECT_EQ(expected.GetMaxCombo(), actual.GetMaxCombo());
  EXPECT_EQ(expected.GetStageAward(), actual.GetStageAward());
  EXPECT_EQ(expected.GetPeakComboAward(), actual.GetPeakComboAward());
  EXPECT_EQ(expected.GetModifiers(), actual.GetModifiers());
  EXPECT_EQ(expected.GetDateTime(), actual.GetDateTime());
  EXPECT_EQ(expected.GetPlayerGuid(), actual.GetPlayerGuid());
  EXPECT_EQ(expected.GetMachineGuid(), actual.GetMachineGuid());
  EXPECT_EQ(expected.GetProductID(), actual.GetProductID());
  FOREACH_ENUM(TapNoteScore, tns) {
    EXPECT_EQ(expected.GetTapNoteScore(tns), actual.GetTapNoteScore(tns));
  }
  FOREACH_ENUM(HoldNoteScore, hns) {
    EXPECT_EQ(expected.GetHoldNoteScore(hns), actual.GetHoldNoteScore(hns));
  }
  EXPECT_EQ(expected.GetRadarValues(), actual.GetRadarValues());
  EXPECT_FLOAT_EQ(
      expected.GetLifeRemainingSeconds(), actual.GetLifeRemainingSeconds());
  EXPECT_EQ(expected.GetDisqualified(), actual.GetDisqualified());
  EXPECT_EQ(expected.IsRoutine(), actual.IsRoutine());
  if (expected.IsRoutine()) {
    FOREACH_PlayerNumber(pn) {
      if (check_routine_names) {
        EXPECT_EQ(expected.GetPlayerName(pn), actual.GetPlayerName(pn));
      }
      EXPECT_EQ(expected.GetPlayerGrade(pn), actual.GetPlayerGrade(pn));
      EXPECT_EQ(expected.GetPlayerScore(pn), actual.GetPlayerScore(pn));
      EXPECT_FLOAT_EQ(
          expected.GetPlayerPercentDP(pn), actual.GetPlayerPercentDP(pn));
      EXPECT_EQ(expected.GetPlayerMaxCombo(pn), actual.GetPlayerMaxCombo(pn));
      EXPECT_EQ(expected.GetPlayerGuid(pn), actual.GetPlayerGuid(pn));
      FOREACH_ENUM(TapNoteScore, tns) {
        EXPECT_EQ(
            expected.GetPlayerTapNoteScore(pn, tns),
            actual.GetPlayerTapNoteScore(pn, tns));
      }
      FOREACH_ENUM(HoldNoteScore, hns) {
        EXPECT_EQ(
            expected.GetPlayerHoldNoteScore(pn, hns),
            actual.GetPlayerHoldNoteScore(pn, hns));
      }
    }
  }
}

void ExpectHighScoreListEqual(
    const HighScoreList& expected, const HighScoreList& actual,
    bool check_routine_names = true) {
  EXPECT_EQ(expected.GetNumTimesPlayed(), actual.GetNumTimesPlayed());
  if (expected.GetNumTimesPlayed() > 0) {
    EXPECT_EQ(expected.GetLastPlayed(), actual.GetLastPlayed());
  }
  EXPECT_EQ(expected.high_grade_, actual.high_grade_);
  ASSERT_EQ(expected.high_scores_.size(), actual.high_scores_.size());
  for (size_t i = 0; i < expected.high_scores_.size(); ++i) {
    ExpectHighScoreEqual(
        expected.high_scores_[i], actual.high_scores_[i], check_routine_names);
  }
}

void ExpectProfileStatsEqual(
    const Profile& expected, const Profile& actual, bool check_editable = false,
    bool check_routine_names = true) {
  if (check_editable) {
    EXPECT_EQ(expected.display_name_, actual.display_name_);
    EXPECT_EQ(expected.character_id_, actual.character_id_);
    EXPECT_EQ(
        expected.last_used_high_score_name_, actual.last_used_high_score_name_);
    EXPECT_EQ(expected.weight_pounds_, actual.weight_pounds_);
    EXPECT_FLOAT_EQ(expected.voomax_, actual.voomax_);
    EXPECT_EQ(expected.birth_year_, actual.birth_year_);
    EXPECT_EQ(
        expected.ignore_step_count_calories_,
        actual.ignore_step_count_calories_);
    EXPECT_EQ(expected.is_male_, actual.is_male_);
  }

  EXPECT_EQ(expected.guid_, actual.guid_);
  EXPECT_EQ(expected.sort_order_, actual.sort_order_);
  EXPECT_EQ(expected.last_difficulty_, actual.last_difficulty_);
  EXPECT_EQ(expected.last_course_difficulty_, actual.last_course_difficulty_);
  EXPECT_EQ(expected.last_steps_type_, actual.last_steps_type_);
  EXPECT_EQ(expected.last_song_.ToString(), actual.last_song_.ToString());
  EXPECT_EQ(expected.last_course_.GetPath(), actual.last_course_.GetPath());
  EXPECT_EQ(
      expected.last_course_.GetFullTitle(), actual.last_course_.GetFullTitle());
  EXPECT_EQ(expected.current_combo_, actual.current_combo_);
  EXPECT_EQ(expected.total_sessions_, actual.total_sessions_);
  EXPECT_EQ(expected.total_session_seconds_, actual.total_session_seconds_);
  EXPECT_EQ(expected.total_gameplay_seconds_, actual.total_gameplay_seconds_);
  EXPECT_FLOAT_EQ(
      expected.total_calories_burned_, actual.total_calories_burned_);
  EXPECT_EQ(expected.goal_type_, actual.goal_type_);
  EXPECT_EQ(expected.goal_calories_, actual.goal_calories_);
  EXPECT_EQ(expected.goal_seconds_, actual.goal_seconds_);
  EXPECT_EQ(
      expected.last_played_machine_guid_, actual.last_played_machine_guid_);
  EXPECT_EQ(expected.last_played_date_, actual.last_played_date_);
  EXPECT_EQ(expected.total_dance_points_, actual.total_dance_points_);
  EXPECT_EQ(expected.num_extra_stages_passed_, actual.num_extra_stages_passed_);
  EXPECT_EQ(expected.num_extra_stages_failed_, actual.num_extra_stages_failed_);
  EXPECT_EQ(expected.num_toasties_, actual.num_toasties_);
  EXPECT_EQ(expected.total_taps_and_holds_, actual.total_taps_and_holds_);
  EXPECT_EQ(expected.total_jumps_, actual.total_jumps_);
  EXPECT_EQ(expected.total_holds_, actual.total_holds_);
  EXPECT_EQ(expected.total_rolls_, actual.total_rolls_);
  EXPECT_EQ(expected.total_mines_, actual.total_mines_);
  EXPECT_EQ(expected.total_hands_, actual.total_hands_);
  EXPECT_EQ(expected.total_lifts_, actual.total_lifts_);
  EXPECT_EQ(expected.num_total_songs_played_, actual.num_total_songs_played_);

  EXPECT_EQ(expected.default_modifiers_, actual.default_modifiers_);
  EXPECT_EQ(expected.unlocked_entry_ids_, actual.unlocked_entry_ids_);

  FOREACH_ENUM(PlayMode, pm) {
    EXPECT_EQ(
        expected.num_songs_played_by_play_mode_[pm],
        actual.num_songs_played_by_play_mode_[pm]);
    EXPECT_EQ(
        expected.num_stages_passed_by_play_mode_[pm],
        actual.num_stages_passed_by_play_mode_[pm]);
  }
  ASSERT_EQ(
      expected.num_songs_played_by_style_.size(),
      actual.num_songs_played_by_style_.size());
  for (const auto& [style_id, count] : expected.num_songs_played_by_style_) {
    auto it = actual.num_songs_played_by_style_.find(style_id);
    ASSERT_NE(it, actual.num_songs_played_by_style_.end());
    EXPECT_EQ(count, it->second);
  }
  FOREACH_ENUM(Difficulty, dc) {
    EXPECT_EQ(
        expected.num_songs_played_by_difficulty_[dc],
        actual.num_songs_played_by_difficulty_[dc]);
  }
  for (int i = 0; i < MAX_METER + 1; ++i) {
    EXPECT_EQ(
        expected.num_songs_played_by_meter_[i],
        actual.num_songs_played_by_meter_[i]);
  }
  FOREACH_ENUM(Grade, g) {
    EXPECT_EQ(
        expected.num_stages_passed_by_grade_[g],
        actual.num_stages_passed_by_grade_[g]);
  }

  ASSERT_EQ(expected.song_high_scores_.size(), actual.song_high_scores_.size());
  for (const auto& [song_id, exp_song] : expected.song_high_scores_) {
    auto it = actual.song_high_scores_.find(song_id);
    ASSERT_NE(it, actual.song_high_scores_.end()) << song_id.ToString();
    ASSERT_EQ(
        exp_song.steps_high_scores_.size(),
        it->second.steps_high_scores_.size());
    for (const auto& [steps_id, exp_steps] : exp_song.steps_high_scores_) {
      auto sit = it->second.steps_high_scores_.find(steps_id);
      ASSERT_NE(sit, it->second.steps_high_scores_.end());
      EXPECT_EQ(steps_id.GetDescription(), sit->first.GetDescription());
      EXPECT_EQ(steps_id.GetHash(), sit->first.GetHash());
      ExpectHighScoreListEqual(
          exp_steps.hsl_, sit->second.hsl_, check_routine_names);
    }
  }

  ASSERT_EQ(
      expected.course_high_scores_.size(), actual.course_high_scores_.size());
  for (const auto& [course_id, exp_course] : expected.course_high_scores_) {
    auto it = actual.course_high_scores_.find(course_id);
    ASSERT_NE(it, actual.course_high_scores_.end());
    ASSERT_EQ(
        exp_course.trail_high_scores_.size(),
        it->second.trail_high_scores_.size());
    for (const auto& [trail_id, exp_trail] : exp_course.trail_high_scores_) {
      auto tit = it->second.trail_high_scores_.find(trail_id);
      ASSERT_NE(tit, it->second.trail_high_scores_.end());
      ExpectHighScoreListEqual(
          exp_trail.hsl_, tit->second.hsl_, check_routine_names);
    }
  }

  FOREACH_ENUM(StepsType, st) {
    FOREACH_ENUM(RankingCategory, rc) {
      ExpectHighScoreListEqual(
          expected.GetCategoryHighScoreList(st, rc),
          actual.GetCategoryHighScoreList(st, rc), check_routine_names);
    }
  }

  ASSERT_EQ(expected.screenshots_.size(), actual.screenshots_.size());
  for (size_t i = 0; i < expected.screenshots_.size(); ++i) {
    EXPECT_EQ(
        expected.screenshots_[i].file_name_, actual.screenshots_[i].file_name_);
    EXPECT_EQ(expected.screenshots_[i].md5_, actual.screenshots_[i].md5_);
    ExpectHighScoreEqual(
        expected.screenshots_[i].high_score_,
        actual.screenshots_[i].high_score_, check_routine_names);
  }

  ASSERT_EQ(
      expected.map_day_to_calories_burned_.size(),
      actual.map_day_to_calories_burned_.size());
  for (const auto& [day, exp_cal] : expected.map_day_to_calories_burned_) {
    auto it = actual.map_day_to_calories_burned_.find(day);
    ASSERT_NE(it, actual.map_day_to_calories_burned_.end());
    EXPECT_FLOAT_EQ(exp_cal.cals_, it->second.cals_);
  }
}

class ProfileStatsProtoTest : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    if (CRYPTMAN == nullptr) {
      CRYPTMAN = new CryptManager;
      owned_cryptman_ = true;
    }
    if (PROFILEMAN == nullptr) {
      PROFILEMAN = new ProfileManager;
      owned_profileman_ = true;
    }
    if (BOOKKEEPER == nullptr) {
      BOOKKEEPER = new Bookkeeper;
      owned_bookkeeper_ = true;
    }
  }

  static void TearDownTestSuite() {
    if (owned_bookkeeper_) {
      RageUtil::SafeDelete(BOOKKEEPER);
      owned_bookkeeper_ = false;
    }
    if (owned_profileman_) {
      RageUtil::SafeDelete(PROFILEMAN);
      owned_profileman_ = false;
    }
    if (owned_cryptman_) {
      RageUtil::SafeDelete(CRYPTMAN);
      owned_cryptman_ = false;
    }
  }

  void SetUp() override {
    PREFSMAN->profile_data_protobuf_.Set(false);
    PROFILEMAN->SetStatsPrefix("");
    FILEMAN->FlushDirCache(kTestRoot);
    FILEMAN->DeleteRecursive(kTestRoot);
    FILEMAN->CreateDir(kTestRoot);
    FILEMAN->FlushDirCache(kTestRoot);
  }

  void TearDown() override {
    PREFSMAN->profile_data_protobuf_.Set(false);
    PROFILEMAN->SetStatsPrefix("");
    FILEMAN->FlushDirCache(kTestRoot);
    FILEMAN->DeleteRecursive(kTestRoot);
  }

  static bool owned_cryptman_;
  static bool owned_profileman_;
  static bool owned_bookkeeper_;
};

bool ProfileStatsProtoTest::owned_cryptman_ = false;
bool ProfileStatsProtoTest::owned_profileman_ = false;
bool ProfileStatsProtoTest::owned_bookkeeper_ = false;

TEST_F(ProfileStatsProtoTest, FullRoundTripAllSectionsAndUserTable) {
  Profile src;
  PopulateRichProfile(src, true);

  std::string bytes;
  ASSERT_TRUE(ProfileStatsProto::Serialize(src, bytes));
  ASSERT_FALSE(bytes.empty());

  // ignore_editable = false restores editable fields too (including is_male_ =
  // false).
  Profile dst_with_editable;
  dst_with_editable.InitAll();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(dst_with_editable, bytes, false),
      ProfileLoadResult_Success);
  ExpectProfileStatsEqual(src, dst_with_editable, true);

  // Verify UserTable types preserved losslessly.
  {
    Lua* L = LUA->Get();
    const int top = lua_gettop(L);
    ASSERT_TRUE(dst_with_editable.user_table_.IsSet());
    dst_with_editable.user_table_.PushSelf(L);
    ASSERT_TRUE(lua_istable(L, -1));

    lua_getfield(L, -1, "greeting");
    EXPECT_STREQ(lua_tostring(L, -1), "str_val");
    lua_pop(L, 1);

    lua_getfield(L, -1, "answer");
    EXPECT_EQ(lua_type(L, -1), LUA_TNUMBER);
    EXPECT_DOUBLE_EQ(lua_tonumber(L, -1), 42.5);
    lua_pop(L, 1);

    lua_getfield(L, -1, "flag_true");
    EXPECT_EQ(lua_type(L, -1), LUA_TBOOLEAN);
    EXPECT_TRUE(lua_toboolean(L, -1));
    lua_pop(L, 1);

    lua_getfield(L, -1, "flag_false");
    EXPECT_EQ(lua_type(L, -1), LUA_TBOOLEAN);
    EXPECT_FALSE(lua_toboolean(L, -1));
    lua_pop(L, 1);

    lua_rawgeti(L, -1, 1);
    EXPECT_STREQ(lua_tostring(L, -1), "first");
    lua_pop(L, 1);

    lua_rawgeti(L, -1, 2);
    EXPECT_EQ(lua_type(L, -1), LUA_TNUMBER);
    EXPECT_DOUBLE_EQ(lua_tonumber(L, -1), 0.0);
    lua_pop(L, 1);

    lua_getfield(L, -1, "nested");
    ASSERT_TRUE(lua_istable(L, -1));
    lua_getfield(L, -1, "nested_key");
    EXPECT_STREQ(lua_tostring(L, -1), "inner");
    lua_pop(L, 2);

    lua_settop(L, top);
    LUA->Release(L);
  }

  // ignore_editable = true preserves pre-loaded editable fields.
  Profile dst_ignore_editable;
  dst_ignore_editable.InitAll();
  dst_ignore_editable.display_name_ = "KeptFromIni";
  dst_ignore_editable.weight_pounds_ = 180;
  dst_ignore_editable.is_male_ = true;
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(dst_ignore_editable, bytes, true),
      ProfileLoadResult_Success);
  EXPECT_EQ(dst_ignore_editable.display_name_, "KeptFromIni");
  EXPECT_EQ(dst_ignore_editable.weight_pounds_, 180);
  EXPECT_TRUE(dst_ignore_editable.is_male_);
  ExpectProfileStatsEqual(src, dst_ignore_editable, false);
}

TEST_F(ProfileStatsProtoTest, XmlAndProtobufParity) {
  Profile src;
  PopulateRichProfile(src, false);

  std::unique_ptr<XNode> xml(src.SaveStatsXmlCreateNode());
  Profile from_xml;
  from_xml.InitAll();
  ASSERT_EQ(
      from_xml.LoadStatsXmlFromNode(xml.get(), false),
      ProfileLoadResult_Success);

  std::string bytes;
  ASSERT_TRUE(ProfileStatsProto::Serialize(src, bytes));
  Profile from_pb;
  from_pb.InitAll();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(from_pb, bytes, false),
      ProfileLoadResult_Success);

  // XML's HighScoreImpl::CreateNode does not emit routine player names, so
  // compare all other fields for exact parity.
  ExpectProfileStatsEqual(from_xml, from_pb, true, false);
}

TEST_F(ProfileStatsProtoTest, EdgeCasesAndInvariants) {
  // 1. IsRankingToFillIn name stripped on write, DisplayName fallback to
  // LastUsedHighScoreName, cyclic UserTable doesn't infinite-loop.
  Profile src;
  src.InitAll();
  src.display_name_ = "";
  src.last_used_high_score_name_ = "FALLBACK";

  SongID sid;
  sid.FromString("AdditionalSongs/OldPack/OldSong/");
  StepsID stid;
  stid.FromData(StepsType_dance_single, Difficulty_Medium, "ignored", 12345);
  EXPECT_TRUE(stid.GetDescription().empty());
  EXPECT_EQ(stid.GetHash(), 0u);

  HighScore hs = MakeSampleHighScore("#P1#", Grade_NoData, 0, 0.0f);
  hs.SetDisqualified(false);
  auto& hsl = src.song_high_scores_[sid].steps_high_scores_[stid].hsl_;
  hsl.SetPlayCount(1, MakeDateTime(2026, 1, 1));
  hsl.high_scores_.push_back(hs);

  // Cyclic UserTable: t.self = t; t.ok = "yes"
  {
    Lua* L = LUA->Get();
    lua_newtable(L);
    lua_pushvalue(L, -1);
    lua_setfield(L, -2, "self");
    lua_pushstring(L, "yes");
    lua_setfield(L, -2, "ok");
    src.user_table_.SetFromStack(L);
    LUA->Release(L);
  }

  std::string bytes;
  ASSERT_TRUE(ProfileStatsProto::Serialize(src, bytes));

  Profile dst;
  dst.InitAll();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(dst, bytes, false),
      ProfileLoadResult_Success);
  EXPECT_EQ(dst.display_name_, "FALLBACK");

  SongID normalized_sid;
  normalized_sid.FromData("Songs/OldPack/OldSong/");
  auto it = dst.song_high_scores_.find(normalized_sid);
  ASSERT_NE(it, dst.song_high_scores_.end());
  const HighScoreList& decoded_hsl =
      it->second.steps_high_scores_.at(stid).hsl_;
  ASSERT_EQ(decoded_hsl.high_scores_.size(), 1u);
  EXPECT_EQ(decoded_hsl.high_scores_[0].GetName(), "");
  EXPECT_EQ(decoded_hsl.high_scores_[0].GetGrade(), Grade_Failed);
  EXPECT_EQ(decoded_hsl.high_grade_, Grade_Failed);
  EXPECT_FALSE(decoded_hsl.high_scores_[0].GetDisqualified());

  // Non-cyclic sibling survived cycle breaking.
  {
    Lua* L = LUA->Get();
    const int top = lua_gettop(L);
    dst.user_table_.PushSelf(L);
    ASSERT_TRUE(lua_istable(L, -1));
    lua_getfield(L, -1, "ok");
    EXPECT_STREQ(lua_tostring(L, -1), "yes");
    lua_getfield(L, -2, "self");
    EXPECT_TRUE(lua_isnil(L, -1));
    lua_settop(L, top);
    LUA->Release(L);
  }

  // 2. Absent UserTable initializes empty Lua table on non-machine profile,
  // and is omitted on machine profile.
  std::string minimal;
  {
    protozero::pbf_writer w{minimal};
    w.add_uint32(1, 1);  // schema_version = 1
  }
  Profile non_machine;
  non_machine.InitAll();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(non_machine, minimal),
      ProfileLoadResult_Success);
  ASSERT_TRUE(non_machine.user_table_.IsSet());
  {
    Lua* L = LUA->Get();
    non_machine.user_table_.PushSelf(L);
    EXPECT_TRUE(lua_istable(L, -1));
    lua_pop(L, 1);
    LUA->Release(L);
  }

  // Machine profile omits user_table and writes CoinData.
  Profile* machine = PROFILEMAN->GetMachineProfile();
  machine->InitAll();
  {
    Lua* L = LUA->Get();
    lua_newtable(L);
    lua_pushstring(L, "should_not_serialize");
    lua_setfield(L, -2, "k");
    machine->user_table_.SetFromStack(L);
    LUA->Release(L);
  }
  std::string machine_bytes;
  ASSERT_TRUE(ProfileStatsProto::Serialize(*machine, machine_bytes));
  machine->user_table_.Unset();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(*machine, machine_bytes),
      ProfileLoadResult_Success);
  EXPECT_FALSE(machine->user_table_.IsSet());

  // 3. Absent RadarValues leaves MakeUnknown(); empty submessage calls Zero().
  std::string hs_no_radar;
  {
    std::string hsl_buf;
    std::string hs_buf;
    {
      protozero::pbf_writer hw{hs_buf};
      hw.add_string(1, "NORADAR");
    }
    {
      protozero::pbf_writer lw{hsl_buf};
      lw.add_int32(1, 1);
      lw.add_message(4, hs_buf);
    }
    std::string cat_buf;
    {
      protozero::pbf_writer cw{cat_buf};
      cw.add_enum(1, 1);  // dance-single
      cw.add_enum(2, 1);  // RANKING_A
      cw.add_message(3, hsl_buf);
    }
    protozero::pbf_writer root{hs_no_radar};
    root.add_uint32(1, 1);
    root.add_message(5, cat_buf);
  }
  Profile p_no_radar;
  p_no_radar.InitAll();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(p_no_radar, hs_no_radar),
      ProfileLoadResult_Success);
  const auto& cat_hsl =
      p_no_radar.GetCategoryHighScoreList(StepsType_dance_single, RANKING_A);
  ASSERT_EQ(cat_hsl.high_scores_.size(), 1u);
  RadarValues expected_unknown;
  expected_unknown.MakeUnknown();
  EXPECT_EQ(cat_hsl.high_scores_[0].GetRadarValues(), expected_unknown);

  // 4. Deeply nested UserTable (>20 levels, exceeding Lua 5.1's 20-slot
  // default stack) round-trips cleanly.
  constexpr int kDeepLevels = 25;
  Profile deep_src;
  deep_src.InitAll();
  {
    Lua* L = LUA->Get();
    const int top = lua_gettop(L);
    ASSERT_TRUE(lua_checkstack(L, kDeepLevels + 4));
    lua_newtable(L);
    for (int i = 0; i < kDeepLevels; ++i) {
      lua_newtable(L);
    }
    lua_pushstring(L, "leaf");
    lua_setfield(L, -2, "v");
    for (int i = 0; i < kDeepLevels; ++i) {
      lua_setfield(L, -2, "c");
    }
    deep_src.user_table_.SetFromStack(L);
    lua_settop(L, top);
    LUA->Release(L);
  }
  std::string deep_bytes;
  ASSERT_TRUE(ProfileStatsProto::Serialize(deep_src, deep_bytes));
  Profile deep_dst;
  deep_dst.InitAll();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(deep_dst, deep_bytes),
      ProfileLoadResult_Success);
  {
    Lua* L = LUA->Get();
    const int top = lua_gettop(L);
    ASSERT_TRUE(lua_checkstack(L, kDeepLevels + 4));
    deep_dst.user_table_.PushSelf(L);
    for (int i = 0; i < kDeepLevels; ++i) {
      ASSERT_TRUE(lua_istable(L, -1)) << "depth " << i;
      lua_getfield(L, -1, "c");
    }
    ASSERT_TRUE(lua_istable(L, -1));
    lua_getfield(L, -1, "v");
    EXPECT_STREQ(lua_tostring(L, -1), "leaf");
    lua_settop(L, top);
    LUA->Release(L);
  }

  // 5. DateTime submessage with omitted month decodes tm_mon_ == 0 (no
  // underflow to -1).
  std::string omitted_month_pb;
  {
    std::string dt_buf;
    {
      protozero::pbf_writer dw{dt_buf};
      dw.add_int32(1, 2026);  // year only; month omitted (0)
      dw.add_uint32(3, 15);   // day
    }
    std::string gd_buf;
    {
      protozero::pbf_writer gw{gd_buf};
      gw.add_message(26, dt_buf);  // last_played_date
    }
    protozero::pbf_writer root{omitted_month_pb};
    root.add_uint32(1, 1);
    root.add_message(2, gd_buf);
  }
  Profile p_omitted_month;
  p_omitted_month.InitAll();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(p_omitted_month, omitted_month_pb),
      ProfileLoadResult_Success);
  EXPECT_EQ(p_omitted_month.last_played_date_.tm_year_, 2026 - 1900);
  EXPECT_EQ(p_omitted_month.last_played_date_.tm_mon_, 0);
  EXPECT_EQ(p_omitted_month.last_played_date_.tm_mday_, 15);
}

TEST_F(ProfileStatsProtoTest, CorruptAndMalformedInputs) {
  // Build a valid buffer to test truncation.
  Profile valid_src;
  PopulateRichProfile(valid_src, true);
  std::string valid_bytes;
  ASSERT_TRUE(ProfileStatsProto::Serialize(valid_src, valid_bytes));
  ASSERT_GT(valid_bytes.size(), 64u);

  // Build wrong schema versions and missing schema version.
  std::string version_zero;
  {
    protozero::pbf_writer w{version_zero};
    w.add_uint32(1, 0);
  }
  std::string version_two;
  {
    protozero::pbf_writer w{version_two};
    w.add_uint32(1, 2);
  }
  std::string missing_version;
  {
    protozero::pbf_writer w{missing_version};
    w.add_string(99, "no version field");
  }
  std::string wrong_wire_type_version;
  {
    protozero::pbf_writer w{wrong_wire_type_version};
    w.add_string(1, "not_a_varint");
  }

  // Deeply nested LuaTable (> 64 levels).
  std::string deep_table_msg;
  for (int i = 0; i < 70; ++i) {
    std::string val_buf;
    {
      protozero::pbf_writer vw{val_buf};
      vw.add_message(4, deep_table_msg);  // table_value
    }
    std::string entry_buf;
    {
      protozero::pbf_writer ew{entry_buf};
      ew.add_string(1, "n");
      ew.add_message(3, val_buf);
    }
    deep_table_msg.clear();
    protozero::pbf_writer tw{deep_table_msg};
    tw.add_message(1, entry_buf);
  }
  std::string too_deep_profile;
  {
    std::string gd_buf;
    {
      protozero::pbf_writer gw{gd_buf};
      gw.add_message(47, deep_table_msg);
    }
    protozero::pbf_writer rw{too_deep_profile};
    rw.add_uint32(1, 1);
    rw.add_message(2, gd_buf);
  }

  // LuaTable entry with NaN numeric key (would panic Lua 5.1 if inserted).
  std::string nan_lua_key_profile;
  {
    std::string val_buf;
    {
      protozero::pbf_writer vw{val_buf};
      vw.add_string(1, "boom");
    }
    std::string entry_buf;
    {
      protozero::pbf_writer ew{entry_buf};
      ew.add_double(2, std::numeric_limits<double>::quiet_NaN());
      ew.add_message(3, val_buf);
    }
    std::string tbl_buf;
    {
      protozero::pbf_writer tw{tbl_buf};
      tw.add_message(1, entry_buf);
    }
    std::string gd_buf;
    {
      protozero::pbf_writer gw{gd_buf};
      gw.add_message(47, tbl_buf);
    }
    protozero::pbf_writer rw{nan_lua_key_profile};
    rw.add_uint32(1, 1);
    rw.add_message(2, gd_buf);
  }

  struct Case {
    const char* name;
    std::string data;
  };
  const std::vector<Case> bad_cases = {
      {"empty", ""},
      {"garbage",
       std::string("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", 11)},
      {"invalid_wire_type", std::string("\x0f\x01", 2)},
      {"truncated_head", valid_bytes.substr(0, 5)},
      {"truncated_mid", valid_bytes.substr(0, valid_bytes.size() / 2)},
      {"truncated_tail", valid_bytes.substr(0, valid_bytes.size() - 1)},
      {"version_zero", version_zero},
      {"version_two", version_two},
      {"missing_version", missing_version},
      {"wrong_wire_type_version", wrong_wire_type_version},
      {"lua_table_too_deep", too_deep_profile},
      {"nan_lua_key", nan_lua_key_profile},
  };

  Lua* L = LUA->Get();
  const int initial_lua_top = lua_gettop(L);
  LUA->Release(L);

  for (const Case& tc : bad_cases) {
    Profile p;
    p.InitAll();
    EXPECT_EQ(
        ProfileStatsProto::Deserialize(p, tc.data),
        ProfileLoadResult_FailedTampered)
        << tc.name;
  }

  // Verify no Lua stack leak across all error cases.
  L = LUA->Get();
  EXPECT_EQ(lua_gettop(L), initial_lua_top);
  LUA->Release(L);
}

TEST_F(ProfileStatsProtoTest, UnknownEnumsAndUnsetCalorieDateHandledSafely) {
  std::string bytes;
  {
    std::string gd_buf;
    {
      protozero::pbf_writer gw{gd_buf};
      gw.add_enum(11, 999);  // unknown SortOrder
      gw.add_enum(12, 999);  // unknown LastDifficulty
      gw.add_enum(13, 999);  // unknown LastCourseDifficulty
      gw.add_enum(14, 999);  // unknown LastStepsType
      gw.add_enum(22, 999);  // unknown GoalType
      // Unknown PlayMode count -> skipped
      std::string pm_buf;
      {
        protozero::pbf_writer pw{pm_buf};
        pw.add_enum(1, 999);
        pw.add_int32(2, 5);
      }
      gw.add_message(41, pm_buf);
      // Out-of-range meter -> skipped
      std::string meter_buf;
      {
        protozero::pbf_writer mw{meter_buf};
        mw.add_int32(1, MAX_METER + 50);
        mw.add_int32(2, 5);
      }
      gw.add_message(44, meter_buf);
      // Unknown Grade count -> skipped
      std::string grade_buf;
      {
        protozero::pbf_writer grw{grade_buf};
        grw.add_enum(1, 999);
        grw.add_int32(2, 5);
      }
      gw.add_message(46, grade_buf);
    }

    // Calorie entry without a date -> skipped.
    std::string cal_no_date;
    {
      protozero::pbf_writer cw{cal_no_date};
      cw.add_float(2, 123.0f);
    }

    // Category score with unknown StepsType -> skipped.
    std::string bad_cat;
    {
      protozero::pbf_writer cw{bad_cat};
      cw.add_enum(1, 999);
      cw.add_enum(2, 1);
      cw.add_message(3, std::string());
    }

    protozero::pbf_writer root{bytes};
    root.add_uint32(1, 1);
    root.add_message(2, gd_buf);
    root.add_message(5, bad_cat);
    root.add_message(7, cal_no_date);
  }

  Profile p;
  p.InitAll();
  ASSERT_EQ(
      ProfileStatsProto::Deserialize(p, bytes), ProfileLoadResult_Success);
  EXPECT_EQ(p.sort_order_, SortOrder_Invalid);
  EXPECT_EQ(p.last_difficulty_, Difficulty_Invalid);
  EXPECT_EQ(p.last_course_difficulty_, Difficulty_Invalid);
  EXPECT_EQ(p.last_steps_type_, StepsType_Invalid);
  EXPECT_EQ(p.goal_type_, GoalType_Calories);
  EXPECT_TRUE(p.map_day_to_calories_burned_.empty());
}

TEST_F(ProfileStatsProtoTest, DiskPreferenceTogglePrecedenceAndFallback) {
  const std::string dir = std::string(kTestRoot) + "toggle/";
  FILEMAN->CreateDir(dir);

  Profile xml_profile;
  PopulateRichProfile(xml_profile, false);
  xml_profile.total_sessions_ = 11;

  // Default preference (false) saves Stats.xml.
  PREFSMAN->profile_data_protobuf_.Set(false);
  ASSERT_TRUE(xml_profile.SaveStatsToDir(dir, false));
  EXPECT_TRUE(FILEMAN->IsAFile(dir + STATS_XML));
  EXPECT_FALSE(FILEMAN->IsAFile(dir + STATS_PB));

  // Switching preference to true saves Stats.pb and removes Stats.xml.
  Profile pb_profile;
  PopulateRichProfile(pb_profile, false);
  pb_profile.total_sessions_ = 22;
  PREFSMAN->profile_data_protobuf_.Set(true);
  ASSERT_TRUE(pb_profile.SaveStatsToDir(dir, false));
  EXPECT_TRUE(FILEMAN->IsAFile(dir + STATS_PB));
  EXPECT_FALSE(FILEMAN->IsAFile(dir + STATS_XML));

  // Verify loading reads Stats.pb.
  Profile loaded;
  loaded.InitAll();
  ASSERT_EQ(loaded.LoadStatsFromDir(dir, false), ProfileLoadResult_Success);
  EXPECT_EQ(loaded.total_sessions_, 22);

  // Precedence: if both Stats.pb and Stats.xml exist, Stats.pb wins.
  {
    std::unique_ptr<XNode> xml(xml_profile.SaveStatsXmlCreateNode());
    RageFile f;
    ASSERT_TRUE(f.Open(dir + STATS_XML, RageFile::WRITE));
    ASSERT_TRUE(XmlFileUtil::SaveToFile(xml.get(), f, "", false));
    f.Close();
  }
  ASSERT_TRUE(FILEMAN->IsAFile(dir + STATS_PB));
  ASSERT_TRUE(FILEMAN->IsAFile(dir + STATS_XML));

  loaded.InitAll();
  ASSERT_EQ(loaded.LoadStatsFromDir(dir, false), ProfileLoadResult_Success);
  EXPECT_EQ(loaded.total_sessions_, 22);

  // Fallback: removing Stats.pb falls back to Stats.xml.
  ASSERT_TRUE(FILEMAN->Remove(dir + STATS_PB));
  loaded.InitAll();
  ASSERT_EQ(loaded.LoadStatsFromDir(dir, false), ProfileLoadResult_Success);
  EXPECT_EQ(loaded.total_sessions_, 11);

  // Toggling preference back to false saves Stats.xml and removes Stats.pb.
  PREFSMAN->profile_data_protobuf_.Set(true);
  ASSERT_TRUE(pb_profile.SaveStatsToDir(dir, false));
  ASSERT_TRUE(FILEMAN->IsAFile(dir + STATS_PB));
  PREFSMAN->profile_data_protobuf_.Set(false);
  ASSERT_TRUE(xml_profile.SaveStatsToDir(dir, false));
  EXPECT_TRUE(FILEMAN->IsAFile(dir + STATS_XML));
  EXPECT_FALSE(FILEMAN->IsAFile(dir + STATS_PB));
}

TEST_F(ProfileStatsProtoTest, MoveBackupToDirAndPrefixChange) {
  const std::string from_dir = std::string(kTestRoot) + "backup_from/";
  const std::string to_dir = std::string(kTestRoot) + "backup_to/";
  FILEMAN->CreateDir(from_dir);
  FILEMAN->CreateDir(to_dir);

  // Put a stale Stats.xml and Stats.xml.sig in to_dir.
  Profile old_p;
  PopulateRichProfile(old_p, false);
  old_p.total_sessions_ = 1;
  PREFSMAN->profile_data_protobuf_.Set(false);
  ASSERT_TRUE(old_p.SaveStatsToDir(to_dir, false));
  {
    RageFile sig;
    ASSERT_TRUE(
        sig.Open(to_dir + STATS_XML + SIGNATURE_APPEND, RageFile::WRITE));
    sig.Write("stale_sig");
    sig.Close();
  }

  // Put a fresh Stats.pb in from_dir and move backup to to_dir.
  Profile new_p;
  PopulateRichProfile(new_p, false);
  new_p.total_sessions_ = 99;
  PREFSMAN->profile_data_protobuf_.Set(true);
  ASSERT_TRUE(new_p.SaveStatsToDir(from_dir, false));

  Profile::MoveBackupToDir(from_dir, to_dir);
  EXPECT_TRUE(FILEMAN->IsAFile(to_dir + STATS_PB));
  EXPECT_FALSE(FILEMAN->IsAFile(to_dir + STATS_XML));
  EXPECT_FALSE(FILEMAN->IsAFile(to_dir + STATS_XML + SIGNATURE_APPEND));

  Profile loaded;
  loaded.InitAll();
  ASSERT_EQ(loaded.LoadStatsFromDir(to_dir, false), ProfileLoadResult_Success);
  EXPECT_EQ(loaded.total_sessions_, 99);

  // Reverse direction: moving Stats.xml backup replaces stale Stats.pb and
  // Stats.pb.sig in to_dir.
  {
    RageFile sig;
    ASSERT_TRUE(
        sig.Open(to_dir + STATS_PB + SIGNATURE_APPEND, RageFile::WRITE));
    sig.Write("stale_pb_sig");
    sig.Close();
  }
  Profile xml_backup;
  PopulateRichProfile(xml_backup, false);
  xml_backup.total_sessions_ = 42;
  PREFSMAN->profile_data_protobuf_.Set(false);
  ASSERT_TRUE(xml_backup.SaveStatsToDir(from_dir, false));

  Profile::MoveBackupToDir(from_dir, to_dir);
  EXPECT_TRUE(FILEMAN->IsAFile(to_dir + STATS_XML));
  EXPECT_FALSE(FILEMAN->IsAFile(to_dir + STATS_PB));
  EXPECT_FALSE(FILEMAN->IsAFile(to_dir + STATS_PB + SIGNATURE_APPEND));

  loaded.InitAll();
  ASSERT_EQ(loaded.LoadStatsFromDir(to_dir, false), ProfileLoadResult_Success);
  EXPECT_EQ(loaded.total_sessions_, 42);

  // HandleStatsPrefixChange recognizes prefixed Stats.pb without wiping it.
  const std::string prefix_dir = std::string(kTestRoot) + "prefixed/";
  FILEMAN->CreateDir(prefix_dir);
  PROFILEMAN->SetStatsPrefix("pump_");
  Profile prefixed_src;
  PopulateRichProfile(prefixed_src, false);
  prefixed_src.total_dance_points_ = 77777;
  PREFSMAN->profile_data_protobuf_.Set(true);
  ASSERT_TRUE(prefixed_src.SaveStatsToDir(prefix_dir, false));
  ASSERT_TRUE(FILEMAN->IsAFile(prefix_dir + "pump_" + STATS_PB));

  Profile switched;
  switched.InitAll();
  switched.total_dance_points_ = 1;
  ASSERT_TRUE(switched.HandleStatsPrefixChange(prefix_dir, false));
  EXPECT_EQ(switched.total_dance_points_, 77777);
}

TEST_F(ProfileStatsProtoTest, SignedStatsProtobufAndTamperDetection) {
  CryptManager::GenerateGlobalKeys();

  const std::string dir = std::string(kTestRoot) + "signed/";
  FILEMAN->CreateDir(dir);

  Profile src;
  PopulateRichProfile(src, false);
  PREFSMAN->profile_data_protobuf_.Set(true);
  ASSERT_TRUE(src.SaveStatsToDir(dir, true));
  EXPECT_TRUE(FILEMAN->IsAFile(dir + STATS_PB));
  EXPECT_TRUE(FILEMAN->IsAFile(dir + STATS_PB + SIGNATURE_APPEND));
  EXPECT_TRUE(FILEMAN->IsAFile(dir + DONT_SHARE_SIG));

  // Valid signature loads cleanly.
  Profile loaded;
  loaded.InitAll();
  ASSERT_EQ(loaded.LoadStatsFromDir(dir, true), ProfileLoadResult_Success);
  EXPECT_EQ(loaded.total_sessions_, src.total_sessions_);

  // Tamper 1 byte in Stats.pb -> LoadStatsFromDir rejects as tampered.
  std::string raw;
  {
    RageFile f;
    ASSERT_TRUE(f.Open(dir + STATS_PB, RageFile::READ));
    ASSERT_NE(f.Read(raw), -1);
    f.Close();
  }
  ASSERT_FALSE(raw.empty());
  raw.back() ^= 0x01;
  {
    RageFile f;
    ASSERT_TRUE(f.Open(dir + STATS_PB, RageFile::WRITE));
    ASSERT_EQ(f.Write(raw), static_cast<int>(raw.size()));
    f.Close();
  }

  Profile tampered;
  tampered.InitAll();
  EXPECT_EQ(
      tampered.LoadStatsFromDir(dir, true), ProfileLoadResult_FailedTampered);

  // Switching to XML removes Stats.pb and Stats.pb.sig.
  PREFSMAN->profile_data_protobuf_.Set(false);
  ASSERT_TRUE(src.SaveStatsToDir(dir, true));
  EXPECT_TRUE(FILEMAN->IsAFile(dir + STATS_XML));
  EXPECT_TRUE(FILEMAN->IsAFile(dir + STATS_XML + SIGNATURE_APPEND));
  EXPECT_FALSE(FILEMAN->IsAFile(dir + STATS_PB));
  EXPECT_FALSE(FILEMAN->IsAFile(dir + STATS_PB + SIGNATURE_APPEND));
}

TEST_F(ProfileStatsProtoTest, OversizedStatsProtobufRejectedForPlayer) {
  const std::string dir = std::string(kTestRoot) + "oversized/";
  FILEMAN->CreateDir(dir);
  const std::string vpath = dir + STATS_PB;

  {
    RageFile f;
    ASSERT_TRUE(f.Open(vpath, RageFile::WRITE));
    ASSERT_EQ(f.Write("x"), 1);
    f.Close();
  }

  // Sparse-resize the underlying file to > 100 MB (no disk blocks allocated).
  const std::filesystem::path real_path =
      std::filesystem::path(RageFileManagerUtil::sDirOfExecutable) /
      "unit_test_scratch" / "unit_test_profile_stats_proto" / "oversized" /
      STATS_PB;
  ASSERT_TRUE(std::filesystem::exists(real_path));
  std::filesystem::resize_file(real_path, 100u * 1024u * 1024u + 1u);
  FILEMAN->FlushDirCache(dir);

  Profile player;
  player.InitAll();
  EXPECT_EQ(
      player.LoadStatsFromDir(dir, false), ProfileLoadResult_FailedTampered);
}

}  // namespace
