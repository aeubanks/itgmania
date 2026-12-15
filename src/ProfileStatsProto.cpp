#include "ProfileStatsProto.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <protozero/exception.hpp>
#include <protozero/pbf_reader.hpp>
#include <protozero/pbf_writer.hpp>
#include <protozero/types.hpp>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Bookkeeper.h"
#include "Course.h"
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
#include "Profile.h"
#include "RadarValues.h"
#include "RageUtil.h"
#include "SongManager.h"
#include "SongUtil.h"
#include "StdString.h"
#include "StepsUtil.h"
#include "StyleUtil.h"
#include "ThemeMetric.h"
#include "TrailUtil.h"

extern ThemeMetric<bool> SHOW_COIN_DATA;
extern ThemeMetric<std::string> UNLOCK_AUTH_STRING;

namespace {

constexpr uint32_t kSchemaVersion = 1;
constexpr int kMaxLuaTableDepth = 64;

using protozero::data_view;
using protozero::pbf_reader;
using protozero::pbf_tag_type;
using protozero::pbf_wire_type;
using protozero::pbf_writer;

constexpr uint32_t Varint(pbf_tag_type tag) {
  return protozero::tag_and_type(tag, pbf_wire_type::varint);
}
constexpr uint32_t Bytes(pbf_tag_type tag) {
  return protozero::tag_and_type(tag, pbf_wire_type::length_delimited);
}
constexpr uint32_t Fixed32(pbf_tag_type tag) {
  return protozero::tag_and_type(tag, pbf_wire_type::fixed32);
}
constexpr uint32_t Fixed64(pbf_tag_type tag) {
  return protozero::tag_and_type(tag, pbf_wire_type::fixed64);
}

// Field numbers matching src/ProfileStats.proto.
namespace Field {

namespace Root {
constexpr pbf_tag_type kSchemaVersion = 1;
constexpr pbf_tag_type kGeneralData = 2;
constexpr pbf_tag_type kSongScores = 3;
constexpr pbf_tag_type kCourseScores = 4;
constexpr pbf_tag_type kCategoryScores = 5;
constexpr pbf_tag_type kScreenshots = 6;
constexpr pbf_tag_type kCalorieData = 7;
constexpr pbf_tag_type kCoinData = 8;
}  // namespace Root

namespace DateTimeMsg {
constexpr pbf_tag_type kYear = 1, kMonth = 2, kDay = 3;
constexpr pbf_tag_type kHour = 4, kMinute = 5, kSecond = 6;
}  // namespace DateTimeMsg

namespace SongIDMsg {
constexpr pbf_tag_type kDir = 1;
}  // namespace SongIDMsg

namespace StepsIDMsg {
constexpr pbf_tag_type kStepsType = 1, kDifficulty = 2;
constexpr pbf_tag_type kDescription = 3, kHash = 4;
}  // namespace StepsIDMsg

namespace CourseIDMsg {
constexpr pbf_tag_type kPath = 1, kFullTitle = 2;
}  // namespace CourseIDMsg

namespace TrailIDMsg {
constexpr pbf_tag_type kStepsType = 1, kCourseDifficulty = 2;
}  // namespace TrailIDMsg

namespace StyleIDMsg {
constexpr pbf_tag_type kGame = 1, kStyle = 2;
}  // namespace StyleIDMsg

namespace TapNoteScoresMsg {
constexpr pbf_tag_type kHitMine = 1, kAvoidMine = 2, kCheckpointMiss = 3;
constexpr pbf_tag_type kMiss = 4, kW5 = 5, kW4 = 6, kW3 = 7, kW2 = 8, kW1 = 9;
constexpr pbf_tag_type kCheckpointHit = 10;
}  // namespace TapNoteScoresMsg

namespace HoldNoteScoresMsg {
constexpr pbf_tag_type kLetGo = 1, kHeld = 2, kMissed = 3;
}  // namespace HoldNoteScoresMsg

namespace RadarValuesMsg {
constexpr pbf_tag_type kStream = 1, kVoltage = 2, kAir = 3;
constexpr pbf_tag_type kFreeze = 4, kChaos = 5, kNotes = 6;
constexpr pbf_tag_type kTapsAndHolds = 7, kJumps = 8, kHolds = 9, kMines = 10;
constexpr pbf_tag_type kHands = 11, kRolls = 12, kLifts = 13, kFakes = 14;
}  // namespace RadarValuesMsg

namespace RoutinePlayerDataMsg {
constexpr pbf_tag_type kPlayerNumber = 1, kName = 2, kGrade = 3, kScore = 4;
constexpr pbf_tag_type kPercentDP = 5, kMaxCombo = 6, kPlayerGuid = 7;
constexpr pbf_tag_type kTapNoteScores = 8, kHoldNoteScores = 9;
}  // namespace RoutinePlayerDataMsg

namespace RoutineDataMsg {
constexpr pbf_tag_type kPlayers = 1;
}  // namespace RoutineDataMsg

namespace HighScoreMsg {
constexpr pbf_tag_type kName = 1, kGrade = 2, kScore = 3, kPercentDP = 4;
constexpr pbf_tag_type kSurviveSeconds = 5, kMaxCombo = 6;
constexpr pbf_tag_type kStageAward = 7, kPeakComboAward = 8;
constexpr pbf_tag_type kModifiers = 9, kDateTime = 10;
constexpr pbf_tag_type kPlayerGuid = 11, kMachineGuid = 12, kProductID = 13;
constexpr pbf_tag_type kTapNoteScores = 14, kHoldNoteScores = 15;
constexpr pbf_tag_type kRadarValues = 16, kLifeRemainingSeconds = 17;
constexpr pbf_tag_type kDisqualified = 18, kRoutineData = 19;
}  // namespace HighScoreMsg

namespace HighScoreListMsg {
constexpr pbf_tag_type kNumTimesPlayed = 1, kLastPlayed = 2;
constexpr pbf_tag_type kHighGrade = 3, kHighScores = 4;
}  // namespace HighScoreListMsg

namespace ScreenshotMsg {
constexpr pbf_tag_type kFileName = 1, kMd5 = 2, kHighScore = 3;
}  // namespace ScreenshotMsg

namespace LuaValueMsg {
constexpr pbf_tag_type kStringValue = 1, kNumberValue = 2;
constexpr pbf_tag_type kBoolValue = 3, kTableValue = 4;
}  // namespace LuaValueMsg

namespace LuaTableEntryMsg {
constexpr pbf_tag_type kStringKey = 1, kNumberKey = 2, kValue = 3;
}  // namespace LuaTableEntryMsg

namespace LuaTableMsg {
constexpr pbf_tag_type kEntries = 1;
}  // namespace LuaTableMsg

namespace MapEntryMsg {
constexpr pbf_tag_type kKey = 1, kValue = 2;
}  // namespace MapEntryMsg

namespace UnlockEntryMsg {
constexpr pbf_tag_type kUnlockEntryID = 1, kAuth = 2;
}  // namespace UnlockEntryMsg

namespace CountEntryMsg {
constexpr pbf_tag_type kKey = 1, kCount = 2;
}  // namespace CountEntryMsg

namespace GeneralDataMsg {
constexpr pbf_tag_type kDisplayName = 1, kCharacterID = 2;
constexpr pbf_tag_type kLastUsedHighScoreName = 3, kWeightPounds = 4;
constexpr pbf_tag_type kVoomax = 5, kBirthYear = 6;
constexpr pbf_tag_type kIgnoreStepCountCalories = 7, kIsMale = 8;
constexpr pbf_tag_type kIsMachine = 9, kGuid = 10, kSortOrder = 11;
constexpr pbf_tag_type kLastDifficulty = 12, kLastCourseDifficulty = 13;
constexpr pbf_tag_type kLastStepsType = 14, kLastSong = 15, kLastCourse = 16;
constexpr pbf_tag_type kCurrentCombo = 17, kTotalSessions = 18;
constexpr pbf_tag_type kTotalSessionSeconds = 19, kTotalGameplaySeconds = 20;
constexpr pbf_tag_type kTotalCaloriesBurned = 21, kGoalType = 22;
constexpr pbf_tag_type kGoalCalories = 23, kGoalSeconds = 24;
constexpr pbf_tag_type kLastPlayedMachineGuid = 25, kLastPlayedDate = 26;
constexpr pbf_tag_type kTotalDancePoints = 27;
constexpr pbf_tag_type kNumExtraStagesPassed = 28, kNumExtraStagesFailed = 29;
constexpr pbf_tag_type kNumToasties = 30, kTotalTapsAndHolds = 31;
constexpr pbf_tag_type kTotalJumps = 32, kTotalHolds = 33, kTotalRolls = 34;
constexpr pbf_tag_type kTotalMines = 35, kTotalHands = 36, kTotalLifts = 37;
constexpr pbf_tag_type kNumTotalSongsPlayed = 38, kDefaultModifiers = 39;
constexpr pbf_tag_type kUnlocks = 40, kNumSongsPlayedByPlayMode = 41;
constexpr pbf_tag_type kNumSongsPlayedByStyle = 42;
constexpr pbf_tag_type kNumSongsPlayedByDifficulty = 43;
constexpr pbf_tag_type kNumSongsPlayedByMeter = 44;
constexpr pbf_tag_type kNumStagesPassedByPlayMode = 45;
constexpr pbf_tag_type kNumStagesPassedByGrade = 46, kUserTable = 47;
}  // namespace GeneralDataMsg

namespace StepsScoresEntryMsg {
constexpr pbf_tag_type kSteps = 1, kHighScoreList = 2;
}  // namespace StepsScoresEntryMsg

namespace SongScoresEntryMsg {
constexpr pbf_tag_type kSong = 1, kStepsScores = 2;
}  // namespace SongScoresEntryMsg

namespace TrailScoresEntryMsg {
constexpr pbf_tag_type kTrail = 1, kHighScoreList = 2;
}  // namespace TrailScoresEntryMsg

namespace CourseScoresEntryMsg {
constexpr pbf_tag_type kCourse = 1, kTrailScores = 2;
}  // namespace CourseScoresEntryMsg

namespace CategoryScoreEntryMsg {
constexpr pbf_tag_type kStepsType = 1, kRankingCategory = 2;
constexpr pbf_tag_type kHighScoreList = 3;
}  // namespace CategoryScoreEntryMsg

namespace CalorieEntryMsg {
constexpr pbf_tag_type kDate = 1, kCaloriesBurned = 2;
}  // namespace CalorieEntryMsg

namespace CoinDataMsg {
constexpr pbf_tag_type kLastDays = 1, kLastWeeks = 2;
constexpr pbf_tag_type kDayOfWeek = 3, kHour = 4;
}  // namespace CoinDataMsg

}  // namespace Field

// Enum conversions: exhaustive C++ -> proto switches (no default) so -Wswitch
// flags new enumerators, paired with bounds-checked 1-based lookup tables for
// proto -> C++ decoding.

template <typename EnumT, size_t N>
EnumT LookupProtoEnum(
    int32_t wire, const EnumT (&table)[N], EnumT invalid_val) {
  if (wire >= 1 && wire <= static_cast<int32_t>(N)) {
    return table[wire - 1];
  }
  return invalid_val;
}

int32_t ToProtoSortOrder(SortOrder so) {
  switch (so) {
    case SORT_PREFERRED:
      return 1;
    case SORT_SERIES:
      return 2;
    case SORT_GROUP:
      return 3;
    case SORT_TITLE:
      return 4;
    case SORT_BPM:
      return 5;
    case SORT_POPULARITY:
      return 6;
    case SORT_POPULARITY_P1:
      return 7;
    case SORT_POPULARITY_P2:
      return 8;
    case SORT_TOP_GRADES:
      return 9;
    case SORT_TOP_GRADES_P1:
      return 10;
    case SORT_TOP_GRADES_P2:
      return 11;
    case SORT_RECENT:
      return 12;
    case SORT_RECENT_P1:
      return 13;
    case SORT_RECENT_P2:
      return 14;
    case SORT_ARTIST:
      return 15;
    case SORT_GENRE:
      return 16;
    case SORT_LENGTH:
      return 17;
    case SORT_METER:
      return 18;
    case SORT_BEGINNER_METER:
      return 19;
    case SORT_EASY_METER:
      return 20;
    case SORT_MEDIUM_METER:
      return 21;
    case SORT_HARD_METER:
      return 22;
    case SORT_CHALLENGE_METER:
      return 23;
    case SORT_DOUBLE_EASY_METER:
      return 24;
    case SORT_DOUBLE_MEDIUM_METER:
      return 25;
    case SORT_DOUBLE_HARD_METER:
      return 26;
    case SORT_DOUBLE_CHALLENGE_METER:
      return 27;
    case SORT_MODE_MENU:
      return 28;
    case SORT_ALL_COURSES:
      return 29;
    case SORT_NONSTOP_COURSES:
      return 30;
    case SORT_ONI_COURSES:
      return 31;
    case SORT_ENDLESS_COURSES:
      return 32;
    case SORT_ROULETTE:
      return 33;
    case NUM_SortOrder:
    case SortOrder_Invalid:
      return 0;
  }
  return 0;
}

SortOrder FromProtoSortOrder(int32_t v) {
  static constexpr SortOrder kTable[] = {
      SORT_PREFERRED,
      SORT_SERIES,
      SORT_GROUP,
      SORT_TITLE,
      SORT_BPM,
      SORT_POPULARITY,
      SORT_POPULARITY_P1,
      SORT_POPULARITY_P2,
      SORT_TOP_GRADES,
      SORT_TOP_GRADES_P1,
      SORT_TOP_GRADES_P2,
      SORT_RECENT,
      SORT_RECENT_P1,
      SORT_RECENT_P2,
      SORT_ARTIST,
      SORT_GENRE,
      SORT_LENGTH,
      SORT_METER,
      SORT_BEGINNER_METER,
      SORT_EASY_METER,
      SORT_MEDIUM_METER,
      SORT_HARD_METER,
      SORT_CHALLENGE_METER,
      SORT_DOUBLE_EASY_METER,
      SORT_DOUBLE_MEDIUM_METER,
      SORT_DOUBLE_HARD_METER,
      SORT_DOUBLE_CHALLENGE_METER,
      SORT_MODE_MENU,
      SORT_ALL_COURSES,
      SORT_NONSTOP_COURSES,
      SORT_ONI_COURSES,
      SORT_ENDLESS_COURSES,
      SORT_ROULETTE,
  };
  static_assert(std::size(kTable) == NUM_SortOrder);
  return LookupProtoEnum(v, kTable, SortOrder_Invalid);
}

int32_t ToProtoDifficulty(Difficulty dc) {
  switch (dc) {
    case Difficulty_Beginner:
      return 1;
    case Difficulty_Easy:
      return 2;
    case Difficulty_Medium:
      return 3;
    case Difficulty_Hard:
      return 4;
    case Difficulty_Challenge:
      return 5;
    case Difficulty_Edit:
      return 6;
    case NUM_Difficulty:
    case Difficulty_Invalid:
      return 0;
  }
  return 0;
}

Difficulty FromProtoDifficulty(int32_t v) {
  static constexpr Difficulty kTable[] = {
      Difficulty_Beginner, Difficulty_Easy,      Difficulty_Medium,
      Difficulty_Hard,     Difficulty_Challenge, Difficulty_Edit,
  };
  static_assert(std::size(kTable) == NUM_Difficulty);
  return LookupProtoEnum(v, kTable, Difficulty_Invalid);
}

int32_t ToProtoStepsType(StepsType st) {
  switch (st) {
    case StepsType_dance_single:
      return 1;
    case StepsType_dance_double:
      return 2;
    case StepsType_dance_couple:
      return 3;
    case StepsType_dance_solo:
      return 4;
    case StepsType_dance_threepanel:
      return 5;
    case StepsType_dance_routine:
      return 6;
    case StepsType_pump_single:
      return 7;
    case StepsType_pump_halfdouble:
      return 8;
    case StepsType_pump_double:
      return 9;
    case StepsType_pump_couple:
      return 10;
    case StepsType_pump_routine:
      return 11;
    case StepsType_techno_single4:
      return 12;
    case StepsType_techno_single5:
      return 13;
    case StepsType_techno_single8:
      return 14;
    case StepsType_techno_double4:
      return 15;
    case StepsType_techno_double5:
      return 16;
    case StepsType_techno_double8:
      return 17;
    case StepsType_lights_cabinet:
      return 18;
    case NUM_StepsType:
    case StepsType_Invalid:
      return 0;
  }
  return 0;
}

StepsType FromProtoStepsType(int32_t v) {
  static constexpr StepsType kTable[] = {
      StepsType_dance_single,     StepsType_dance_double,
      StepsType_dance_couple,     StepsType_dance_solo,
      StepsType_dance_threepanel, StepsType_dance_routine,
      StepsType_pump_single,      StepsType_pump_halfdouble,
      StepsType_pump_double,      StepsType_pump_couple,
      StepsType_pump_routine,     StepsType_techno_single4,
      StepsType_techno_single5,   StepsType_techno_single8,
      StepsType_techno_double4,   StepsType_techno_double5,
      StepsType_techno_double8,   StepsType_lights_cabinet,
  };
  static_assert(std::size(kTable) == NUM_StepsType);
  return LookupProtoEnum(v, kTable, StepsType_Invalid);
}

int32_t ToProtoGoalType(GoalType gt) {
  switch (gt) {
    case GoalType_Calories:
      return 1;
    case GoalType_Time:
      return 2;
    case GoalType_None:
      return 3;
    case NUM_GoalType:
    case GoalType_Invalid:
      return 0;
  }
  return 0;
}

GoalType FromProtoGoalType(int32_t v) {
  static constexpr GoalType kTable[] = {
      GoalType_Calories,
      GoalType_Time,
      GoalType_None,
  };
  static_assert(std::size(kTable) == NUM_GoalType);
  return LookupProtoEnum(v, kTable, GoalType_Invalid);
}

int32_t ToProtoPlayMode(PlayMode pm) {
  switch (pm) {
    case PLAY_MODE_REGULAR:
      return 1;
    case PLAY_MODE_NONSTOP:
      return 2;
    case PLAY_MODE_ONI:
      return 3;
    case PLAY_MODE_ENDLESS:
      return 4;
    case PLAY_MODE_BATTLE:
      return 5;
    case PLAY_MODE_RAVE:
      return 6;
    case NUM_PlayMode:
    case PlayMode_Invalid:
      return 0;
  }
  return 0;
}

PlayMode FromProtoPlayMode(int32_t v) {
  static constexpr PlayMode kTable[] = {
      PLAY_MODE_REGULAR, PLAY_MODE_NONSTOP, PLAY_MODE_ONI,
      PLAY_MODE_ENDLESS, PLAY_MODE_BATTLE,  PLAY_MODE_RAVE,
  };
  static_assert(std::size(kTable) == NUM_PlayMode);
  return LookupProtoEnum(v, kTable, PlayMode_Invalid);
}

int32_t ToProtoGrade(Grade g) {
  switch (g) {
    case Grade_Tier01:
      return 1;
    case Grade_Tier02:
      return 2;
    case Grade_Tier03:
      return 3;
    case Grade_Tier04:
      return 4;
    case Grade_Tier05:
      return 5;
    case Grade_Tier06:
      return 6;
    case Grade_Tier07:
      return 7;
    case Grade_Tier08:
      return 8;
    case Grade_Tier09:
      return 9;
    case Grade_Tier10:
      return 10;
    case Grade_Tier11:
      return 11;
    case Grade_Tier12:
      return 12;
    case Grade_Tier13:
      return 13;
    case Grade_Tier14:
      return 14;
    case Grade_Tier15:
      return 15;
    case Grade_Tier16:
      return 16;
    case Grade_Tier17:
      return 17;
    case Grade_Tier18:
      return 18;
    case Grade_Tier19:
      return 19;
    case Grade_Tier20:
      return 20;
    case Grade_Failed:
      return 21;
    case NUM_Grade:
    case Grade_Invalid:
      return 0;
  }
  return 0;
}

Grade FromProtoGrade(int32_t v) {
  static constexpr Grade kTable[] = {
      Grade_Tier01, Grade_Tier02, Grade_Tier03, Grade_Tier04, Grade_Tier05,
      Grade_Tier06, Grade_Tier07, Grade_Tier08, Grade_Tier09, Grade_Tier10,
      Grade_Tier11, Grade_Tier12, Grade_Tier13, Grade_Tier14, Grade_Tier15,
      Grade_Tier16, Grade_Tier17, Grade_Tier18, Grade_Tier19, Grade_Tier20,
      Grade_Failed,
  };
  static_assert(std::size(kTable) == NUM_Grade);
  return LookupProtoEnum(v, kTable, Grade_NoData);
}

int32_t ToProtoRankingCategory(RankingCategory rc) {
  switch (rc) {
    case RANKING_A:
      return 1;
    case RANKING_B:
      return 2;
    case RANKING_C:
      return 3;
    case RANKING_D:
      return 4;
    case NUM_RankingCategory:
    case RankingCategory_Invalid:
      return 0;
  }
  return 0;
}

RankingCategory FromProtoRankingCategory(int32_t v) {
  static constexpr RankingCategory kTable[] = {
      RANKING_A,
      RANKING_B,
      RANKING_C,
      RANKING_D,
  };
  static_assert(std::size(kTable) == NUM_RankingCategory);
  return LookupProtoEnum(v, kTable, RankingCategory_Invalid);
}

int32_t ToProtoStageAward(StageAward sa) {
  switch (sa) {
    case StageAward_FullComboW3:
      return 1;
    case StageAward_SingleDigitW3:
      return 2;
    case StageAward_OneW3:
      return 3;
    case StageAward_FullComboW2:
      return 4;
    case StageAward_SingleDigitW2:
      return 5;
    case StageAward_OneW2:
      return 6;
    case StageAward_FullComboW1:
      return 7;
    case StageAward_80PercentW3:
      return 8;
    case StageAward_90PercentW3:
      return 9;
    case StageAward_100PercentW3:
      return 10;
    case NUM_StageAward:
    case StageAward_Invalid:
      return 0;
  }
  return 0;
}

StageAward FromProtoStageAward(int32_t v) {
  static constexpr StageAward kTable[] = {
      StageAward_FullComboW3,  StageAward_SingleDigitW3, StageAward_OneW3,
      StageAward_FullComboW2,  StageAward_SingleDigitW2, StageAward_OneW2,
      StageAward_FullComboW1,  StageAward_80PercentW3,   StageAward_90PercentW3,
      StageAward_100PercentW3,
  };
  static_assert(std::size(kTable) == NUM_StageAward);
  return LookupProtoEnum(v, kTable, StageAward_Invalid);
}

int32_t ToProtoPeakComboAward(PeakComboAward pca) {
  switch (pca) {
    case PeakComboAward_1000:
      return 1;
    case PeakComboAward_2000:
      return 2;
    case PeakComboAward_3000:
      return 3;
    case PeakComboAward_4000:
      return 4;
    case PeakComboAward_5000:
      return 5;
    case PeakComboAward_6000:
      return 6;
    case PeakComboAward_7000:
      return 7;
    case PeakComboAward_8000:
      return 8;
    case PeakComboAward_9000:
      return 9;
    case PeakComboAward_10000:
      return 10;
    case NUM_PeakComboAward:
    case PeakComboAward_Invalid:
      return 0;
  }
  return 0;
}

PeakComboAward FromProtoPeakComboAward(int32_t v) {
  static constexpr PeakComboAward kTable[] = {
      PeakComboAward_1000,  PeakComboAward_2000, PeakComboAward_3000,
      PeakComboAward_4000,  PeakComboAward_5000, PeakComboAward_6000,
      PeakComboAward_7000,  PeakComboAward_8000, PeakComboAward_9000,
      PeakComboAward_10000,
  };
  static_assert(std::size(kTable) == NUM_PeakComboAward);
  return LookupProtoEnum(v, kTable, PeakComboAward_Invalid);
}

int32_t ToProtoPlayerNumber(PlayerNumber pn) {
  switch (pn) {
    case PLAYER_1:
      return 1;
    case PLAYER_2:
      return 2;
    case NUM_PlayerNumber:
    case PlayerNumber_Invalid:
      return 0;
  }
  return 0;
}

PlayerNumber FromProtoPlayerNumber(int32_t v) {
  static constexpr PlayerNumber kTable[] = {PLAYER_1, PLAYER_2};
  static_assert(std::size(kTable) == NUM_PlayerNumber);
  return LookupProtoEnum(v, kTable, PlayerNumber_Invalid);
}

// Reusable scratch buffers so every nested submessage is encoded into a
// pre-allocated buffer and appended with add_message(), avoiding O(N) shifts
// inside protozero::pbf_writer on large outputs.
struct ScratchBuffers {
  std::string entry_buf;
  std::string child_buf;
  std::string hsl_buf;
  std::string hs_buf;
  std::string routine_buf;
  std::string routine_player_buf;
  std::string leaf_buf;
};

struct RadarWriteConfig {
  bool write_simple;
  bool write_complex;
};

// --- Encoding helpers ---

void AddStringIfNonEmpty(
    pbf_writer& w, pbf_tag_type tag, const std::string& s) {
  if (!s.empty()) {
    w.add_string(tag, s);
  }
}

void AddInt32IfNonZero(pbf_writer& w, pbf_tag_type tag, int32_t v) {
  if (v != 0) {
    w.add_int32(tag, v);
  }
}

void AddUInt32IfNonZero(pbf_writer& w, pbf_tag_type tag, uint32_t v) {
  if (v != 0) {
    w.add_uint32(tag, v);
  }
}

void AddFloatIfNonZero(pbf_writer& w, pbf_tag_type tag, float v) {
  if (v != 0.0f) {
    w.add_float(tag, v);
  }
}

void AddBoolIfTrue(pbf_writer& w, pbf_tag_type tag, bool v) {
  if (v) {
    w.add_bool(tag, true);
  }
}

void AddEnumIfNonZero(pbf_writer& w, pbf_tag_type tag, int32_t v) {
  if (v != 0) {
    w.add_enum(tag, v);
  }
}

void WriteDateTime(
    pbf_writer& parent, pbf_tag_type tag, const DateTime& dt,
    std::string& scratch) {
  if (dt == DateTime()) {
    return;
  }
  namespace F = Field::DateTimeMsg;
  scratch.clear();
  pbf_writer w{scratch};
  AddInt32IfNonZero(w, F::kYear, dt.tm_year_ + 1900);
  AddUInt32IfNonZero(w, F::kMonth, static_cast<uint32_t>(dt.tm_mon_ + 1));
  AddUInt32IfNonZero(w, F::kDay, static_cast<uint32_t>(dt.tm_mday_));
  AddUInt32IfNonZero(w, F::kHour, static_cast<uint32_t>(dt.tm_hour_));
  AddUInt32IfNonZero(w, F::kMinute, static_cast<uint32_t>(dt.tm_min_));
  AddUInt32IfNonZero(w, F::kSecond, static_cast<uint32_t>(dt.tm_sec_));
  parent.add_message(tag, scratch);
}

void WriteSongID(
    pbf_writer& parent, pbf_tag_type tag, const SongID& id,
    std::string& scratch) {
  scratch.clear();
  pbf_writer w{scratch};
  AddStringIfNonEmpty(w, Field::SongIDMsg::kDir, id.ToString());
  parent.add_message(tag, scratch);
}

void WriteStepsID(
    pbf_writer& parent, pbf_tag_type tag, const StepsID& id,
    std::string& scratch) {
  namespace F = Field::StepsIDMsg;
  scratch.clear();
  pbf_writer w{scratch};
  AddEnumIfNonZero(w, F::kStepsType, ToProtoStepsType(id.GetStepsType()));
  AddEnumIfNonZero(w, F::kDifficulty, ToProtoDifficulty(id.GetDifficulty()));
  if (id.GetDifficulty() == Difficulty_Edit) {
    AddStringIfNonEmpty(w, F::kDescription, id.GetDescription());
    AddUInt32IfNonZero(w, F::kHash, id.GetHash());
  }
  parent.add_message(tag, scratch);
}

void WriteCourseID(
    pbf_writer& parent, pbf_tag_type tag, const CourseID& id,
    std::string& scratch) {
  namespace F = Field::CourseIDMsg;
  scratch.clear();
  pbf_writer w{scratch};
  AddStringIfNonEmpty(w, F::kPath, id.GetPath());
  AddStringIfNonEmpty(w, F::kFullTitle, id.GetFullTitle());
  parent.add_message(tag, scratch);
}

void WriteTrailID(
    pbf_writer& parent, pbf_tag_type tag, const TrailID& id,
    std::string& scratch) {
  namespace F = Field::TrailIDMsg;
  scratch.clear();
  pbf_writer w{scratch};
  AddEnumIfNonZero(w, F::kStepsType, ToProtoStepsType(id.GetStepsType()));
  AddEnumIfNonZero(
      w, F::kCourseDifficulty, ToProtoDifficulty(id.GetCourseDifficulty()));
  parent.add_message(tag, scratch);
}

void WriteStyleID(
    pbf_writer& parent, pbf_tag_type tag, const StyleID& id,
    std::string& scratch) {
  namespace F = Field::StyleIDMsg;
  scratch.clear();
  pbf_writer w{scratch};
  AddStringIfNonEmpty(w, F::kGame, id.GetGame());
  AddStringIfNonEmpty(w, F::kStyle, id.GetStyle());
  parent.add_message(tag, scratch);
}

template <typename Getter>
void WriteTapNoteScores(
    pbf_writer& parent, pbf_tag_type tag, Getter&& get_tns,
    std::string& scratch) {
  namespace F = Field::TapNoteScoresMsg;
  scratch.clear();
  pbf_writer w{scratch};
  AddInt32IfNonZero(w, F::kHitMine, get_tns(TNS_HitMine));
  AddInt32IfNonZero(w, F::kAvoidMine, get_tns(TNS_AvoidMine));
  AddInt32IfNonZero(w, F::kCheckpointMiss, get_tns(TNS_CheckpointMiss));
  AddInt32IfNonZero(w, F::kMiss, get_tns(TNS_Miss));
  AddInt32IfNonZero(w, F::kW5, get_tns(TNS_W5));
  AddInt32IfNonZero(w, F::kW4, get_tns(TNS_W4));
  AddInt32IfNonZero(w, F::kW3, get_tns(TNS_W3));
  AddInt32IfNonZero(w, F::kW2, get_tns(TNS_W2));
  AddInt32IfNonZero(w, F::kW1, get_tns(TNS_W1));
  AddInt32IfNonZero(w, F::kCheckpointHit, get_tns(TNS_CheckpointHit));
  if (!scratch.empty()) {
    parent.add_message(tag, scratch);
  }
}

template <typename Getter>
void WriteHoldNoteScores(
    pbf_writer& parent, pbf_tag_type tag, Getter&& get_hns,
    std::string& scratch) {
  namespace F = Field::HoldNoteScoresMsg;
  scratch.clear();
  pbf_writer w{scratch};
  AddInt32IfNonZero(w, F::kLetGo, get_hns(HNS_LetGo));
  AddInt32IfNonZero(w, F::kHeld, get_hns(HNS_Held));
  AddInt32IfNonZero(w, F::kMissed, get_hns(HNS_Missed));
  if (!scratch.empty()) {
    parent.add_message(tag, scratch);
  }
}

void WriteRadarValues(
    pbf_writer& parent, pbf_tag_type tag, const RadarValues& rv,
    RadarWriteConfig cfg, std::string& scratch) {
  namespace F = Field::RadarValuesMsg;
  scratch.clear();
  pbf_writer w{scratch};
  if (cfg.write_complex) {
    AddFloatIfNonZero(w, F::kStream, rv[RadarCategory_Stream]);
    AddFloatIfNonZero(w, F::kVoltage, rv[RadarCategory_Voltage]);
    AddFloatIfNonZero(w, F::kAir, rv[RadarCategory_Air]);
    AddFloatIfNonZero(w, F::kFreeze, rv[RadarCategory_Freeze]);
    AddFloatIfNonZero(w, F::kChaos, rv[RadarCategory_Chaos]);
    AddFloatIfNonZero(w, F::kNotes, rv[RadarCategory_Notes]);
  }
  if (cfg.write_simple) {
    auto write_simple = [&](pbf_tag_type field, RadarCategory rc) {
      const int32_t v = static_cast<int32_t>(rv[rc]);
      if (v != 0) {
        w.add_sint32(field, v);
      }
    };
    write_simple(F::kTapsAndHolds, RadarCategory_TapsAndHolds);
    write_simple(F::kJumps, RadarCategory_Jumps);
    write_simple(F::kHolds, RadarCategory_Holds);
    write_simple(F::kMines, RadarCategory_Mines);
    write_simple(F::kHands, RadarCategory_Hands);
    write_simple(F::kRolls, RadarCategory_Rolls);
    write_simple(F::kLifts, RadarCategory_Lifts);
    write_simple(F::kFakes, RadarCategory_Fakes);
  }
  // Always emit the submessage even if empty so decode calls Zero() (matching
  // XML <RadarValues/>) instead of leaving MakeUnknown().
  parent.add_message(tag, scratch);
}

void WriteHighScore(
    pbf_writer& parent, pbf_tag_type tag, const HighScore& hs,
    RadarWriteConfig radar_cfg, ScratchBuffers& scratch) {
  namespace F = Field::HighScoreMsg;
  scratch.hs_buf.clear();
  pbf_writer w{scratch.hs_buf};

  const std::string name = hs.GetName();
  if (!IsRankingToFillIn(name)) {
    AddStringIfNonEmpty(w, F::kName, name);
  }
  AddEnumIfNonZero(w, F::kGrade, ToProtoGrade(hs.GetGrade()));
  AddUInt32IfNonZero(w, F::kScore, hs.GetScore());
  AddFloatIfNonZero(w, F::kPercentDP, hs.GetPercentDP());
  AddFloatIfNonZero(w, F::kSurviveSeconds, hs.GetSurviveSeconds());
  AddUInt32IfNonZero(w, F::kMaxCombo, hs.GetMaxCombo());
  AddEnumIfNonZero(w, F::kStageAward, ToProtoStageAward(hs.GetStageAward()));
  AddEnumIfNonZero(
      w, F::kPeakComboAward, ToProtoPeakComboAward(hs.GetPeakComboAward()));
  AddStringIfNonEmpty(w, F::kModifiers, hs.GetModifiers());
  WriteDateTime(w, F::kDateTime, hs.GetDateTime(), scratch.leaf_buf);
  AddStringIfNonEmpty(w, F::kPlayerGuid, hs.GetPlayerGuid());
  AddStringIfNonEmpty(w, F::kMachineGuid, hs.GetMachineGuid());
  AddInt32IfNonZero(w, F::kProductID, hs.GetProductID());
  WriteTapNoteScores(
      w, F::kTapNoteScores,
      [&](TapNoteScore tns) { return hs.GetTapNoteScore(tns); },
      scratch.leaf_buf);
  WriteHoldNoteScores(
      w, F::kHoldNoteScores,
      [&](HoldNoteScore hns) { return hs.GetHoldNoteScore(hns); },
      scratch.leaf_buf);
  WriteRadarValues(
      w, F::kRadarValues, hs.GetRadarValues(), radar_cfg, scratch.leaf_buf);
  AddFloatIfNonZero(w, F::kLifeRemainingSeconds, hs.GetLifeRemainingSeconds());
  AddBoolIfTrue(w, F::kDisqualified, hs.GetDisqualified());

  if (hs.IsRoutine()) {
    namespace RF = Field::RoutinePlayerDataMsg;
    scratch.routine_buf.clear();
    pbf_writer rw{scratch.routine_buf};
    FOREACH_PlayerNumber(pn) {
      scratch.routine_player_buf.clear();
      pbf_writer pw{scratch.routine_player_buf};
      AddEnumIfNonZero(pw, RF::kPlayerNumber, ToProtoPlayerNumber(pn));
      AddStringIfNonEmpty(pw, RF::kName, hs.GetPlayerName(pn));
      AddEnumIfNonZero(pw, RF::kGrade, ToProtoGrade(hs.GetPlayerGrade(pn)));
      AddUInt32IfNonZero(pw, RF::kScore, hs.GetPlayerScore(pn));
      AddFloatIfNonZero(pw, RF::kPercentDP, hs.GetPlayerPercentDP(pn));
      AddUInt32IfNonZero(pw, RF::kMaxCombo, hs.GetPlayerMaxCombo(pn));
      AddStringIfNonEmpty(pw, RF::kPlayerGuid, hs.GetPlayerGuid(pn));
      WriteTapNoteScores(
          pw, RF::kTapNoteScores,
          [&](TapNoteScore tns) { return hs.GetPlayerTapNoteScore(pn, tns); },
          scratch.leaf_buf);
      WriteHoldNoteScores(
          pw, RF::kHoldNoteScores,
          [&](HoldNoteScore hns) { return hs.GetPlayerHoldNoteScore(pn, hns); },
          scratch.leaf_buf);
      rw.add_message(
          Field::RoutineDataMsg::kPlayers, scratch.routine_player_buf);
    }
    w.add_message(F::kRoutineData, scratch.routine_buf);
  }

  parent.add_message(tag, scratch.hs_buf);
}

void WriteHighScoreList(
    pbf_writer& parent, pbf_tag_type tag, const HighScoreList& hsl,
    RadarWriteConfig radar_cfg, ScratchBuffers& scratch) {
  namespace F = Field::HighScoreListMsg;
  scratch.hsl_buf.clear();
  pbf_writer w{scratch.hsl_buf};

  const int num_played = hsl.GetNumTimesPlayed();
  AddInt32IfNonZero(w, F::kNumTimesPlayed, num_played);
  if (num_played > 0) {
    WriteDateTime(w, F::kLastPlayed, hsl.GetLastPlayed(), scratch.leaf_buf);
  }
  if (hsl.high_grade_ != Grade_NoData) {
    AddEnumIfNonZero(w, F::kHighGrade, ToProtoGrade(hsl.high_grade_));
  }
  for (const HighScore& hs : hsl.high_scores_) {
    WriteHighScore(w, F::kHighScores, hs, radar_cfg, scratch);
  }
  parent.add_message(tag, scratch.hsl_buf);
}

struct LuaGuard {
  Lua* L;
  int saved_top;

  LuaGuard() : L(LUA->Get()), saved_top(lua_gettop(L)) {}
  ~LuaGuard() {
    lua_settop(L, saved_top);
    LUA->Release(L);
  }
  LuaGuard(const LuaGuard&) = delete;
  LuaGuard& operator=(const LuaGuard&) = delete;
};

void EncodeLuaTableRecursive(
    lua_State* L, int table_index, std::string& out,
    std::unordered_set<const void*>& visited, int depth) {
  if (depth > kMaxLuaTableDepth || !lua_istable(L, table_index) ||
      !lua_checkstack(L, 4)) {
    return;
  }
  const int abs_index =
      (table_index < 0) ? (lua_gettop(L) + table_index + 1) : table_index;
  const void* table_ptr = lua_topointer(L, abs_index);
  if (table_ptr == nullptr || !visited.insert(table_ptr).second) {
    return;
  }

  pbf_writer table_writer{out};
  std::string entry_buf;
  std::string value_buf;
  std::string nested_buf;

  lua_pushnil(L);
  while (lua_next(L, abs_index) != 0) {
    const int key_type = lua_type(L, -2);
    const int val_type = lua_type(L, -1);

    const bool valid_key = (key_type == LUA_TSTRING || key_type == LUA_TNUMBER);
    bool valid_val = false;
    value_buf.clear();

    if (valid_key) {
      namespace VF = Field::LuaValueMsg;
      pbf_writer vw{value_buf};
      switch (val_type) {
        case LUA_TSTRING: {
          size_t len = 0;
          const char* s = lua_tolstring(L, -1, &len);
          vw.add_string(VF::kStringValue, s, len);
          valid_val = true;
          break;
        }
        case LUA_TNUMBER:
          vw.add_double(VF::kNumberValue, lua_tonumber(L, -1));
          valid_val = true;
          break;
        case LUA_TBOOLEAN:
          vw.add_bool(VF::kBoolValue, lua_toboolean(L, -1) != 0);
          valid_val = true;
          break;
        case LUA_TTABLE: {
          const void* child_ptr = lua_topointer(L, -1);
          if (child_ptr != nullptr &&
              visited.find(child_ptr) == visited.end() &&
              depth < kMaxLuaTableDepth) {
            nested_buf.clear();
            EncodeLuaTableRecursive(L, -1, nested_buf, visited, depth + 1);
            vw.add_message(VF::kTableValue, nested_buf);
            valid_val = true;
          }
          break;
        }
        default:
          break;
      }
    }

    if (valid_key && valid_val) {
      namespace EF = Field::LuaTableEntryMsg;
      entry_buf.clear();
      pbf_writer ew{entry_buf};
      if (key_type == LUA_TSTRING) {
        size_t len = 0;
        const char* s = lua_tolstring(L, -2, &len);
        ew.add_string(EF::kStringKey, s, len);
      } else {
        ew.add_double(EF::kNumberKey, lua_tonumber(L, -2));
      }
      ew.add_message(EF::kValue, value_buf);
      table_writer.add_message(Field::LuaTableMsg::kEntries, entry_buf);
    }

    lua_pop(L, 1);  // Pop value, keep key for lua_next.
  }

  visited.erase(table_ptr);
}

void WriteEnumCount(
    pbf_writer& parent, pbf_tag_type parent_tag, int32_t proto_enum, int count,
    std::string& scratch) {
  if (count == 0) {
    return;
  }
  scratch.clear();
  pbf_writer ew{scratch};
  ew.add_enum(Field::CountEntryMsg::kKey, proto_enum);
  ew.add_int32(Field::CountEntryMsg::kCount, count);
  parent.add_message(parent_tag, scratch);
}

void WriteGeneralData(
    pbf_writer& root, const Profile& profile, ScratchBuffers& scratch) {
  namespace F = Field::GeneralDataMsg;
  scratch.entry_buf.clear();
  pbf_writer w{scratch.entry_buf};

  // Editable data (matches Profile::SaveGeneralDataCreateNode).
  AddStringIfNonEmpty(
      w, F::kDisplayName, profile.GetDisplayNameOrHighScoreName());
  AddStringIfNonEmpty(w, F::kCharacterID, profile.character_id_);
  AddStringIfNonEmpty(
      w, F::kLastUsedHighScoreName, profile.last_used_high_score_name_);
  AddInt32IfNonZero(w, F::kWeightPounds, profile.weight_pounds_);
  AddFloatIfNonZero(w, F::kVoomax, profile.voomax_);
  AddInt32IfNonZero(w, F::kBirthYear, profile.birth_year_);
  AddBoolIfTrue(
      w, F::kIgnoreStepCountCalories, profile.ignore_step_count_calories_);
  AddBoolIfTrue(w, F::kIsMale, profile.is_male_);
  AddBoolIfTrue(w, F::kIsMachine, profile.IsMachine());

  AddStringIfNonEmpty(w, F::kGuid, profile.guid_);
  AddEnumIfNonZero(w, F::kSortOrder, ToProtoSortOrder(profile.sort_order_));
  AddEnumIfNonZero(
      w, F::kLastDifficulty, ToProtoDifficulty(profile.last_difficulty_));
  AddEnumIfNonZero(
      w, F::kLastCourseDifficulty,
      ToProtoDifficulty(profile.last_course_difficulty_));
  AddEnumIfNonZero(
      w, F::kLastStepsType, ToProtoStepsType(profile.last_steps_type_));
  if (!profile.last_song_.ToString().empty()) {
    WriteSongID(w, F::kLastSong, profile.last_song_, scratch.leaf_buf);
  }
  if (!profile.last_course_.GetPath().empty() ||
      !profile.last_course_.GetFullTitle().empty()) {
    WriteCourseID(w, F::kLastCourse, profile.last_course_, scratch.leaf_buf);
  }

  AddInt32IfNonZero(w, F::kCurrentCombo, profile.current_combo_);
  AddInt32IfNonZero(w, F::kTotalSessions, profile.total_sessions_);
  AddInt32IfNonZero(w, F::kTotalSessionSeconds, profile.total_session_seconds_);
  AddInt32IfNonZero(
      w, F::kTotalGameplaySeconds, profile.total_gameplay_seconds_);
  AddFloatIfNonZero(w, F::kTotalCaloriesBurned, profile.total_calories_burned_);
  AddEnumIfNonZero(w, F::kGoalType, ToProtoGoalType(profile.goal_type_));
  AddInt32IfNonZero(w, F::kGoalCalories, profile.goal_calories_);
  AddInt32IfNonZero(w, F::kGoalSeconds, profile.goal_seconds_);
  AddStringIfNonEmpty(
      w, F::kLastPlayedMachineGuid, profile.last_played_machine_guid_);
  WriteDateTime(
      w, F::kLastPlayedDate, profile.last_played_date_, scratch.leaf_buf);
  AddInt32IfNonZero(w, F::kTotalDancePoints, profile.total_dance_points_);
  AddInt32IfNonZero(
      w, F::kNumExtraStagesPassed, profile.num_extra_stages_passed_);
  AddInt32IfNonZero(
      w, F::kNumExtraStagesFailed, profile.num_extra_stages_failed_);
  AddInt32IfNonZero(w, F::kNumToasties, profile.num_toasties_);
  AddInt32IfNonZero(w, F::kTotalTapsAndHolds, profile.total_taps_and_holds_);
  AddInt32IfNonZero(w, F::kTotalJumps, profile.total_jumps_);
  AddInt32IfNonZero(w, F::kTotalHolds, profile.total_holds_);
  AddInt32IfNonZero(w, F::kTotalRolls, profile.total_rolls_);
  AddInt32IfNonZero(w, F::kTotalMines, profile.total_mines_);
  AddInt32IfNonZero(w, F::kTotalHands, profile.total_hands_);
  AddInt32IfNonZero(w, F::kTotalLifts, profile.total_lifts_);
  AddInt32IfNonZero(
      w, F::kNumTotalSongsPlayed, profile.num_total_songs_played_);

  for (const auto& [game, mods] : profile.default_modifiers_) {
    scratch.child_buf.clear();
    pbf_writer ew{scratch.child_buf};
    AddStringIfNonEmpty(ew, Field::MapEntryMsg::kKey, game);
    AddStringIfNonEmpty(ew, Field::MapEntryMsg::kValue, mods);
    w.add_message(F::kDefaultModifiers, scratch.child_buf);
  }

  const std::string unlock_auth_secret = UNLOCK_AUTH_STRING.GetValue();
  for (const std::string& unlock_entry : profile.unlocked_entry_ids_) {
    scratch.child_buf.clear();
    pbf_writer ew{scratch.child_buf};
    ew.add_string(Field::UnlockEntryMsg::kUnlockEntryID, unlock_entry);
    if (!unlock_auth_secret.empty()) {
      const std::string unlock_auth = BinaryToHex(
          CryptManager::GetMD5ForString(unlock_entry + unlock_auth_secret));
      ew.add_string(Field::UnlockEntryMsg::kAuth, unlock_auth);
    }
    w.add_message(F::kUnlocks, scratch.child_buf);
  }

  FOREACH_ENUM(PlayMode, pm) {
    WriteEnumCount(
        w, F::kNumSongsPlayedByPlayMode, ToProtoPlayMode(pm),
        profile.num_songs_played_by_play_mode_[pm], scratch.child_buf);
  }

  for (const auto& [style_id, count] : profile.num_songs_played_by_style_) {
    scratch.child_buf.clear();
    pbf_writer ew{scratch.child_buf};
    WriteStyleID(ew, Field::CountEntryMsg::kKey, style_id, scratch.leaf_buf);
    AddInt32IfNonZero(ew, Field::CountEntryMsg::kCount, count);
    w.add_message(F::kNumSongsPlayedByStyle, scratch.child_buf);
  }

  FOREACH_ENUM(Difficulty, dc) {
    WriteEnumCount(
        w, F::kNumSongsPlayedByDifficulty, ToProtoDifficulty(dc),
        profile.num_songs_played_by_difficulty_[dc], scratch.child_buf);
  }

  for (int i = 0; i < MAX_METER + 1; ++i) {
    const int count = profile.num_songs_played_by_meter_[i];
    if (count == 0) {
      continue;
    }
    scratch.child_buf.clear();
    pbf_writer ew{scratch.child_buf};
    AddInt32IfNonZero(ew, Field::CountEntryMsg::kKey, i);
    ew.add_int32(Field::CountEntryMsg::kCount, count);
    w.add_message(F::kNumSongsPlayedByMeter, scratch.child_buf);
  }

  FOREACH_ENUM(PlayMode, pm) {
    WriteEnumCount(
        w, F::kNumStagesPassedByPlayMode, ToProtoPlayMode(pm),
        profile.num_stages_passed_by_play_mode_[pm], scratch.child_buf);
  }

  FOREACH_ENUM(Grade, g) {
    WriteEnumCount(
        w, F::kNumStagesPassedByGrade, ToProtoGrade(g),
        profile.num_stages_passed_by_grade_[g], scratch.child_buf);
  }

  if (!profile.IsMachine() && profile.user_table_.IsSet()) {
    LuaGuard lua;
    profile.user_table_.PushSelf(lua.L);
    if (lua_istable(lua.L, -1)) {
      std::unordered_set<const void*> visited;
      scratch.child_buf.clear();
      EncodeLuaTableRecursive(lua.L, -1, scratch.child_buf, visited, 0);
      w.add_message(F::kUserTable, scratch.child_buf);
    }
  }

  root.add_message(Field::Root::kGeneralData, scratch.entry_buf);
}

void WriteCoinData(pbf_writer& root, ScratchBuffers& scratch) {
  namespace F = Field::CoinDataMsg;
  scratch.entry_buf.clear();
  pbf_writer w{scratch.entry_buf};

  int last_days[NUM_LAST_DAYS];
  BOOKKEEPER->GetCoinsLastDays(last_days);
  w.add_packed_int32(F::kLastDays, last_days, last_days + NUM_LAST_DAYS);

  int last_weeks[NUM_LAST_WEEKS];
  BOOKKEEPER->GetCoinsLastWeeks(last_weeks);
  w.add_packed_int32(F::kLastWeeks, last_weeks, last_weeks + NUM_LAST_WEEKS);

  int day_of_week[DAYS_IN_WEEK];
  BOOKKEEPER->GetCoinsByDayOfWeek(day_of_week);
  w.add_packed_int32(F::kDayOfWeek, day_of_week, day_of_week + DAYS_IN_WEEK);

  int hour[HOURS_IN_DAY];
  BOOKKEEPER->GetCoinsByHour(hour);
  w.add_packed_int32(F::kHour, hour, hour + HOURS_IN_DAY);

  root.add_message(Field::Root::kCoinData, scratch.entry_buf);
}

size_t EstimateSerializedSize(const Profile& profile) {
  size_t total = 1024;
  for (const auto& [song_id, song_scores] : profile.song_high_scores_) {
    total += 32;
    for (const auto& [steps_id, steps_scores] :
         song_scores.steps_high_scores_) {
      total += 24 + steps_scores.hsl_.high_scores_.size() * 144;
    }
  }
  for (const auto& [course_id, course_scores] : profile.course_high_scores_) {
    total += 32;
    for (const auto& [trail_id, trail_scores] :
         course_scores.trail_high_scores_) {
      total += 24 + trail_scores.hsl_.high_scores_.size() * 144;
    }
  }
  total += profile.screenshots_.size() * 192;
  total += profile.map_day_to_calories_burned_.size() * 20;
  return total;
}

// --- Decoding helpers ---

// Returns true if any non-default DateTime field was set.
bool ReadDateTime(pbf_reader msg, DateTime& out) {
  namespace F = Field::DateTimeMsg;
  out.Init();
  int32_t year = 0;
  uint32_t month = 0, day = 0, hour = 0, minute = 0, second = 0;
  bool any_field = false;

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Varint(F::kYear):
        year = msg.get_int32();
        any_field = true;
        break;
      case Varint(F::kMonth):
        month = msg.get_uint32();
        any_field = true;
        break;
      case Varint(F::kDay):
        day = msg.get_uint32();
        any_field = true;
        break;
      case Varint(F::kHour):
        hour = msg.get_uint32();
        any_field = true;
        break;
      case Varint(F::kMinute):
        minute = msg.get_uint32();
        any_field = true;
        break;
      case Varint(F::kSecond):
        second = msg.get_uint32();
        any_field = true;
        break;
      default:
        msg.skip();
        break;
    }
  }

  if (!any_field) {
    return false;
  }

  out.tm_year_ = year - 1900;
  out.tm_mon_ = (month > 0) ? static_cast<int>(month) - 1 : 0;
  out.tm_mday_ = static_cast<int>(day);
  out.tm_hour_ = static_cast<int>(hour);
  out.tm_min_ = static_cast<int>(minute);
  out.tm_sec_ = static_cast<int>(second);
  return true;
}

void ReadSongID(pbf_reader msg, SongID& out) {
  std::string dir;
  while (msg.next()) {
    if (msg.tag_and_type() == Bytes(Field::SongIDMsg::kDir)) {
      dir = msg.get_string();
    } else {
      msg.skip();
    }
  }
  out.FromData(std::move(dir));
}

void ReadStepsID(pbf_reader msg, StepsID& out) {
  namespace F = Field::StepsIDMsg;
  StepsType st = StepsType_Invalid;
  Difficulty dc = Difficulty_Invalid;
  std::string description;
  unsigned hash = 0;

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Varint(F::kStepsType):
        st = FromProtoStepsType(msg.get_enum());
        break;
      case Varint(F::kDifficulty):
        dc = FromProtoDifficulty(msg.get_enum());
        break;
      case Bytes(F::kDescription):
        description = msg.get_string();
        break;
      case Varint(F::kHash):
        hash = msg.get_uint32();
        break;
      default:
        msg.skip();
        break;
    }
  }
  out.FromData(st, dc, std::move(description), hash);
}

void ReadCourseID(pbf_reader msg, CourseID& out) {
  namespace F = Field::CourseIDMsg;
  std::string path, full_title;
  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Bytes(F::kPath):
        path = msg.get_string();
        break;
      case Bytes(F::kFullTitle):
        full_title = msg.get_string();
        break;
      default:
        msg.skip();
        break;
    }
  }
  out.FromData(std::move(path), std::move(full_title));
}

void ReadTrailID(pbf_reader msg, TrailID& out) {
  namespace F = Field::TrailIDMsg;
  StepsType st = StepsType_Invalid;
  CourseDifficulty cd = Difficulty_Invalid;
  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Varint(F::kStepsType):
        st = FromProtoStepsType(msg.get_enum());
        break;
      case Varint(F::kCourseDifficulty):
        cd = FromProtoDifficulty(msg.get_enum());
        break;
      default:
        msg.skip();
        break;
    }
  }
  out.FromData(st, cd);
}

void ReadStyleID(pbf_reader msg, StyleID& out) {
  namespace F = Field::StyleIDMsg;
  std::string game, style;
  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Bytes(F::kGame):
        game = msg.get_string();
        break;
      case Bytes(F::kStyle):
        style = msg.get_string();
        break;
      default:
        msg.skip();
        break;
    }
  }
  out.FromData(std::move(game), std::move(style));
}

template <typename Setter>
void ReadTapNoteScores(pbf_reader msg, Setter&& set_tns) {
  namespace F = Field::TapNoteScoresMsg;
  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Varint(F::kHitMine):
        set_tns(TNS_HitMine, msg.get_int32());
        break;
      case Varint(F::kAvoidMine):
        set_tns(TNS_AvoidMine, msg.get_int32());
        break;
      case Varint(F::kCheckpointMiss):
        set_tns(TNS_CheckpointMiss, msg.get_int32());
        break;
      case Varint(F::kMiss):
        set_tns(TNS_Miss, msg.get_int32());
        break;
      case Varint(F::kW5):
        set_tns(TNS_W5, msg.get_int32());
        break;
      case Varint(F::kW4):
        set_tns(TNS_W4, msg.get_int32());
        break;
      case Varint(F::kW3):
        set_tns(TNS_W3, msg.get_int32());
        break;
      case Varint(F::kW2):
        set_tns(TNS_W2, msg.get_int32());
        break;
      case Varint(F::kW1):
        set_tns(TNS_W1, msg.get_int32());
        break;
      case Varint(F::kCheckpointHit):
        set_tns(TNS_CheckpointHit, msg.get_int32());
        break;
      default:
        msg.skip();
        break;
    }
  }
}

template <typename Setter>
void ReadHoldNoteScores(pbf_reader msg, Setter&& set_hns) {
  namespace F = Field::HoldNoteScoresMsg;
  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Varint(F::kLetGo):
        set_hns(HNS_LetGo, msg.get_int32());
        break;
      case Varint(F::kHeld):
        set_hns(HNS_Held, msg.get_int32());
        break;
      case Varint(F::kMissed):
        set_hns(HNS_Missed, msg.get_int32());
        break;
      default:
        msg.skip();
        break;
    }
  }
}

void ReadRadarValues(pbf_reader msg, RadarValues& rv) {
  namespace F = Field::RadarValuesMsg;
  rv.Zero();
  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Fixed32(F::kStream):
        rv[RadarCategory_Stream] = msg.get_float();
        break;
      case Fixed32(F::kVoltage):
        rv[RadarCategory_Voltage] = msg.get_float();
        break;
      case Fixed32(F::kAir):
        rv[RadarCategory_Air] = msg.get_float();
        break;
      case Fixed32(F::kFreeze):
        rv[RadarCategory_Freeze] = msg.get_float();
        break;
      case Fixed32(F::kChaos):
        rv[RadarCategory_Chaos] = msg.get_float();
        break;
      case Fixed32(F::kNotes):
        rv[RadarCategory_Notes] = msg.get_float();
        break;
      case Varint(F::kTapsAndHolds):
        rv[RadarCategory_TapsAndHolds] = static_cast<float>(msg.get_sint32());
        break;
      case Varint(F::kJumps):
        rv[RadarCategory_Jumps] = static_cast<float>(msg.get_sint32());
        break;
      case Varint(F::kHolds):
        rv[RadarCategory_Holds] = static_cast<float>(msg.get_sint32());
        break;
      case Varint(F::kMines):
        rv[RadarCategory_Mines] = static_cast<float>(msg.get_sint32());
        break;
      case Varint(F::kHands):
        rv[RadarCategory_Hands] = static_cast<float>(msg.get_sint32());
        break;
      case Varint(F::kRolls):
        rv[RadarCategory_Rolls] = static_cast<float>(msg.get_sint32());
        break;
      case Varint(F::kLifts):
        rv[RadarCategory_Lifts] = static_cast<float>(msg.get_sint32());
        break;
      case Varint(F::kFakes):
        rv[RadarCategory_Fakes] = static_cast<float>(msg.get_sint32());
        break;
      default:
        msg.skip();
        break;
    }
  }
}

void ReadRoutinePlayerData(pbf_reader msg, HighScore& hs) {
  namespace F = Field::RoutinePlayerDataMsg;
  PlayerNumber pn = PlayerNumber_Invalid;
  std::string name, player_guid;
  Grade grade = Grade_NoData;
  uint32_t score = 0, max_combo = 0;
  float percent_dp = 0.0f;
  std::array<int, NUM_TapNoteScore> tns{};
  std::array<int, NUM_HoldNoteScore> hns{};

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Varint(F::kPlayerNumber):
        pn = FromProtoPlayerNumber(msg.get_enum());
        break;
      case Bytes(F::kName):
        name = msg.get_string();
        break;
      case Varint(F::kGrade):
        grade = FromProtoGrade(msg.get_enum());
        break;
      case Varint(F::kScore):
        score = msg.get_uint32();
        break;
      case Fixed32(F::kPercentDP):
        percent_dp = msg.get_float();
        break;
      case Varint(F::kMaxCombo):
        max_combo = msg.get_uint32();
        break;
      case Bytes(F::kPlayerGuid):
        player_guid = msg.get_string();
        break;
      case Bytes(F::kTapNoteScores):
        ReadTapNoteScores(
            msg.get_message(), [&](TapNoteScore t, int v) { tns[t] = v; });
        break;
      case Bytes(F::kHoldNoteScores):
        ReadHoldNoteScores(
            msg.get_message(), [&](HoldNoteScore h, int v) { hns[h] = v; });
        break;
      default:
        msg.skip();
        break;
    }
  }

  if (pn == PlayerNumber_Invalid) {
    return;
  }

  hs.SetPlayerName(pn, name);
  hs.SetPlayerGrade(pn, grade);
  hs.SetPlayerScore(pn, score);
  hs.SetPlayerPercentDP(pn, percent_dp);
  hs.SetPlayerMaxCombo(pn, max_combo);
  hs.SetPlayerGuid(pn, player_guid);
  FOREACH_ENUM(TapNoteScore, t) {
    if (tns[t] != 0) {
      hs.SetPlayerTapNoteScore(pn, t, tns[t]);
    }
  }
  FOREACH_ENUM(HoldNoteScore, h) {
    if (hns[h] != 0) {
      hs.SetPlayerHoldNoteScore(pn, h, hns[h]);
    }
  }
}

void ReadHighScore(pbf_reader msg, HighScore& hs) {
  namespace F = Field::HighScoreMsg;
  Grade grade = Grade_NoData;
  bool disqualified = false;
  bool is_routine = false;

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Bytes(F::kName):
        hs.SetName(msg.get_string());
        break;
      case Varint(F::kGrade):
        grade = FromProtoGrade(msg.get_enum());
        break;
      case Varint(F::kScore):
        hs.SetScore(msg.get_uint32());
        break;
      case Fixed32(F::kPercentDP):
        hs.SetPercentDP(msg.get_float());
        break;
      case Fixed32(F::kSurviveSeconds):
        hs.SetAliveSeconds(msg.get_float());
        break;
      case Varint(F::kMaxCombo):
        hs.SetMaxCombo(msg.get_uint32());
        break;
      case Varint(F::kStageAward):
        hs.SetStageAward(FromProtoStageAward(msg.get_enum()));
        break;
      case Varint(F::kPeakComboAward):
        hs.SetPeakComboAward(FromProtoPeakComboAward(msg.get_enum()));
        break;
      case Bytes(F::kModifiers):
        hs.SetModifiers(msg.get_string());
        break;
      case Bytes(F::kDateTime): {
        DateTime dt;
        ReadDateTime(msg.get_message(), dt);
        hs.SetDateTime(dt);
        break;
      }
      case Bytes(F::kPlayerGuid):
        hs.SetPlayerGuid(msg.get_string());
        break;
      case Bytes(F::kMachineGuid):
        hs.SetMachineGuid(msg.get_string());
        break;
      case Varint(F::kProductID):
        hs.SetProductID(msg.get_int32());
        break;
      case Bytes(F::kTapNoteScores):
        ReadTapNoteScores(msg.get_message(), [&](TapNoteScore tns, int v) {
          hs.SetTapNoteScore(tns, v);
        });
        break;
      case Bytes(F::kHoldNoteScores):
        ReadHoldNoteScores(msg.get_message(), [&](HoldNoteScore hns, int v) {
          hs.SetHoldNoteScore(hns, v);
        });
        break;
      case Bytes(F::kRadarValues): {
        RadarValues rv;
        ReadRadarValues(msg.get_message(), rv);
        hs.SetRadarValues(rv);
        break;
      }
      case Fixed32(F::kLifeRemainingSeconds):
        hs.SetLifeRemainingSeconds(msg.get_float());
        break;
      case Varint(F::kDisqualified):
        disqualified = msg.get_bool();
        break;
      case Bytes(F::kRoutineData): {
        is_routine = true;
        pbf_reader routine = msg.get_message();
        while (routine.next()) {
          if (routine.tag_and_type() ==
              Bytes(Field::RoutineDataMsg::kPlayers)) {
            ReadRoutinePlayerData(routine.get_message(), hs);
          } else {
            routine.skip();
          }
        }
        break;
      }
      default:
        msg.skip();
        break;
    }
  }

  hs.SetGrade(std::clamp(grade, Grade_Tier01, Grade_Failed));
  hs.SetDisqualified(disqualified);
  hs.SetRoutine(is_routine);
}

void ReadHighScoreList(pbf_reader msg, HighScoreList& hsl) {
  namespace F = Field::HighScoreListMsg;
  hsl.Init();
  int num_times_played = 0;
  DateTime last_played;
  Grade wire_high_grade = Grade_NoData;

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Varint(F::kNumTimesPlayed):
        num_times_played = msg.get_int32();
        break;
      case Bytes(F::kLastPlayed):
        ReadDateTime(msg.get_message(), last_played);
        break;
      case Varint(F::kHighGrade):
        wire_high_grade = FromProtoGrade(msg.get_enum());
        break;
      case Bytes(F::kHighScores):
        hsl.high_scores_.emplace_back();
        ReadHighScore(msg.get_message(), hsl.high_scores_.back());
        hsl.high_grade_ =
            std::min(hsl.high_scores_.back().GetGrade(), hsl.high_grade_);
        break;
      default:
        msg.skip();
        break;
    }
  }

  hsl.high_grade_ = std::min(wire_high_grade, hsl.high_grade_);
  hsl.SetPlayCount(num_times_played, last_played);
}

void ReadScreenshot(pbf_reader msg, Screenshot& ss) {
  namespace F = Field::ScreenshotMsg;
  bool has_high_score = false;
  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Bytes(F::kFileName):
        ss.file_name_ = msg.get_string();
        break;
      case Bytes(F::kMd5):
        ss.md5_ = msg.get_string();
        break;
      case Bytes(F::kHighScore):
        ReadHighScore(msg.get_message(), ss.high_score_);
        has_high_score = true;
        break;
      default:
        msg.skip();
        break;
    }
  }
  if (!has_high_score) {
    ss.high_score_.SetDisqualified(false);
  }
}

// Decodes a LuaTable message and pushes the table onto the Lua stack.
// Returns false if nesting depth exceeds kMaxLuaTableDepth or a NaN key is
// encountered.
bool DecodeLuaTableRecursive(lua_State* L, pbf_reader msg, int depth) {
  if (depth > kMaxLuaTableDepth || !lua_checkstack(L, 6)) {
    return false;
  }

  namespace EF = Field::LuaTableEntryMsg;
  namespace VF = Field::LuaValueMsg;
  lua_newtable(L);

  while (msg.next()) {
    if (msg.tag_and_type() != Bytes(Field::LuaTableMsg::kEntries)) {
      msg.skip();
      continue;
    }
    pbf_reader entry = msg.get_message();
    enum class KeyKind { kNone, kString, kNumber } key_kind = KeyKind::kNone;
    data_view string_key;
    double number_key = 0.0;
    bool has_value = false;
    data_view value_view;

    while (entry.next()) {
      switch (entry.tag_and_type()) {
        case Bytes(EF::kStringKey):
          key_kind = KeyKind::kString;
          string_key = entry.get_view();
          break;
        case Fixed64(EF::kNumberKey):
          key_kind = KeyKind::kNumber;
          number_key = entry.get_double();
          break;
        case Bytes(EF::kValue):
          has_value = true;
          value_view = entry.get_view();
          break;
        default:
          entry.skip();
          break;
      }
    }

    if (key_kind == KeyKind::kNone || !has_value) {
      continue;
    }

    pbf_reader val{value_view};
    enum class ValKind {
      kNone,
      kString,
      kNumber,
      kBool,
      kTable
    } val_kind = ValKind::kNone;
    data_view val_string, val_table;
    double val_number = 0.0;
    bool val_bool = false;

    while (val.next()) {
      switch (val.tag_and_type()) {
        case Bytes(VF::kStringValue):
          val_kind = ValKind::kString;
          val_string = val.get_view();
          break;
        case Fixed64(VF::kNumberValue):
          val_kind = ValKind::kNumber;
          val_number = val.get_double();
          break;
        case Varint(VF::kBoolValue):
          val_kind = ValKind::kBool;
          val_bool = val.get_bool();
          break;
        case Bytes(VF::kTableValue):
          val_kind = ValKind::kTable;
          val_table = val.get_view();
          break;
        default:
          val.skip();
          break;
      }
    }

    if (val_kind == ValKind::kNone) {
      continue;
    }

    if (key_kind == KeyKind::kNumber && std::isnan(number_key)) {
      return false;
    }

    if (key_kind == KeyKind::kString) {
      lua_pushlstring(L, string_key.data(), string_key.size());
    } else {
      lua_pushnumber(L, number_key);
    }

    switch (val_kind) {
      case ValKind::kString:
        lua_pushlstring(L, val_string.data(), val_string.size());
        break;
      case ValKind::kNumber:
        lua_pushnumber(L, val_number);
        break;
      case ValKind::kBool:
        lua_pushboolean(L, val_bool ? 1 : 0);
        break;
      case ValKind::kTable:
        if (!DecodeLuaTableRecursive(L, pbf_reader{val_table}, depth + 1)) {
          lua_pop(L, 1);  // Pop key.
          return false;
        }
        break;
      case ValKind::kNone:
        break;
    }
    lua_rawset(L, -3);
  }

  return true;
}

template <typename EnumT, typename FromProtoFn>
void ReadEnumCount(
    pbf_reader entry, FromProtoFn from_proto, EnumT invalid_val, int* array,
    int array_len) {
  EnumT key = invalid_val;
  int count = 0;
  while (entry.next()) {
    switch (entry.tag_and_type()) {
      case Varint(Field::CountEntryMsg::kKey):
        key = from_proto(entry.get_enum());
        break;
      case Varint(Field::CountEntryMsg::kCount):
        count = entry.get_int32();
        break;
      default:
        entry.skip();
        break;
    }
  }
  const int idx = static_cast<int>(key);
  if (key != invalid_val && idx >= 0 && idx < array_len) {
    array[idx] = count;
  }
}

bool ReadGeneralData(
    pbf_reader msg, Profile& profile, bool ignore_editable,
    bool& decoded_user_table) {
  namespace F = Field::GeneralDataMsg;
  std::string display_name, character_id, last_used_high_score_name;
  int weight_pounds = 0, birth_year = 0;
  float voomax = 0.0f;
  bool ignore_step_count_calories = false, is_male = false;

  const std::string unlock_auth_secret = UNLOCK_AUTH_STRING.GetValue();

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Bytes(F::kDisplayName):
        display_name = msg.get_string();
        break;
      case Bytes(F::kCharacterID):
        character_id = msg.get_string();
        break;
      case Bytes(F::kLastUsedHighScoreName):
        last_used_high_score_name = msg.get_string();
        break;
      case Varint(F::kWeightPounds):
        weight_pounds = msg.get_int32();
        break;
      case Fixed32(F::kVoomax):
        voomax = msg.get_float();
        break;
      case Varint(F::kBirthYear):
        birth_year = msg.get_int32();
        break;
      case Varint(F::kIgnoreStepCountCalories):
        ignore_step_count_calories = msg.get_bool();
        break;
      case Varint(F::kIsMale):
        is_male = msg.get_bool();
        break;
      case Bytes(F::kGuid):
        profile.guid_ = msg.get_string();
        break;
      case Varint(F::kSortOrder):
        profile.sort_order_ = FromProtoSortOrder(msg.get_enum());
        break;
      case Varint(F::kLastDifficulty):
        profile.last_difficulty_ = FromProtoDifficulty(msg.get_enum());
        break;
      case Varint(F::kLastCourseDifficulty):
        profile.last_course_difficulty_ = FromProtoDifficulty(msg.get_enum());
        break;
      case Varint(F::kLastStepsType):
        profile.last_steps_type_ = FromProtoStepsType(msg.get_enum());
        break;
      case Bytes(F::kLastSong):
        ReadSongID(msg.get_message(), profile.last_song_);
        break;
      case Bytes(F::kLastCourse):
        ReadCourseID(msg.get_message(), profile.last_course_);
        break;
      case Varint(F::kCurrentCombo):
        profile.current_combo_ = msg.get_int32();
        break;
      case Varint(F::kTotalSessions):
        profile.total_sessions_ = msg.get_int32();
        break;
      case Varint(F::kTotalSessionSeconds):
        profile.total_session_seconds_ = msg.get_int32();
        break;
      case Varint(F::kTotalGameplaySeconds):
        profile.total_gameplay_seconds_ = msg.get_int32();
        break;
      case Fixed32(F::kTotalCaloriesBurned):
        profile.total_calories_burned_ = msg.get_float();
        break;
      case Varint(F::kGoalType): {
        const GoalType gt = FromProtoGoalType(msg.get_enum());
        if (gt != GoalType_Invalid) {
          profile.goal_type_ = gt;
        }
        break;
      }
      case Varint(F::kGoalCalories):
        profile.goal_calories_ = msg.get_int32();
        break;
      case Varint(F::kGoalSeconds):
        profile.goal_seconds_ = msg.get_int32();
        break;
      case Bytes(F::kLastPlayedMachineGuid):
        profile.last_played_machine_guid_ = msg.get_string();
        break;
      case Bytes(F::kLastPlayedDate):
        ReadDateTime(msg.get_message(), profile.last_played_date_);
        break;
      case Varint(F::kTotalDancePoints):
        profile.total_dance_points_ = msg.get_int32();
        break;
      case Varint(F::kNumExtraStagesPassed):
        profile.num_extra_stages_passed_ = msg.get_int32();
        break;
      case Varint(F::kNumExtraStagesFailed):
        profile.num_extra_stages_failed_ = msg.get_int32();
        break;
      case Varint(F::kNumToasties):
        profile.num_toasties_ = msg.get_int32();
        break;
      case Varint(F::kTotalTapsAndHolds):
        profile.total_taps_and_holds_ = msg.get_int32();
        break;
      case Varint(F::kTotalJumps):
        profile.total_jumps_ = msg.get_int32();
        break;
      case Varint(F::kTotalHolds):
        profile.total_holds_ = msg.get_int32();
        break;
      case Varint(F::kTotalRolls):
        profile.total_rolls_ = msg.get_int32();
        break;
      case Varint(F::kTotalMines):
        profile.total_mines_ = msg.get_int32();
        break;
      case Varint(F::kTotalHands):
        profile.total_hands_ = msg.get_int32();
        break;
      case Varint(F::kTotalLifts):
        profile.total_lifts_ = msg.get_int32();
        break;
      case Varint(F::kNumTotalSongsPlayed):
        profile.num_total_songs_played_ = msg.get_int32();
        break;
      case Bytes(F::kDefaultModifiers): {
        pbf_reader entry = msg.get_message();
        std::string key, value;
        while (entry.next()) {
          switch (entry.tag_and_type()) {
            case Bytes(Field::MapEntryMsg::kKey):
              key = entry.get_string();
              break;
            case Bytes(Field::MapEntryMsg::kValue):
              value = entry.get_string();
              break;
            default:
              entry.skip();
              break;
          }
        }
        profile.default_modifiers_[std::move(key)] = std::move(value);
        break;
      }
      case Bytes(F::kUnlocks): {
        pbf_reader entry = msg.get_message();
        bool has_id = false, has_auth = false;
        std::string unlock_entry_id, unlock_auth;
        while (entry.next()) {
          switch (entry.tag_and_type()) {
            case Bytes(Field::UnlockEntryMsg::kUnlockEntryID):
              unlock_entry_id = entry.get_string();
              has_id = true;
              break;
            case Bytes(Field::UnlockEntryMsg::kAuth):
              unlock_auth = entry.get_string();
              has_auth = true;
              break;
            default:
              entry.skip();
              break;
          }
        }
        if (!has_id) {
          break;
        }
        if (!unlock_auth_secret.empty()) {
          if (!has_auth) {
            break;
          }
          const std::string expected_auth = BinaryToHex(
              CryptManager::GetMD5ForString(
                  unlock_entry_id + unlock_auth_secret));
          if (unlock_auth != expected_auth) {
            break;
          }
        }
        profile.unlocked_entry_ids_.insert(std::move(unlock_entry_id));
        break;
      }
      case Bytes(F::kNumSongsPlayedByPlayMode):
        ReadEnumCount(
            msg.get_message(), FromProtoPlayMode, PlayMode_Invalid,
            profile.num_songs_played_by_play_mode_, NUM_PlayMode);
        break;
      case Bytes(F::kNumSongsPlayedByStyle): {
        pbf_reader entry = msg.get_message();
        StyleID style_id;
        int count = 0;
        while (entry.next()) {
          switch (entry.tag_and_type()) {
            case Bytes(Field::CountEntryMsg::kKey):
              ReadStyleID(entry.get_message(), style_id);
              break;
            case Varint(Field::CountEntryMsg::kCount):
              count = entry.get_int32();
              break;
            default:
              entry.skip();
              break;
          }
        }
        if (style_id.IsValid()) {
          profile.num_songs_played_by_style_[style_id] = count;
        }
        break;
      }
      case Bytes(F::kNumSongsPlayedByDifficulty):
        ReadEnumCount(
            msg.get_message(), FromProtoDifficulty, Difficulty_Invalid,
            profile.num_songs_played_by_difficulty_, NUM_Difficulty);
        break;
      case Bytes(F::kNumSongsPlayedByMeter): {
        pbf_reader entry = msg.get_message();
        int meter = 0, count = 0;
        while (entry.next()) {
          switch (entry.tag_and_type()) {
            case Varint(Field::CountEntryMsg::kKey):
              meter = entry.get_int32();
              break;
            case Varint(Field::CountEntryMsg::kCount):
              count = entry.get_int32();
              break;
            default:
              entry.skip();
              break;
          }
        }
        if (meter >= 0 && meter <= MAX_METER) {
          profile.num_songs_played_by_meter_[meter] = count;
        }
        break;
      }
      case Bytes(F::kNumStagesPassedByPlayMode):
        ReadEnumCount(
            msg.get_message(), FromProtoPlayMode, PlayMode_Invalid,
            profile.num_stages_passed_by_play_mode_, NUM_PlayMode);
        break;
      case Bytes(F::kNumStagesPassedByGrade):
        ReadEnumCount(
            msg.get_message(), FromProtoGrade, Grade_NoData,
            profile.num_stages_passed_by_grade_, NUM_Grade);
        break;
      case Bytes(F::kUserTable): {
        const data_view table_view = msg.get_view();
        if (!profile.IsMachine()) {
          LuaGuard lua;
          if (!DecodeLuaTableRecursive(lua.L, pbf_reader{table_view}, 0)) {
            return false;
          }
          profile.user_table_.SetFromStack(lua.L);
          decoded_user_table = true;
        }
        break;
      }
      default:
        msg.skip();
        break;
    }
  }

  if (!ignore_editable) {
    profile.display_name_ = std::move(display_name);
    profile.character_id_ = std::move(character_id);
    profile.last_used_high_score_name_ = std::move(last_used_high_score_name);
    profile.weight_pounds_ = weight_pounds;
    profile.voomax_ = voomax;
    profile.birth_year_ = birth_year;
    profile.ignore_step_count_calories_ = ignore_step_count_calories;
    profile.is_male_ = is_male;
  }

  return true;
}

void ReadSongScoresEntry(
    pbf_reader msg, Profile& profile, std::vector<data_view>& step_views) {
  SongID song_id;
  step_views.clear();

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Bytes(Field::SongScoresEntryMsg::kSong):
        ReadSongID(msg.get_message(), song_id);
        break;
      case Bytes(Field::SongScoresEntryMsg::kStepsScores):
        step_views.push_back(msg.get_view());
        break;
      default:
        msg.skip();
        break;
    }
  }

  Profile::HighScoresForASong* song_scores = nullptr;
  for (const data_view& step_view : step_views) {
    pbf_reader step_msg{step_view};
    StepsID steps_id;
    bool has_hsl = false;
    data_view hsl_view;

    while (step_msg.next()) {
      switch (step_msg.tag_and_type()) {
        case Bytes(Field::StepsScoresEntryMsg::kSteps):
          ReadStepsID(step_msg.get_message(), steps_id);
          break;
        case Bytes(Field::StepsScoresEntryMsg::kHighScoreList):
          hsl_view = step_msg.get_view();
          has_hsl = true;
          break;
        default:
          step_msg.skip();
          break;
      }
    }

    if (!steps_id.IsValid() || !has_hsl) {
      continue;
    }
    if (song_scores == nullptr) {
      song_scores = &profile.song_high_scores_[song_id];
    }
    ReadHighScoreList(
        pbf_reader{hsl_view}, song_scores->steps_high_scores_[steps_id].hsl_);
  }
}

void ReadCourseScoresEntry(
    pbf_reader msg, Profile& profile, std::vector<data_view>& trail_views,
    bool& loaded_all_courses, std::vector<Course*>& all_courses) {
  CourseID course_id;
  trail_views.clear();

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Bytes(Field::CourseScoresEntryMsg::kCourse):
        ReadCourseID(msg.get_message(), course_id);
        break;
      case Bytes(Field::CourseScoresEntryMsg::kTrailScores):
        trail_views.push_back(msg.get_view());
        break;
      default:
        msg.skip();
        break;
    }
  }

  // Fallback for courses moved into a group folder: resolve by filename if
  // direct CourseID lookup fails.
  if (course_id.ToCourse() == nullptr && !course_id.GetPath().empty()) {
    std::string dir, f_name, ext;
    splitpath(course_id.GetPath(), dir, f_name, ext);
    const std::string full_file_name = f_name + ext;
    if (!full_file_name.empty()) {
      if (!loaded_all_courses) {
        SONGMAN->GetAllCourses(all_courses, true);
        loaded_all_courses = true;
      }
      for (Course* c : all_courses) {
        const std::string other = Right(c->path_, full_file_name.size());
        if (CompareNoCase(full_file_name, other) == 0) {
          course_id.FromCourse(c);
          break;
        }
      }
    }
  }

  Profile::HighScoresForACourse* course_scores = nullptr;
  for (const data_view& trail_view : trail_views) {
    pbf_reader trail_msg{trail_view};
    TrailID trail_id;
    bool has_hsl = false;
    data_view hsl_view;

    while (trail_msg.next()) {
      switch (trail_msg.tag_and_type()) {
        case Bytes(Field::TrailScoresEntryMsg::kTrail):
          ReadTrailID(trail_msg.get_message(), trail_id);
          break;
        case Bytes(Field::TrailScoresEntryMsg::kHighScoreList):
          hsl_view = trail_msg.get_view();
          has_hsl = true;
          break;
        default:
          trail_msg.skip();
          break;
      }
    }

    if (!trail_id.IsValid() || !has_hsl) {
      continue;
    }
    if (course_scores == nullptr) {
      course_scores = &profile.course_high_scores_[course_id];
    }
    ReadHighScoreList(
        pbf_reader{hsl_view}, course_scores->trail_high_scores_[trail_id].hsl_);
  }
}

void ReadCategoryScoreEntry(pbf_reader msg, Profile& profile) {
  namespace F = Field::CategoryScoreEntryMsg;
  StepsType st = StepsType_Invalid;
  RankingCategory rc = RankingCategory_Invalid;
  bool has_hsl = false;
  data_view hsl_view;

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Varint(F::kStepsType):
        st = FromProtoStepsType(msg.get_enum());
        break;
      case Varint(F::kRankingCategory):
        rc = FromProtoRankingCategory(msg.get_enum());
        break;
      case Bytes(F::kHighScoreList):
        hsl_view = msg.get_view();
        has_hsl = true;
        break;
      default:
        msg.skip();
        break;
    }
  }

  if (st == StepsType_Invalid || rc == RankingCategory_Invalid || !has_hsl) {
    return;
  }

  ReadHighScoreList(
      pbf_reader{hsl_view}, profile.GetCategoryHighScoreList(st, rc));
}

void ReadCalorieEntry(pbf_reader msg, Profile& profile) {
  namespace F = Field::CalorieEntryMsg;
  DateTime date;
  bool has_date = false;
  float cals = 0.0f;

  while (msg.next()) {
    switch (msg.tag_and_type()) {
      case Bytes(F::kDate):
        has_date = ReadDateTime(msg.get_message(), date);
        break;
      case Fixed32(F::kCaloriesBurned):
        cals = msg.get_float();
        break;
      default:
        msg.skip();
        break;
    }
  }

  if (has_date) {
    profile.map_day_to_calories_burned_[date].cals_ = cals;
  }
}

}  // namespace

namespace ProfileStatsProto {

bool Serialize(const Profile& profile, std::string& out) {
  out.clear();
  out.reserve(EstimateSerializedSize(profile));

  const RadarWriteConfig radar_cfg{
      RadarValues::WRITE_SIMPLE_VALIES.GetValue(),
      RadarValues::WRITE_COMPLEX_VALIES.GetValue(),
  };

  ScratchBuffers scratch;
  pbf_writer root{out};

  root.add_uint32(Field::Root::kSchemaVersion, kSchemaVersion);
  WriteGeneralData(root, profile, scratch);

  for (const auto& [song_id, song_scores] : profile.song_high_scores_) {
    if (profile.GetSongNumTimesPlayed(song_id) == 0) {
      continue;
    }
    scratch.entry_buf.clear();
    pbf_writer sw{scratch.entry_buf};
    WriteSongID(
        sw, Field::SongScoresEntryMsg::kSong, song_id, scratch.leaf_buf);
    for (const auto& [steps_id, steps_scores] :
         song_scores.steps_high_scores_) {
      if (steps_scores.hsl_.GetNumTimesPlayed() == 0) {
        continue;
      }
      scratch.child_buf.clear();
      pbf_writer stw{scratch.child_buf};
      WriteStepsID(
          stw, Field::StepsScoresEntryMsg::kSteps, steps_id, scratch.leaf_buf);
      WriteHighScoreList(
          stw, Field::StepsScoresEntryMsg::kHighScoreList, steps_scores.hsl_,
          radar_cfg, scratch);
      sw.add_message(
          Field::SongScoresEntryMsg::kStepsScores, scratch.child_buf);
    }
    root.add_message(Field::Root::kSongScores, scratch.entry_buf);
  }

  for (const auto& [course_id, course_scores] : profile.course_high_scores_) {
    if (profile.GetCourseNumTimesPlayed(course_id) == 0) {
      continue;
    }
    scratch.entry_buf.clear();
    pbf_writer cw{scratch.entry_buf};
    WriteCourseID(
        cw, Field::CourseScoresEntryMsg::kCourse, course_id, scratch.leaf_buf);
    for (const auto& [trail_id, trail_scores] :
         course_scores.trail_high_scores_) {
      if (trail_scores.hsl_.GetNumTimesPlayed() == 0) {
        continue;
      }
      scratch.child_buf.clear();
      pbf_writer tw{scratch.child_buf};
      WriteTrailID(
          tw, Field::TrailScoresEntryMsg::kTrail, trail_id, scratch.leaf_buf);
      WriteHighScoreList(
          tw, Field::TrailScoresEntryMsg::kHighScoreList, trail_scores.hsl_,
          radar_cfg, scratch);
      cw.add_message(
          Field::CourseScoresEntryMsg::kTrailScores, scratch.child_buf);
    }
    root.add_message(Field::Root::kCourseScores, scratch.entry_buf);
  }

  FOREACH_ENUM(StepsType, st) {
    if (profile.GetCategoryNumTimesPlayed(st) == 0) {
      continue;
    }
    FOREACH_ENUM(RankingCategory, rc) {
      const HighScoreList& hsl = profile.GetCategoryHighScoreList(st, rc);
      if (hsl.GetNumTimesPlayed() == 0) {
        continue;
      }
      scratch.entry_buf.clear();
      pbf_writer catw{scratch.entry_buf};
      catw.add_enum(
          Field::CategoryScoreEntryMsg::kStepsType, ToProtoStepsType(st));
      catw.add_enum(
          Field::CategoryScoreEntryMsg::kRankingCategory,
          ToProtoRankingCategory(rc));
      WriteHighScoreList(
          catw, Field::CategoryScoreEntryMsg::kHighScoreList, hsl, radar_cfg,
          scratch);
      root.add_message(Field::Root::kCategoryScores, scratch.entry_buf);
    }
  }

  for (const Screenshot& ss : profile.screenshots_) {
    scratch.entry_buf.clear();
    pbf_writer ssw{scratch.entry_buf};
    AddStringIfNonEmpty(ssw, Field::ScreenshotMsg::kFileName, ss.file_name_);
    AddStringIfNonEmpty(ssw, Field::ScreenshotMsg::kMd5, ss.md5_);
    WriteHighScore(
        ssw, Field::ScreenshotMsg::kHighScore, ss.high_score_, radar_cfg,
        scratch);
    root.add_message(Field::Root::kScreenshots, scratch.entry_buf);
  }

  for (const auto& [date, calories] : profile.map_day_to_calories_burned_) {
    scratch.entry_buf.clear();
    pbf_writer calw{scratch.entry_buf};
    WriteDateTime(calw, Field::CalorieEntryMsg::kDate, date, scratch.leaf_buf);
    AddFloatIfNonZero(
        calw, Field::CalorieEntryMsg::kCaloriesBurned, calories.cals_);
    root.add_message(Field::Root::kCalorieData, scratch.entry_buf);
  }

  if (SHOW_COIN_DATA.GetValue() && profile.IsMachine()) {
    WriteCoinData(root, scratch);
  }

  return true;
}

ProfileLoadResult Deserialize(
    Profile& profile, std::string_view data, bool ignore_editable) {
  if (data.empty()) {
    return ProfileLoadResult_FailedTampered;
  }

  try {
    namespace R = Field::Root;
    pbf_reader root{data.data(), data.size()};
    bool has_schema_version = false;
    bool decoded_user_table = false;
    bool loaded_all_courses = false;
    std::vector<Course*> all_courses;
    std::vector<data_view> sub_views;

    while (root.next()) {
      switch (root.tag_and_type()) {
        case Varint(R::kSchemaVersion):
          if (root.get_uint32() != kSchemaVersion) {
            return ProfileLoadResult_FailedTampered;
          }
          has_schema_version = true;
          break;
        case Bytes(R::kGeneralData):
          if (!ReadGeneralData(
                  root.get_message(), profile, ignore_editable,
                  decoded_user_table)) {
            return ProfileLoadResult_FailedTampered;
          }
          break;
        case Bytes(R::kSongScores):
          ReadSongScoresEntry(root.get_message(), profile, sub_views);
          break;
        case Bytes(R::kCourseScores):
          ReadCourseScoresEntry(
              root.get_message(), profile, sub_views, loaded_all_courses,
              all_courses);
          break;
        case Bytes(R::kCategoryScores):
          ReadCategoryScoreEntry(root.get_message(), profile);
          break;
        case Bytes(R::kScreenshots): {
          Screenshot ss;
          ReadScreenshot(root.get_message(), ss);
          profile.screenshots_.push_back(std::move(ss));
          break;
        }
        case Bytes(R::kCalorieData):
          ReadCalorieEntry(root.get_message(), profile);
          break;
        default:
          root.skip();
          break;
      }
    }

    if (!has_schema_version) {
      return ProfileLoadResult_FailedTampered;
    }

    if (!profile.IsMachine() && !decoded_user_table) {
      LuaGuard lua;
      lua_newtable(lua.L);
      profile.user_table_.SetFromStack(lua.L);
    }

    return ProfileLoadResult_Success;
  } catch (const protozero::exception&) {
    return ProfileLoadResult_FailedTampered;
  }
}

}  // namespace ProfileStatsProto
