#include "Profile.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "Bookkeeper.h"
#include "Character.h"
#include "CharacterManager.h"
#include "Course.h"
#include "CourseUtil.h"
#include "CryptManager.h"
#include "DateTime.h"
#include "Difficulty.h"
#include "EnumHelper.h"
#include "Game.h"
#include "GameConstantsAndTypes.h"
#include "GameManager.h"
#include "GameState.h"
#include "Grade.h"
#include "Group.h"
#include "HighScore.h"
#include "IniFile.h"
#include "LuaManager.h"
#include "PlayerNumber.h"
#include "Preference.h"
#include "PrefsManager.h"
#include "ProfileManager.h"
#include "RageFile.h"
#include "RageFileDriverDeflate.h"
#include "RageFileManager.h"
#include "RageLog.h"
#include "RageThreads.h"
#include "RageTimer.h"
#include "RageUtil.h"
#include "RageUtil/Regex.h"
#include "Song.h"
#include "SongManager.h"
#include "SongUtil.h"
#include "StdString.h"
#include "Steps.h"
#include "StyleUtil.h"
#include "ThemeManager.h"
#include "ThemeMetric.h"
#include "TrailUtil.h"
#include "UnlockManager.h"
#include "XmlFile.h"
#include "XmlFileUtil.h"
#include "XmlStream.h"
#include "global.h"

const std::string STATS_XML = "Stats.xml";
const std::string STATS_XML_GZ = "Stats.xml.gz";
/** @brief The filename for where one can edit their personal profile
 * information. */
const std::string EDITABLE_INI = "Editable.ini";
/** @brief A tiny file containing the type and list priority. */
const std::string TYPE_INI = "Type.ini";
/** @brief The filename containing the signature for STATS_XML's signature. */
const std::string DONT_SHARE_SIG = "DontShare.sig";
const std::string PUBLIC_KEY_FILE = "public.key";
const std::string SCREENSHOTS_SUBDIR = "Screenshots/";
const std::string EDIT_STEPS_SUBDIR = "Edits/";
const std::string EDIT_COURSES_SUBDIR = "EditCourses/";
// const std::string UPLOAD_SUBDIR         = "Upload/";
const std::string RIVAL_SUBDIR = "Rivals/";
const std::string SONGS_SUBDIR = "Songs/";

ThemeMetric<bool> SHOW_COIN_DATA("Profile", "ShowCoinData");
static Preference<bool> g_bProfileDataCompress("ProfileDataCompress", false);
static ThemeMetric<std::string> UNLOCK_AUTH_STRING(
    "Profile", "UnlockAuthString");
#define GUID_SIZE_BYTES 8

#define MAX_EDITABLE_INI_SIZE_BYTES 2 * 1024               // 2KB
#define MAX_PLAYER_STATS_XML_SIZE_BYTES 100 * 1024 * 1024  // 100MB

const int DEFAULT_WEIGHT_POUNDS = 120;
const float DEFAULT_BIRTH_YEAR = 1995;

#if defined(_MSC_VER)
#pragma warning(disable : 4706)  // assignment within conditional expression
#endif

static const char* ProfileTypeNames[] = {
    "Guest",
    "Normal",
    "Test",
};
XToString(ProfileType);
StringToX(ProfileType);
LuaXType(ProfileType);

Profile::~Profile() { ClearSongs(); }

void Profile::ClearSongs() {
  if (songs_.empty()) {
    return;
  }
  Song* gamestate_curr_song = GAMESTATE->cur_song_;
  for (size_t i = 0; i < songs_.size(); ++i) {
    Song* curr_song = songs_[i];
    if (curr_song == gamestate_curr_song) {
      GAMESTATE->cur_song_.Set(nullptr);
    }
    delete curr_song;
  }
  songs_.clear();
  groups_.clear();
  songs_groups_.clear();
}

int Profile::HighScoresForASong::GetNumTimesPlayed() const {
  int count = 0;
  for (const std::pair<const StepsID, HighScoresForASteps>& i :
       steps_high_scores_) {
    count += i.second.hsl_.GetNumTimesPlayed();
  }
  return count;
}

int Profile::HighScoresForACourse::GetNumTimesPlayed() const {
  int count = 0;
  for (const std::pair<const TrailID, HighScoresForATrail>& i :
       trail_high_scores_) {
    count += i.second.hsl_.GetNumTimesPlayed();
  }
  return count;
}

void Profile::InitEditableData() {
  display_name_ = "";
  character_id_ = "";
  last_used_high_score_name_ = "";
  weight_pounds_ = 0;
  voomax_ = 0;
  birth_year_ = 0;
  ignore_step_count_calories_ = false;
  is_male_ = true;
}

void Profile::ClearStats() {
  // don't reset the Guid
  std::string guid = guid_;
  InitAll();
  guid_ = guid;
}

std::string Profile::MakeGuid() {
  std::string s;
  s.reserve(GUID_SIZE_BYTES * 2);
  unsigned char buf[GUID_SIZE_BYTES];
  CryptManager::GetRandomBytes(buf, GUID_SIZE_BYTES);
  for (unsigned i = 0; i < GUID_SIZE_BYTES; i++) {
    s += ssprintf("%02x", buf[i]);
  }
  return s;
}

void Profile::InitGeneralData() {
  guid_ = MakeGuid();

  sort_order_ = SortOrder_Invalid;
  last_difficulty_ = Difficulty_Invalid;
  last_course_difficulty_ = Difficulty_Invalid;
  last_steps_type_ = StepsType_Invalid;
  last_song_.Unset();
  last_course_.Unset();
  current_combo_ = 0;
  total_sessions_ = 0;
  total_session_seconds_ = 0;
  total_gameplay_seconds_ = 0;
  total_calories_burned_ = 0;
  goal_type_ = (GoalType)0;
  goal_calories_ = 0;
  goal_seconds_ = 0;
  total_dance_points_ = 0;
  num_extra_stages_passed_ = 0;
  num_extra_stages_failed_ = 0;
  num_toasties_ = 0;
  unlocked_entry_ids_.clear();
  last_played_machine_guid_ = "";
  last_played_date_.Init();
  total_taps_and_holds_ = 0;
  total_jumps_ = 0;
  total_holds_ = 0;
  total_rolls_ = 0;
  total_mines_ = 0;
  total_hands_ = 0;
  total_lifts_ = 0;

  FOREACH_ENUM(PlayMode, i)
  num_songs_played_by_play_mode_[i] = 0;
  num_songs_played_by_style_.clear();
  FOREACH_ENUM(Difficulty, i)
  num_songs_played_by_difficulty_[i] = 0;
  for (int i = 0; i < MAX_METER + 1; i++) {
    num_songs_played_by_meter_[i] = 0;
  }
  num_total_songs_played_ = 0;
  ZERO(num_stages_passed_by_play_mode_);
  ZERO(num_stages_passed_by_grade_);

  user_table_.Unset();
}

void Profile::InitSongScores() { song_high_scores_.clear(); }

void Profile::InitCourseScores() { course_high_scores_.clear(); }

void Profile::InitCategoryScores() {
  FOREACH_ENUM(StepsType, st)
  FOREACH_ENUM(RankingCategory, rc)
  category_high_scores_[st][rc].Init();
}

void Profile::InitScreenshotData() { screenshots_.clear(); }

void Profile::InitCalorieData() { map_day_to_calories_burned_.clear(); }

std::string Profile::GetDisplayNameOrHighScoreName() const {
  if (!display_name_.empty()) {
    return display_name_;
  } else if (!last_used_high_score_name_.empty()) {
    return last_used_high_score_name_;
  } else {
    return std::string();
  }
}

Character* Profile::GetCharacter() const {
  std::vector<Character*> characters;
  CHARMAN->GetCharacters(characters);
  for (Character* c : characters) {
    if (CompareNoCase(c->character_id_, character_id_) == 0) {
      return c;
    }
  }
  return CHARMAN->GetDefaultCharacter();
}

void Profile::SetCharacter(const std::string character_id) {
  if (CHARMAN->GetCharacterFromID(character_id)) {
    character_id_ = character_id;
  }
}

static std::string FormatCalories(float cals) {
  return Commify((int)cals) + " Cal";
}

int Profile::GetCalculatedWeightPounds() const {
  if (weight_pounds_ == 0) {  // weight not entered
    return DEFAULT_WEIGHT_POUNDS;
  } else {
    return weight_pounds_;
  }
}

int Profile::GetAge() const {
  if (birth_year_ == 0) {
    return (GetLocalTime().tm_year + 1900) - DEFAULT_BIRTH_YEAR;
  }
  return (GetLocalTime().tm_year + 1900) - birth_year_;
}

std::string Profile::GetDisplayTotalCaloriesBurned() const {
  return FormatCalories(total_calories_burned_);
}

float Profile::GetCaloriesBurnedToday() const {
  DateTime now = DateTime::GetNowDate();
  return GetCaloriesBurnedForDay(now);
}

int Profile::GetTotalNumSongsPassed() const {
  int total = 0;
  FOREACH_ENUM(PlayMode, i)
  total += num_stages_passed_by_play_mode_[i];
  return total;
}

int Profile::GetTotalStepsWithTopGrade(
    StepsType st, Difficulty d, Grade g) const {
  int count = 0;

  for (Song* song : SONGMAN->GetAllSongs()) {
    if (!song->NormallyDisplayed()) {
      continue;  // skip
    }

    for (Steps* steps : song->GetAllSteps()) {
      if (steps->steps_type_ != st) {
        continue;  // skip
      }

      if (steps->GetDifficulty() != d) {
        continue;  // skip
      }

      const HighScoreList& hsl = GetStepsHighScoreList(song, steps);
      if (hsl.high_scores_.empty()) {
        continue;  // skip
      }

      if (hsl.high_scores_[0].GetGrade() == g) {
        count++;
      }
    }
  }

  return count;
}

int Profile::GetTotalTrailsWithTopGrade(
    StepsType st, CourseDifficulty d, Grade g) const {
  int count = 0;

  // add course high scores
  std::vector<Course*> courses;
  SONGMAN->GetAllCourses(courses, false);
  for (const Course* course : courses) {
    // Don't count any course that has any entries that change over time.
    if (!course->AllSongsAreFixed()) {
      continue;
    }

    std::vector<Trail*> trails;
    Trail* trail = course->GetTrail(st, d);
    if (trail == nullptr) {
      continue;
    }

    const HighScoreList& hsl = GetCourseHighScoreList(course, trail);
    if (hsl.high_scores_.empty()) {
      continue;  // skip
    }

    if (hsl.high_scores_[0].GetGrade() == g) {
      count++;
    }
  }

  return count;
}

float Profile::GetSongsPossible(StepsType st, Difficulty dc) const {
  int total_steps = 0;

  // add steps high scores
  const std::vector<Song*>& songs = SONGMAN->GetAllSongs();
  for (unsigned i = 0; i < songs.size(); i++) {
    Song* song = songs[i];

    if (!song->NormallyDisplayed()) {
      continue;  // skip
    }

    std::vector<Steps*> v_steps = song->GetAllSteps();
    for (unsigned j = 0; j < v_steps.size(); j++) {
      Steps* p_steps = v_steps[j];

      if (p_steps->steps_type_ != st) {
        continue;  // skip
      }

      if (p_steps->GetDifficulty() != dc) {
        continue;  // skip
      }

      total_steps++;
    }
  }

  return (float)total_steps;
}

float Profile::GetSongsActual(StepsType st, Difficulty dc) const {
  CHECKPOINT_M(ssprintf("Profile::GetSongsActual(%d,%d)", st, dc));

  float total_percents = 0;

  // add steps high scores
  for (const std::pair<const SongID, HighScoresForASong>& id :
       song_high_scores_) {
    Song* song = id.first.ToSong();

    CHECKPOINT_M(
        ssprintf("Profile::GetSongsActual: %p", static_cast<void*>(song)));

    // If the Song isn't loaded on the current machine, then we can't
    // get radar values to compute dance points.
    if (song == nullptr) {
      continue;
    }

    if (!song->NormallyDisplayed()) {
      continue;  // skip
    }

    CHECKPOINT_M(ssprintf(
        "Profile::GetSongsActual: song %s", song->GetSongDir().c_str()));
    const HighScoresForASong& hsfas = id.second;

    for (const std::pair<const StepsID, HighScoresForASteps>& j :
         hsfas.steps_high_scores_) {
      const StepsID& sid = j.first;
      Steps* steps = sid.ToSteps(song, true);
      CHECKPOINT_M(ssprintf(
          "Profile::GetSongsActual: song %p, steps %p",
          static_cast<void*>(song), static_cast<void*>(steps)));

      // If the Steps isn't loaded on the current machine, then we can't
      // get radar values to compute dance points.
      if (steps == nullptr) {
        continue;
      }

      if (steps->steps_type_ != st) {
        continue;
      }

      CHECKPOINT_M(ssprintf(
          "Profile::GetSongsActual: n %s = %p", sid.ToString().c_str(),
          static_cast<void*>(steps)));
      if (steps->GetDifficulty() != dc) {
        continue;  // skip
      }

      CHECKPOINT_M(ssprintf(
          "Profile::GetSongsActual: difficulty %s is correct",
          DifficultyToString(dc).c_str()));

      const HighScoresForASteps& h = j.second;
      const HighScoreList& hsl = h.hsl_;

      total_percents += hsl.GetTopScore().GetPercentDP();
    }
  }

  return total_percents;
}

float Profile::GetSongsPercentComplete(StepsType st, Difficulty dc) const {
  return GetSongsActual(st, dc) / GetSongsPossible(st, dc);
}

static void GetHighScoreCourses(std::vector<Course*>& courses_out) {
  courses_out.clear();

  std::vector<Course*> courses;
  SONGMAN->GetAllCourses(courses, false);

  for (Course* c : courses) {
    // Don't count any course that has any entries that change over time.
    if (!c->AllSongsAreFixed()) {
      continue;
    }

    courses_out.push_back(c);
  }
}

float Profile::GetCoursesPossible(StepsType st, CourseDifficulty cd) const {
  std::vector<Course*> courses;
  GetHighScoreCourses(courses);
  return std::count_if(courses.begin(), courses.end(), [&](const Course* c) {
    return c->GetTrail(st, cd) != nullptr;
  });
}

float Profile::GetCoursesActual(StepsType st, CourseDifficulty cd) const {
  float total_percents = 0;

  std::vector<Course*> courses;
  GetHighScoreCourses(courses);
  for (const Course* c : courses) {
    Trail* trail = c->GetTrail(st, cd);
    if (trail == nullptr) {
      continue;
    }

    const HighScoreList& hsl = GetCourseHighScoreList(c, trail);
    total_percents += hsl.GetTopScore().GetPercentDP();
  }

  return total_percents;
}

float Profile::GetCoursesPercentComplete(
    StepsType st, CourseDifficulty cd) const {
  return GetCoursesActual(st, cd) / GetCoursesPossible(st, cd);
}

float Profile::GetSongsAndCoursesPercentCompleteAllDifficulties(
    StepsType st) const {
  float actual = 0;
  float possible = 0;
  FOREACH_ENUM(Difficulty, d) {
    actual += GetSongsActual(st, d);
    possible += GetSongsPossible(st, d);
  }
  FOREACH_ENUM(CourseDifficulty, d) {
    actual += GetCoursesActual(st, d);
    possible += GetCoursesPossible(st, d);
  }
  return actual / possible;
}

int Profile::GetSongNumTimesPlayed(const Song* song) const {
  SongID song_id;
  song_id.FromSong(song);
  return GetSongNumTimesPlayed(song_id);
}

int Profile::GetSongNumTimesPlayed(const SongID& song_id) const {
  const HighScoresForASong* song = GetHighScoresForASong(song_id);
  if (song == nullptr) {
    return 0;
  }

  int total_num_times_played = 0;
  for (const std::pair<const StepsID, HighScoresForASteps>& j :
       song->steps_high_scores_) {
    const HighScoresForASteps& steps = j.second;

    total_num_times_played += steps.hsl_.GetNumTimesPlayed();
  }
  return total_num_times_played;
}

/*
 * Get the profile default modifiers.  Return true if set, in which case
 * sModifiersOut will be set.  Return false if no modifier string is set, in
 * which case the theme defaults should be used.  Note that the null string
 * means "no modifiers are active", which is distinct from no modifier string
 * being set at all.
 *
 * In practice, we get the default modifiers from the theme the first time a
 * game is played, and from the profile every time thereafter.
 */
bool Profile::GetDefaultModifiers(
    const Game* game_type, std::string& modifiers_out) const {
  std::map<std::string, std::string>::const_iterator it;
  it = default_modifiers_.find(game_type->name_);
  if (it == default_modifiers_.end()) {
    return false;
  }
  modifiers_out = it->second;
  return true;
}

void Profile::SetDefaultModifiers(
    const Game* game_type, const std::string& modifiers) {
  if (modifiers == "") {
    default_modifiers_.erase(game_type->name_);
  } else {
    default_modifiers_[game_type->name_] = modifiers;
  }
}

bool Profile::IsCodeUnlocked(std::string unlock_entry_id) const {
  return unlocked_entry_ids_.find(unlock_entry_id) != unlocked_entry_ids_.end();
}

Song* Profile::GetMostPopularSong() const {
  int max_num_times_played = 0;
  SongID id;
  for (const std::pair<const SongID, HighScoresForASong>& i :
       song_high_scores_) {
    int num_times_played = i.second.GetNumTimesPlayed();
    if (i.first.ToSong() != nullptr &&
        num_times_played > max_num_times_played) {
      id = i.first;
      max_num_times_played = num_times_played;
    }
  }

  return id.ToSong();
}

Course* Profile::GetMostPopularCourse() const {
  int max_num_times_played = 0;
  CourseID id;
  for (const std::pair<const CourseID, HighScoresForACourse>& i :
       course_high_scores_) {
    int num_times_played = i.second.GetNumTimesPlayed();
    if (i.first.ToCourse() != nullptr &&
        num_times_played > max_num_times_played) {
      id = i.first;
      max_num_times_played = num_times_played;
    }
  }

  return id.ToCourse();
}

// Steps high scores
void Profile::AddStepsHighScore(
    const Song* song, const Steps* steps, HighScore hs, int& index_out) {
  GetStepsHighScoreList(song, steps).AddHighScore(hs, index_out, IsMachine());
}

const HighScoreList& Profile::GetStepsHighScoreList(
    const Song* song, const Steps* steps) const {
  return ((Profile*)this)->GetStepsHighScoreList(song, steps);
}

HighScoreList& Profile::GetStepsHighScoreList(
    const Song* p_song, const Steps* p_steps) {
  SongID song_id;
  song_id.FromSong(p_song);

  StepsID steps_id;
  steps_id.FromSteps(p_steps);

  HighScoresForASong& hs_song =
      song_high_scores_[song_id];  // operator[] inserts into map
  HighScoresForASteps& hs_steps =
      hs_song.steps_high_scores_[steps_id];  // operator[] inserts into map

  return hs_steps.hsl_;
}

DateTime Profile::GetSongLastPlayedDateTime(const Song* song) const {
  SongID id;
  id.FromSong(song);
  std::map<SongID, HighScoresForASong>::const_iterator iter =
      song_high_scores_.find(id);

  // don't call this unless has been played once
  ASSERT(iter != song_high_scores_.end());
  ASSERT(!iter->second.steps_high_scores_.empty());

  DateTime latest;  // starts out zeroed
  for (const std::pair<const StepsID, HighScoresForASteps>& i :
       iter->second.steps_high_scores_) {
    const HighScoreList& hsl = i.second.hsl_;
    if (hsl.GetNumTimesPlayed() == 0) {
      continue;
    }
    if (latest < hsl.GetLastPlayed()) {
      latest = hsl.GetLastPlayed();
    }
  }
  return latest;
}

bool Profile::HasPassedSteps(const Song* song, const Steps* steps) const {
  const HighScoreList& hsl = GetStepsHighScoreList(song, steps);
  Grade grade = hsl.GetTopScore().GetGrade();
  switch (grade) {
    case Grade_Failed:
    case Grade_NoData:
      return false;
    default:
      return true;
  }
}

bool Profile::HasPassedAnyStepsInSong(const Song* song) const {
  const auto& steps = song->GetAllSteps();
  return std::any_of(steps.begin(), steps.end(), [&](const Steps* s) {
    return HasPassedSteps(song, s);
  });
}

void Profile::IncrementStepsPlayCount(const Song* song, const Steps* steps) {
  DateTime now = DateTime::GetNowDate();
  GetStepsHighScoreList(song, steps).IncrementPlayCount(now);
}

void Profile::GetGrades(
    const Song* p_song, StepsType st, int counts[NUM_Grade]) const {
  SongID song_id;
  song_id.FromSong(p_song);

  memset(counts, 0, sizeof(int) * NUM_Grade);
  const HighScoresForASong* hs_song = GetHighScoresForASong(song_id);
  if (hs_song == nullptr) {
    return;
  }

  FOREACH_ENUM(Grade, g) {
    for (const std::pair<const StepsID, HighScoresForASteps>& it :
         hs_song->steps_high_scores_) {
      const StepsID& id = it.first;
      if (!id.MatchesStepsType(st)) {
        continue;
      }

      const HighScoresForASteps& steps = it.second;
      if (steps.hsl_.GetTopScore().GetGrade() == g) {
        counts[g]++;
      }
    }
  }
}

// Course high scores
void Profile::AddCourseHighScore(
    const Course* course, const Trail* trail, HighScore hs, int& index_out) {
  GetCourseHighScoreList(course, trail)
      .AddHighScore(hs, index_out, IsMachine());
}

const HighScoreList& Profile::GetCourseHighScoreList(
    const Course* course, const Trail* trail) const {
  return ((Profile*)this)->GetCourseHighScoreList(course, trail);
}

HighScoreList& Profile::GetCourseHighScoreList(
    const Course* p_course, const Trail* p_trail) {
  CourseID course_id;
  course_id.FromCourse(p_course);

  TrailID trail_id;
  trail_id.FromTrail(p_trail);

  HighScoresForACourse& hs_course =
      course_high_scores_[course_id];  // operator[] inserts into map
  HighScoresForATrail& hs_trail =
      hs_course.trail_high_scores_[trail_id];  // operator[] inserts into map

  return hs_trail.hsl_;
}

int Profile::GetCourseNumTimesPlayed(const Course* course) const {
  CourseID course_id;
  course_id.FromCourse(course);

  return GetCourseNumTimesPlayed(course_id);
}

int Profile::GetCourseNumTimesPlayed(const CourseID& course_id) const {
  const HighScoresForACourse* course = GetHighScoresForACourse(course_id);
  if (course == nullptr) {
    return 0;
  }

  int total_num_times_played = 0;
  for (const std::pair<const TrailID, HighScoresForATrail>& j :
       course->trail_high_scores_) {
    const HighScoresForATrail& trail = j.second;

    total_num_times_played += trail.hsl_.GetNumTimesPlayed();
  }
  return total_num_times_played;
}

DateTime Profile::GetCourseLastPlayedDateTime(const Course* course) const {
  CourseID id;
  id.FromCourse(course);
  std::map<CourseID, HighScoresForACourse>::const_iterator iter =
      course_high_scores_.find(id);

  // don't call this unless has been played once
  ASSERT(iter != course_high_scores_.end());
  ASSERT(!iter->second.trail_high_scores_.empty());

  DateTime latest;  // starts out zeroed
  for (const std::pair<const TrailID, HighScoresForATrail>& i :
       iter->second.trail_high_scores_) {
    const HighScoreList& hsl = i.second.hsl_;
    if (hsl.GetNumTimesPlayed() == 0) {
      continue;
    }
    if (latest < hsl.GetLastPlayed()) {
      latest = hsl.GetLastPlayed();
    }
  }
  return latest;
}

void Profile::IncrementCoursePlayCount(
    const Course* course, const Trail* trail) {
  DateTime now = DateTime::GetNowDate();
  GetCourseHighScoreList(course, trail).IncrementPlayCount(now);
}

void Profile::GetAllUsedHighScoreNames(std::set<std::string>& names) {
#define GET_NAMES_FROM_MAP(                                                \
    main_member, main_key_type, main_value_type, sub_member, sub_key_type, \
    sub_value_type)                                                        \
  for (std::map<main_key_type, main_value_type>::iterator main_entry =     \
           main_member.begin();                                            \
       main_entry != main_member.end(); ++main_entry) {                    \
    for (std::map<sub_key_type, sub_value_type>::iterator sub_entry =      \
             main_entry->second.sub_member.begin();                        \
         sub_entry != main_entry->second.sub_member.end(); ++sub_entry) {  \
      for (std::vector<HighScore>::iterator high_score =                   \
               sub_entry->second.hsl_.high_scores_.begin();                \
           high_score != sub_entry->second.hsl_.high_scores_.end();        \
           ++high_score) {                                                 \
        if (high_score->GetName().size() > 0) {                            \
          names.insert(high_score->GetName());                             \
        }                                                                  \
      }                                                                    \
    }                                                                      \
  }
  GET_NAMES_FROM_MAP(
      song_high_scores_, SongID, HighScoresForASong, steps_high_scores_,
      StepsID, HighScoresForASteps);
  GET_NAMES_FROM_MAP(
      course_high_scores_, CourseID, HighScoresForACourse, trail_high_scores_,
      TrailID, HighScoresForATrail);
#undef GET_NAMES_FROM_MAP
}

// MergeScoresFromOtherProfile has three intended use cases:
// 1.  Restoring scores to the machine profile that were deleted because the
//   songs were not loaded.
// 2.  Migrating a profile from an older version of Stepmania, and adding its
//   scores to the machine profile.
// 3.  Merging two profiles that were separate together.
// In case 1, the various total numbers are still correct, so they should be
//   skipped.  This is why the skip_totals arg exists.
// -Kyz
void Profile::MergeScoresFromOtherProfile(
    Profile* other, bool skip_totals, const std::string& from_dir,
    const std::string& to_dir) {
  if (!skip_totals) {
#define MERGE_FIELD(field_name) field_name += other->field_name;
    MERGE_FIELD(total_sessions_);
    MERGE_FIELD(total_session_seconds_);
    MERGE_FIELD(total_gameplay_seconds_);
    MERGE_FIELD(total_calories_burned_);
    MERGE_FIELD(total_dance_points_);
    MERGE_FIELD(num_extra_stages_passed_);
    MERGE_FIELD(num_extra_stages_failed_);
    MERGE_FIELD(num_toasties_);
    MERGE_FIELD(total_taps_and_holds_);
    MERGE_FIELD(total_jumps_);
    MERGE_FIELD(total_holds_);
    MERGE_FIELD(total_rolls_);
    MERGE_FIELD(total_mines_);
    MERGE_FIELD(total_hands_);
    MERGE_FIELD(total_lifts_);
    FOREACH_ENUM(PlayMode, i) {
      MERGE_FIELD(num_songs_played_by_play_mode_[i]);
      MERGE_FIELD(num_stages_passed_by_play_mode_[i]);
    }
    FOREACH_ENUM(Difficulty, i) {
      MERGE_FIELD(num_songs_played_by_difficulty_[i]);
    }
    for (int i = 0; i < MAX_METER; ++i) {
      MERGE_FIELD(num_songs_played_by_meter_[i]);
    }
    MERGE_FIELD(num_total_songs_played_);
    FOREACH_ENUM(Grade, i) { MERGE_FIELD(num_stages_passed_by_grade_[i]); }
#undef MERGE_FIELD
    for (std::map<DateTime, Calories>::iterator other_cal =
             other->map_day_to_calories_burned_.begin();
         other_cal != other->map_day_to_calories_burned_.end(); ++other_cal) {
      std::map<DateTime, Calories>::iterator this_cal =
          map_day_to_calories_burned_.find(other_cal->first);
      if (this_cal == map_day_to_calories_burned_.end()) {
        map_day_to_calories_burned_[other_cal->first] = other_cal->second;
      } else {
        this_cal->second.cals_ += other_cal->second.cals_;
      }
    }
  }
#define MERGE_SCORES_IN_MEMBER(                                                \
    main_member, main_key_type, main_value_type, sub_member, sub_key_type,     \
    sub_value_type)                                                            \
  for (std::map<main_key_type, main_value_type>::iterator main_entry =         \
           other->main_member.begin();                                         \
       main_entry != other->main_member.end(); ++main_entry) {                 \
    std::map<main_key_type, main_value_type>::iterator this_entry =            \
        main_member.find(main_entry->first);                                   \
    if (this_entry == main_member.end()) {                                     \
      main_member[main_entry->first] = main_entry->second;                     \
    } else {                                                                   \
      for (std::map<sub_key_type, sub_value_type>::iterator sub_entry =        \
               main_entry->second.sub_member.begin();                          \
           sub_entry != main_entry->second.sub_member.end(); ++sub_entry) {    \
        std::map<sub_key_type, sub_value_type>::iterator this_sub =            \
            this_entry->second.sub_member.find(sub_entry->first);              \
        if (this_sub == this_entry->second.sub_member.end()) {                 \
          this_entry->second.sub_member[sub_entry->first] = sub_entry->second; \
        } else {                                                               \
          this_sub->second.hsl_.MergeFromOtherHSL(                             \
              sub_entry->second.hsl_, IsMachine());                            \
        }                                                                      \
      }                                                                        \
    }                                                                          \
  }
  MERGE_SCORES_IN_MEMBER(
      song_high_scores_, SongID, HighScoresForASong, steps_high_scores_,
      StepsID, HighScoresForASteps);
  MERGE_SCORES_IN_MEMBER(
      course_high_scores_, CourseID, HighScoresForACourse, trail_high_scores_,
      TrailID, HighScoresForATrail);
#undef MERGE_SCORES_IN_MEMBER
  // I think the machine profile should not have screenshots merged into it
  // because the intended use case is someone whose profile scores were
  // deleted off the machine by mishap, or a profile being migrated from an
  // older version of Stepmania.  Either way, the screenshots should stay
  // with the profile they came from.
  // In the case where two local profiles are being merged together, the user
  // is probably planning to delete the old profile after the merge, so we
  // want to copy the screenshots over. -Kyz
  if (!IsMachine()) {
    // The old screenshot count is stored so we know where to start in the
    // list when copying the screenshot images.
    size_t old_count = screenshots_.size();
    screenshots_.insert(
        screenshots_.end(), other->screenshots_.begin(),
        other->screenshots_.end());
    for (size_t sid = old_count; sid < screenshots_.size(); ++sid) {
      std::string old_path =
          from_dir + "Screenshots/" + screenshots_[sid].file_name_;
      std::string new_path =
          to_dir + "Screenshots/" + screenshots_[sid].file_name_;
      // Only move the old screenshot over if it exists and won't stomp an
      // existing screenshot.
      if (FILEMAN->DoesFileExist(old_path) &&
          (!FILEMAN->DoesFileExist(new_path))) {
        FILEMAN->Move(old_path, new_path);
      }
    }
    // The screenshots are kept sorted by date for ease of use, and
    // duplicates are removed because they come from the user mistakenly
    // merging a second time. -Kyz
    std::sort(screenshots_.begin(), screenshots_.end());
    std::vector<Screenshot>::iterator unique_end =
        std::unique(screenshots_.begin(), screenshots_.end());
    screenshots_.erase(unique_end, screenshots_.end());
  }
}

void Profile::swap(Profile& other) {
  // Type is skipped because this is meant to be used only on matching types,
  // to move profiles after the priorities have been assigned. -Kyz
  // A bit of a misnomer, since it actually works on any type that has its
  // own swap function, which includes the standard containers.
#define SWAP_STR_MEMBER(member_name) member_name.swap(other.member_name)
#define SWAP_GENERAL(member_name) std::swap(member_name, other.member_name)
#define SWAP_ARRAY(member_name, size)                \
  for (int i = 0; i < size; ++i) {                   \
    std::swap(member_name[i], other.member_name[i]); \
  }                                                  \
  SWAP_GENERAL(list_priority_);
  SWAP_STR_MEMBER(display_name_);
  SWAP_STR_MEMBER(character_id_);
  SWAP_STR_MEMBER(last_used_high_score_name_);
  SWAP_GENERAL(weight_pounds_);
  SWAP_GENERAL(voomax_);
  SWAP_GENERAL(birth_year_);
  SWAP_GENERAL(ignore_step_count_calories_);
  SWAP_GENERAL(is_male_);
  SWAP_STR_MEMBER(guid_);
  SWAP_GENERAL(current_combo_);
  SWAP_GENERAL(total_sessions_);
  SWAP_GENERAL(total_session_seconds_);
  SWAP_GENERAL(total_gameplay_seconds_);
  SWAP_GENERAL(total_calories_burned_);
  SWAP_GENERAL(goal_type_);
  SWAP_GENERAL(goal_calories_);
  SWAP_GENERAL(goal_seconds_);
  SWAP_GENERAL(total_dance_points_);
  SWAP_GENERAL(num_extra_stages_passed_);
  SWAP_GENERAL(num_extra_stages_failed_);
  SWAP_GENERAL(num_toasties_);
  SWAP_GENERAL(total_taps_and_holds_);
  SWAP_GENERAL(total_jumps_);
  SWAP_GENERAL(total_holds_);
  SWAP_GENERAL(total_rolls_);
  SWAP_GENERAL(total_mines_);
  SWAP_GENERAL(total_hands_);
  SWAP_GENERAL(total_lifts_);
  SWAP_GENERAL(new_profile_);
  SWAP_STR_MEMBER(unlocked_entry_ids_);
  SWAP_STR_MEMBER(last_played_machine_guid_);
  SWAP_GENERAL(creation_time_);
  SWAP_GENERAL(last_played_date_);
  SWAP_ARRAY(num_songs_played_by_play_mode_, NUM_PlayMode);
  SWAP_STR_MEMBER(num_songs_played_by_style_);
  SWAP_ARRAY(num_songs_played_by_difficulty_, NUM_Difficulty);
  SWAP_ARRAY(num_songs_played_by_meter_, MAX_METER + 1);
  SWAP_GENERAL(num_total_songs_played_);
  SWAP_ARRAY(num_stages_passed_by_play_mode_, NUM_PlayMode);
  SWAP_ARRAY(num_stages_passed_by_grade_, NUM_Grade);
  SWAP_GENERAL(user_table_);
  SWAP_STR_MEMBER(song_high_scores_);
  SWAP_STR_MEMBER(course_high_scores_);
  for (int st = 0; st < NUM_StepsType; ++st) {
    SWAP_ARRAY(category_high_scores_[st], NUM_RankingCategory);
  }
  SWAP_STR_MEMBER(screenshots_);
  SWAP_STR_MEMBER(map_day_to_calories_burned_);
#undef SWAP_STR_MEMBER
#undef SWAP_GENERAL
#undef SWAP_ARRAY
}

// Category high scores
void Profile::AddCategoryHighScore(
    StepsType st, RankingCategory rc, HighScore hs, int& index_out) {
  category_high_scores_[st][rc].AddHighScore(hs, index_out, IsMachine());
}

const HighScoreList& Profile::GetCategoryHighScoreList(
    StepsType st, RankingCategory rc) const {
  return ((Profile*)this)->category_high_scores_[st][rc];
}

HighScoreList& Profile::GetCategoryHighScoreList(
    StepsType st, RankingCategory rc) {
  return category_high_scores_[st][rc];
}

int Profile::GetCategoryNumTimesPlayed(StepsType st) const {
  int num_times_played = 0;
  FOREACH_ENUM(RankingCategory, rc)
  num_times_played += category_high_scores_[st][rc].GetNumTimesPlayed();
  return num_times_played;
}

void Profile::IncrementCategoryPlayCount(StepsType st, RankingCategory rc) {
  DateTime now = DateTime::GetNowDate();
  category_high_scores_[st][rc].IncrementPlayCount(now);
}

namespace {

template <typename EnumT, typename ToStringFn>
void WriteEnumCounts(
    XmlWriter& writer, std::string_view tag, const int* counts, EnumT count,
    ToStringFn to_string) {
  writer.BeginElement(tag);
  for (int i = 0; i < static_cast<int>(count); ++i) {
    if (!counts[i]) {
      continue;
    }
    writer.Element(to_string(static_cast<EnumT>(i)), counts[i]);
  }
  writer.EndElement();
}

template <typename EnumT, typename ToStringFn>
bool LoadEnumCounts(
    XmlReader& reader, int* counts, EnumT count, ToStringFn to_string) {
  if (reader.EnterElement()) {
    while (reader.NextChild()) {
      std::string_view name = reader.Name();
      for (int i = 0; i < static_cast<int>(count); ++i) {
        if (name == to_string(static_cast<EnumT>(i))) {
          if (!reader.ReadInt(counts[i])) {
            return false;
          }
          break;
        }
      }
    }
  }
  return !reader.HasError();
}

bool ReadSingleAttr(
    XmlReader& reader, std::string_view attr, std::string& out, bool& found) {
  found = false;
  std::string_view name;
  std::string_view val;
  while (reader.NextAttribute(name, val)) {
    if (name == attr) {
      out.assign(val.data(), val.size());
      found = true;
    }
  }
  return !reader.HasError();
}

template <typename GetHslFn>
bool LoadChildHighScoreList(
    XmlReader& reader, bool& found_out, GetHslFn get_hsl) {
  found_out = false;
  if (reader.EnterElement()) {
    while (reader.NextChild()) {
      if (!found_out && reader.Name() == "HighScoreList") {
        found_out = true;
        if (!get_hsl().LoadFromXml(reader)) {
          return false;
        }
      }
    }
  }
  return !reader.HasError();
}

}  // namespace

// Loading and saving
#define WARN_PARSER \
  ShowWarningOrTrace(__FILE__, __LINE__, "Error parsing file.", true)
#define WARN_AND_CONTINUE \
  {                       \
    WARN_PARSER;          \
    continue;             \
  }
#define WARN_M(m)     \
  ShowWarningOrTrace( \
      __FILE__, __LINE__, std::string("Error parsing file: ") + (m), true)
#define WARN_AND_CONTINUE_M(m) \
  {                            \
    WARN_M(m);                 \
    continue;                  \
  }

void Profile::LoadCustomFunction(std::string dir, PlayerNumber pn) {
  /* Get the theme's custom load function:
   *   [Profile]
   *   CustomLoadFunction=function(profile, profileDir) ... end
   */
  Lua* L = LUA->Get();
  LuaReference custom_load_func =
      THEME->GetMetricR("Profile", "CustomLoadFunction");
  custom_load_func.PushSelf(L);
  ASSERT_M(!lua_isnil(L, -1), "CustomLoadFunction not defined");

  // Pass profile and profile directory as arguments
  this->PushSelf(L);
  LuaHelpers::Push(L, dir);
  if (pn == PlayerNumber_Invalid) {
    lua_pushnil(L);
  } else {
    Enum::Push(L, pn);
  }

  // Run it
  std::string error = "Error running CustomLoadFunction: ";
  LuaHelpers::RunScriptOnStack(L, error, 3, 0, true);

  LUA->Release(L);
}

bool Profile::HandleStatsPrefixChange(std::string dir, bool require_signature) {
  // Temp variables to preserve stuff across the reload.
  // Some stuff intentionally left out because the original reason for the
  // stats prefix was to allow scores from different game types to coexist.
  std::string display_name = display_name_;
  std::string character_id = character_id_;
  std::string last_high_score_name = last_used_high_score_name_;
  int weight = weight_pounds_;
  float voomax = voomax_;
  int birth_year = birth_year_;
  bool ignore_step_cal = ignore_step_count_calories_;
  bool male = is_male_;
  ProfileType type = type_;
  int priority = list_priority_;
  std::string guid = guid_;
  std::map<std::string, std::string> default_mods = default_modifiers_;
  SortOrder sort_order = sort_order_;
  Difficulty last_diff = last_difficulty_;
  CourseDifficulty last_course_diff = last_course_difficulty_;
  StepsType last_stepstype = last_steps_type_;
  SongID last_song = last_song_;
  CourseID last_course = last_course_;
  int total_sessions = total_sessions_;
  int total_session_seconds = total_session_seconds_;
  int total_gameplay_seconds = total_gameplay_seconds_;
  float total_calories_burned = total_calories_burned_;
  LuaTable user_table = user_table_;
  bool need_to_create_file = false;
  if (IsAFile(dir + PROFILEMAN->GetStatsPrefix() + STATS_XML)) {
    LoadAllFromDir(dir, require_signature);
  } else {
    ClearStats();
    need_to_create_file = true;
  }
  display_name_ = display_name;
  character_id_ = character_id;
  last_used_high_score_name_ = last_high_score_name;
  weight_pounds_ = weight;
  voomax_ = voomax;
  birth_year_ = birth_year;
  ignore_step_count_calories_ = ignore_step_cal;
  is_male_ = male;
  type_ = type;
  list_priority_ = priority;
  guid_ = guid;
  default_modifiers_ = default_mods;
  sort_order_ = sort_order;
  last_difficulty_ = last_diff;
  last_course_difficulty_ = last_course_diff;
  last_steps_type_ = last_stepstype;
  last_song_ = last_song;
  total_sessions_ = total_sessions;
  total_session_seconds_ = total_session_seconds;
  total_gameplay_seconds_ = total_gameplay_seconds;
  total_calories_burned_ = total_calories_burned;
  user_table_ = user_table;
  if (need_to_create_file) {
    return SaveAllToDir(dir, require_signature);
  }

  return true;
}

ProfileLoadResult Profile::LoadAllFromDir(
    std::string dir, bool require_signature) {
  LOG->Trace("Profile::LoadAllFromDir( %s )", dir.c_str());

  ASSERT(Right(dir, 1) == "/");

  InitAll();

  LoadTypeFromDir(dir);
  // Not critical if this fails
  LoadEditableDataFromDir(dir);

  ProfileLoadResult ret = LoadStatsFromDir(dir, require_signature);
  if (ret != ProfileLoadResult_Success) {
    return ret;
  }

  LoadCustomFunction(dir, PlayerNumber_Invalid);

  return ProfileLoadResult_Success;
}

// Custom songs are not stored with all the normal songs because walking the
// entire song list to remove custom songs when unloading the profile is
// wasteful. -Kyz

void Profile::LoadSongsFromDir(
    const std::string& dir, ProfileSlot prof_slot, bool is_memory_card) {
  // Custom songs not enabled or not loading from MemoryCard
  if (!PREFSMAN->custom_songs_enable_ || !is_memory_card) {
    return;
  }

  std::string songs_folder = dir + "Songs";

  if (!FILEMAN->DoesFileExist(songs_folder)) {
    LOG->Trace("No songs folder in profile.");
    return;
  }

  LOG->Trace("Found songs folder in profile.");
  RageTimer song_load_start_time;
  song_load_start_time.Touch();

  // first level -> can be packs or single songs
  std::vector<std::string> first_level_folders;
  FILEMAN->GetDirListing(songs_folder + "/*", first_level_folders, true, true);

  // Songs empty
  if (first_level_folders.empty()) {
    LOG->Trace("No custom songs in profile.");
    return;
  }

  StripCvsAndSvn(first_level_folders);
  StripMacResourceForks(first_level_folders);

  groups_.clear();
  groups_.emplace_back(new Group(songs_folder, "", prof_slot));

  std::vector<std::string> all_songs_dirs;

  for (const std::string& folder_first_level : first_level_folders) {
    std::vector<std::string> second_level_folders;

    FILEMAN->GetDirListing(
        folder_first_level + "/*", second_level_folders, true, true);

    // no second level -> is a song folder
    if (second_level_folders.empty()) {
      all_songs_dirs.push_back(folder_first_level);
    }
    // is a pack
    else {
      // create group -> need to check at the end if has songs
      groups_.emplace_back(new Group(
          folder_first_level, Basename(folder_first_level), prof_slot));

      all_songs_dirs.insert(
          all_songs_dirs.end(), second_level_folders.begin(),
          second_level_folders.end());
    }
  }

  LOG->Trace("Found %i songs in profile.", int(all_songs_dirs.size()));

  // Only songs that are successfully loaded count towards the limit. -Kyz
  for (std::string& song_dir : all_songs_dirs) {
    if (songs_.size() >= PREFSMAN->custom_songs_max_count_) {
      break;
    }
    if (song_load_start_time.Ago() > PREFSMAN->custom_songs_load_timeout_) {
      break;
    }

    auto song = std::make_unique<Song>();
    if (!song->LoadFromSongDir(song_dir, false, prof_slot)) {
      LOG->Trace("Song %s failed to load.", song_dir.c_str());
      continue;
    }

    song->SetEnabled(true);
    songs_.push_back(song.get());

    // link songs with groupName to find them easily
    songs_groups_[song->group_name_].push_back(song.release());
  }

  float load_time = song_load_start_time.Ago();
  LOG->Trace(
      "Successfully loaded %zu songs in %.6f from profile.", songs_.size(),
      load_time);

  // no songs
  if (songs_.empty()) {
    groups_.clear();
    LOG->Trace("No valid songs were loaded.");
    return;
  }

  // Remove groups with no songs
  for (int i = int(groups_.size()) - 1; i >= 0; --i) {
    Group* group = groups_[i];

    if (songs_groups_.find(group->GetGroupName()) == songs_groups_.end()) {
      delete group;
      groups_.erase(groups_.begin() + i);
    }
  }
}

ProfileLoadResult Profile::LoadStatsFromDir(
    std::string dir, bool require_signature) {
  dir = dir + PROFILEMAN->GetStatsPrefix();
  // Check for the existance of stats.xml
  std::string fn = dir + STATS_XML;
  bool compressed = false;
  if (!IsAFile(fn)) {
    // Check for the existance of stats.xml.gz
    fn = dir + STATS_XML_GZ;
    compressed = true;
    if (!IsAFile(fn)) {
      return ProfileLoadResult_FailedNoProfile;
    }
  }

  int i_error;
  std::unique_ptr<RageFileBasic> file(
      FILEMAN->Open(fn, RageFile::READ, i_error));
  if (file.get() == nullptr) {
    LOG->Trace("Error opening %s: %s", fn.c_str(), strerror(i_error));
    return ProfileLoadResult_FailedTampered;
  }

  if (compressed) {
    std::string s_error;
    uint32_t crc32;
    RageFileObjInflate* inflate = GunzipFile(file.release(), s_error, &crc32);
    if (inflate == nullptr) {
      LOG->Trace("Error opening %s: %s", fn.c_str(), s_error.c_str());
      return ProfileLoadResult_FailedTampered;
    }

    file.reset(inflate);
  }

  // Don't load unreasonably large stats.xml files.
  if (!IsMachine())  // only check stats coming from the player
  {
    int bytes = file->GetFileSize();
    if (bytes > MAX_PLAYER_STATS_XML_SIZE_BYTES) {
      LuaHelpers::ReportScriptErrorFmt(
          "The file '%s' is unreasonably large.  It won't be loaded.",
          fn.c_str());
      return ProfileLoadResult_FailedTampered;
    }
  }

  if (require_signature) {
    std::string stats_xml_sig_file = fn + SIGNATURE_APPEND;
    std::string dont_share_file = dir + DONT_SHARE_SIG;

    LOG->Trace(
        "Verifying don't share signature \"%s\" against \"%s\"",
        dont_share_file.c_str(), stats_xml_sig_file.c_str());
    // verify the stats.xml signature with the "don't share" file
    if (!CryptManager::VerifyFileWithFile(
            stats_xml_sig_file, dont_share_file)) {
      LuaHelpers::ReportScriptErrorFmt(
          "The don't share check for '%s' failed.  Data will be ignored.",
          stats_xml_sig_file.c_str());
      return ProfileLoadResult_FailedTampered;
    }
    LOG->Trace("Done.");

    // verify stats.xml
    LOG->Trace("Verifying stats.xml signature");
    if (!CryptManager::VerifyFileWithFile(fn, stats_xml_sig_file)) {
      LuaHelpers::ReportScriptErrorFmt(
          "The signature check for '%s' failed.  Data will be ignored.",
          fn.c_str());
      return ProfileLoadResult_FailedTampered;
    }
    LOG->Trace("Done.");
  }

  LOG->Trace("Loading %s", fn.c_str());
  std::string xml_data;
  if (file->Read(xml_data) == -1) {
    std::string warning =
        ssprintf("XML: LoadFromFile failed: %s", file->GetError().c_str());
    LuaHelpers::ReportScriptError(warning, "XML_PARSE_ERROR");
    return ProfileLoadResult_FailedTampered;
  }

  XmlReader reader(xml_data);
  ProfileLoadResult result = LoadStatsXml(reader);
  if (reader.HasError()) {
    std::string warning =
        ssprintf("XML: LoadFromFile failed: %s", reader.GetError().c_str());
    LuaHelpers::ReportScriptError(warning, "XML_PARSE_ERROR");
    return ProfileLoadResult_FailedTampered;
  }
  LOG->Trace("Done.");

  return result;
}

void Profile::LoadTypeFromDir(std::string dir) {
  type_ = ProfileType_Normal;
  list_priority_ = 0;
  creation_time_.Init();
  last_played_date_.Init();
  std::string fn = dir + TYPE_INI;
  if (FILEMAN->DoesFileExist(fn)) {
    IniFile ini;
    if (ini.ReadFile(fn)) {
      const XNode* data = ini.GetChild("ListPosition");
      if (data != nullptr) {
        std::string type_str;
        if (data->GetAttrValue("Type", type_str)) {
          type_ = StringToProfileType(type_str);
          if (type_ >= NUM_ProfileType) {
            type_ = ProfileType_Normal;
          }
        }
        data->GetAttrValue("Priority", list_priority_);
        std::string creation_date_str;
        if (data->GetAttrValue("CreationTime", creation_date_str)) {
          creation_time_.FromString(creation_date_str);
        }
        std::string date_str;
        if (data->GetAttrValue("LastPlayedDate", date_str)) {
          last_played_date_.FromString(date_str);
        }
        // Backward compatibility for profiles created before CreationTime
        // existed in Type.ini.
        if (creation_time_ == DateTime()) {
          creation_time_ = last_played_date_;
        }
      }
    }
  }
}

ProfileLoadResult Profile::LoadStatsXml(XmlReader& reader) {
  if (!reader.NextRoot()) {
    if (!reader.HasError()) {
      WARN_M(std::string());
    }
    return ProfileLoadResult_FailedTampered;
  }

  /* The placeholder stats.xml file has an <html> tag. Don't load it,
   * but don't warn about it. */
  if (reader.Name() == "html") {
    return ProfileLoadResult_FailedNoProfile;
  }

  if (reader.Name() != "Stats") {
    WARN_M(std::string(reader.Name()));
    return ProfileLoadResult_FailedTampered;
  }

  struct Section {
    const char* name;
    bool (Profile::*loader)(XmlReader&);
    bool seen;
  };
  Section sections[] = {
      {"GeneralData", &Profile::LoadGeneralData, false},
      {"SongScores", &Profile::LoadSongScores, false},
      {"CourseScores", &Profile::LoadCourseScores, false},
      {"CategoryScores", &Profile::LoadCategoryScores, false},
      {"ScreenshotData", &Profile::LoadScreenshotData, false},
      {"CalorieData", &Profile::LoadCalorieData, false},
  };

  if (reader.EnterElement()) {
    while (reader.NextChild()) {
      std::string_view name = reader.Name();
      for (Section& s : sections) {
        if (name == s.name) {
          if (!s.seen) {
            s.seen = true;
            if (!(this->*s.loader)(reader)) {
              return ProfileLoadResult_FailedTampered;
            }
          }
          break;
        }
      }
    }
  }
  if (reader.HasError()) {
    return ProfileLoadResult_FailedTampered;
  }

  for (const Section& s : sections) {
    if (!s.seen) {
      LOG->Warn("Failed to read section %s", s.name);
    }
  }

  return ProfileLoadResult_Success;
}

bool Profile::SaveAllToDir(std::string dir, bool sign_data) const {
  last_played_machine_guid_ = PROFILEMAN->GetMachineProfile()->guid_;
  last_played_date_ = DateTime::GetNowDate();

  SaveTypeToDir(dir);
  // Save editable.ini
  SaveEditableDataToDir(dir);

  bool saved = SaveStatsXmlToDir(dir, sign_data);

  SaveStatsWebPageToDir(dir);

  // Empty directories if none exist.
  if (ProfileManager::profile_step_edits_) {
    FILEMAN->CreateDir(dir + EDIT_STEPS_SUBDIR);
  }
  if (ProfileManager::profile_course_edits_) {
    FILEMAN->CreateDir(dir + EDIT_COURSES_SUBDIR);
  }
  if (PREFSMAN->custom_songs_enable_) {
    FILEMAN->CreateDir(dir + SONGS_SUBDIR);
  }
  FILEMAN->CreateDir(dir + SCREENSHOTS_SUBDIR);
  FILEMAN->CreateDir(dir + RIVAL_SUBDIR);

  /* Get the theme's custom save function:
   *   [Profile]
   *   CustomSaveFunction=function(profile, profileDir) ... end
   */
  Lua* L = LUA->Get();
  LuaReference custom_save_func =
      THEME->GetMetricR("Profile", "CustomSaveFunction");
  custom_save_func.PushSelf(L);
  ASSERT_M(!lua_isnil(L, -1), "CustomSaveFunction not defined");

  // Pass profile and profile directory as arguments
  const_cast<Profile*>(this)->PushSelf(L);
  LuaHelpers::Push(L, dir);

  // Run it
  std::string error = "Error running CustomSaveFunction: ";
  LuaHelpers::RunScriptOnStack(L, error, 2, 0, true);

  LUA->Release(L);

  return saved;
}

void Profile::WriteStatsXml(XmlWriter& writer) const {
  writer.WriteHeader();
  writer.BeginElement("Stats");

  WriteGeneralData(writer);
  WriteSongScores(writer);
  WriteCourseScores(writer);
  WriteCategoryScores(writer);
  WriteScreenshotData(writer);
  WriteCalorieData(writer);
  if (SHOW_COIN_DATA.GetValue() && IsMachine()) {
    WriteCoinData(writer);
  }

  writer.EndElement();
  writer.WriteNewline();
}

bool Profile::SaveStatsXmlToDir(std::string dir, bool sign_data) const {
  LOG->Trace("SaveStatsXmlToDir: %s", dir.c_str());

  dir = dir + PROFILEMAN->GetStatsPrefix();
  // Save stats.xml
  std::string fn = dir + (g_bProfileDataCompress ? STATS_XML_GZ : STATS_XML);

  {
    RageFile f;
    if (!f.Open(fn, RageFile::WRITE)) {
      LuaHelpers::ReportScriptErrorFmt(
          "Couldn't open %s for writing: %s", fn.c_str(), f.GetError().c_str());
      return false;
    }

    if (g_bProfileDataCompress) {
      RageFileObjGzip gzip(&f);
      gzip.Start();
      XmlWriter writer(gzip, /*write_tabs=*/false);
      WriteStatsXml(writer);
      if (!writer.Flush()) {
        return false;
      }

      if (gzip.Finish() == -1) {
        return false;
      }
    } else {
      XmlWriter writer(f, /*write_tabs=*/false);
      WriteStatsXml(writer);
      if (!writer.Flush()) {
        return false;
      }
    }
  }

  // After successfully saving, remove any stray file in the alternate format.
  const std::string& stray = g_bProfileDataCompress ? STATS_XML : STATS_XML_GZ;
  if (FILEMAN->IsAFile(dir + stray)) {
    FILEMAN->Remove(dir + stray);
  }

  if (sign_data) {
    std::string stats_xml_sig_file = fn + SIGNATURE_APPEND;
    CryptManager::SignFileToFile(fn, stats_xml_sig_file);

    // Save the "don't share" file
    std::string dont_share_file = dir + DONT_SHARE_SIG;
    CryptManager::SignFileToFile(stats_xml_sig_file, dont_share_file);
  }

  return true;
}

void Profile::SaveTypeToDir(std::string dir) const {
  IniFile ini;
  if (creation_time_ == DateTime()) {
    creation_time_ = DateTime::GetNowDateTime();
  }
  ini.SetValue("ListPosition", "Type", ProfileTypeToString(type_));
  ini.SetValue("ListPosition", "Priority", list_priority_);
  ini.SetValue("ListPosition", "CreationTime", creation_time_.GetString());
  ini.SetValue(
      "ListPosition", "LastPlayedDate", DateTime::GetNowDateTime().GetString());
  ini.WriteFile(dir + TYPE_INI);
}

void Profile::SaveEditableDataToDir(std::string dir) const {
  IniFile ini;

  ini.SetValue("Editable", "DisplayName", display_name_);
  ini.SetValue("Editable", "CharacterID", character_id_);
  ini.SetValue("Editable", "LastUsedHighScoreName", last_used_high_score_name_);
  ini.SetValue("Editable", "WeightPounds", weight_pounds_);
  ini.SetValue("Editable", "Voomax", voomax_);
  ini.SetValue("Editable", "BirthYear", birth_year_);
  ini.SetValue(
      "Editable", "IgnoreStepCountCalories", ignore_step_count_calories_);
  ini.SetValue("Editable", "IsMale", is_male_);

  ini.WriteFile(dir + EDITABLE_INI);
}

void Profile::WriteGeneralData(XmlWriter& writer) const {
  writer.BeginElement("GeneralData");

  // TRICKY: These are write-only elements that are normally never read again.
  // This data is required by other apps (like internet ranking), but is
  // redundant to the game app.
  writer.Element("DisplayName", GetDisplayNameOrHighScoreName());
  writer.Element("CharacterID", character_id_);
  writer.Element("LastUsedHighScoreName", last_used_high_score_name_);
  writer.Element("WeightPounds", weight_pounds_);
  writer.Element("Voomax", voomax_);
  writer.Element("BirthYear", birth_year_);
  writer.Element("IgnoreStepCountCalories", ignore_step_count_calories_);
  writer.Element("IsMale", is_male_);

  writer.Element("IsMachine", IsMachine());

  writer.Element("Guid", guid_);
  writer.Element("SortOrder", SortOrderToString(sort_order_));
  writer.Element("LastDifficulty", DifficultyToString(last_difficulty_));
  writer.Element(
      "LastCourseDifficulty", DifficultyToString(last_course_difficulty_));
  if (last_steps_type_ != StepsType_Invalid) {
    writer.Element(
        "LastStepsType", GAMEMAN->GetStepsTypeInfo(last_steps_type_).name_);
  }
  last_song_.WriteToXml(writer);
  last_course_.WriteToXml(writer);
  writer.Element("CurrentCombo", current_combo_);
  writer.Element("TotalSessions", total_sessions_);
  writer.Element("TotalSessionSeconds", total_session_seconds_);
  writer.Element("TotalGameplaySeconds", total_gameplay_seconds_);
  writer.Element("TotalCaloriesBurned", total_calories_burned_);
  writer.Element("GoalType", static_cast<int>(goal_type_));
  writer.Element("GoalCalories", goal_calories_);
  writer.Element("GoalSeconds", goal_seconds_);
  writer.Element("LastPlayedMachineGuid", last_played_machine_guid_);
  writer.Element("LastPlayedDate", last_played_date_.GetString());
  writer.Element("TotalDancePoints", total_dance_points_);
  writer.Element("NumExtraStagesPassed", num_extra_stages_passed_);
  writer.Element("NumExtraStagesFailed", num_extra_stages_failed_);
  writer.Element("NumToasties", num_toasties_);
  writer.Element("TotalTapsAndHolds", total_taps_and_holds_);
  writer.Element("TotalJumps", total_jumps_);
  writer.Element("TotalHolds", total_holds_);
  writer.Element("TotalRolls", total_rolls_);
  writer.Element("TotalMines", total_mines_);
  writer.Element("TotalHands", total_hands_);
  writer.Element("TotalLifts", total_lifts_);

  {
    writer.BeginElement("DefaultModifiers");
    for (const auto& it : default_modifiers_) {
      writer.Element(it.first, it.second);
    }
    writer.EndElement();
  }

  {
    writer.BeginElement("Unlocks");
    for (const std::string& unlock_entry : unlocked_entry_ids_) {
      writer.BeginElement("UnlockEntry");
      writer.Attr("UnlockEntryID", unlock_entry);
      if (!UNLOCK_AUTH_STRING.GetValue().empty()) {
        std::string unlock_auth = BinaryToHex(CRYPTMAN->GetMD5ForString(
            unlock_entry + UNLOCK_AUTH_STRING.GetValue()));
        writer.Attr("Auth", unlock_auth);
      }
      writer.EndElement();
    }
    writer.EndElement();
  }

  WriteEnumCounts(
      writer, "NumSongsPlayedByPlayMode", num_songs_played_by_play_mode_,
      NUM_PlayMode, PlayModeToString);

  {
    writer.BeginElement("NumSongsPlayedByStyle");
    for (const std::pair<const StyleID, int>& iter :
         num_songs_played_by_style_) {
      writer.BeginElement("Style");
      iter.first.WriteAttrsToXml(writer);
      writer.Text(iter.second);
      writer.EndElement();
    }
    writer.EndElement();
  }

  WriteEnumCounts(
      writer, "NumSongsPlayedByDifficulty", num_songs_played_by_difficulty_,
      NUM_Difficulty, DifficultyToString);

  {
    writer.BeginElement("NumSongsPlayedByMeter");
    for (int i = 0; i < MAX_METER + 1; i++) {
      if (!num_songs_played_by_meter_[i]) {
        continue;
      }
      char tag[24] = "Meter";
      auto result = std::to_chars(tag + 5, tag + sizeof(tag), i);
      writer.Element(
          std::string_view(tag, static_cast<size_t>(result.ptr - tag)),
          num_songs_played_by_meter_[i]);
    }
    writer.EndElement();
  }

  writer.Element("NumTotalSongsPlayed", num_total_songs_played_);

  WriteEnumCounts(
      writer, "NumStagesPassedByPlayMode", num_stages_passed_by_play_mode_,
      NUM_PlayMode, PlayModeToString);
  WriteEnumCounts(
      writer, "NumStagesPassedByGrade", num_stages_passed_by_grade_, NUM_Grade,
      GradeToString);

  // Write Lua UserTable from profile
  if (!IsMachine() && user_table_.IsSet()) {
    Lua* L = LUA->Get();
    user_table_.PushSelf(L);
    std::unique_ptr<XNode> user_table(XmlFileUtil::XNodeFromTable(L));
    LUA->Release(L);

    // XXX: XNodeFromTable returns a root node with the name "Layer".
    user_table->name_ = "UserTable";
    XmlFileUtil::WriteNode(writer, user_table.get());
  }

  writer.EndElement();
}

ProfileLoadResult Profile::LoadEditableDataFromDir(std::string dir) {
  std::string fn = dir + EDITABLE_INI;

  // Don't load unreasonably large editable.xml files.
  int bytes = FILEMAN->GetFileSizeInBytes(fn);
  if (bytes > MAX_EDITABLE_INI_SIZE_BYTES) {
    LuaHelpers::ReportScriptErrorFmt(
        "The file '%s' is unreasonably large. It won't be loaded.", fn.c_str());
    return ProfileLoadResult_FailedTampered;
  }

  if (!IsAFile(fn)) {
    return ProfileLoadResult_FailedNoProfile;
  }

  IniFile ini;
  ini.ReadFile(fn);

  ini.GetValue("Editable", "DisplayName", display_name_);
  ini.GetValue("Editable", "CharacterID", character_id_);
  ini.GetValue("Editable", "LastUsedHighScoreName", last_used_high_score_name_);
  ini.GetValue("Editable", "WeightPounds", weight_pounds_);
  ini.GetValue("Editable", "Voomax", voomax_);
  ini.GetValue("Editable", "BirthYear", birth_year_);
  ini.GetValue(
      "Editable", "IgnoreStepCountCalories", ignore_step_count_calories_);
  ini.GetValue("Editable", "IsMale", is_male_);

  // This is data that the user can change, so we have to validate it.
  std::wstring wstr = RStringToWstring(display_name_);
  if (wstr.size() > PROFILE_MAX_DISPLAY_NAME_LENGTH) {
    wstr = wstr.substr(0, PROFILE_MAX_DISPLAY_NAME_LENGTH);
  }
  display_name_ = WStringToRString(wstr);
  // TODO: strip invalid chars?
  if (weight_pounds_ != 0) {
    rage_clamp(weight_pounds_, 20, 1000);
  }

  return ProfileLoadResult_Success;
}

bool Profile::LoadGeneralData(XmlReader& reader) {
  ASSERT(reader.Name() == "GeneralData");

  bool loaded_user_table = false;

  if (reader.EnterElement()) {
    while (reader.NextChild()) {
      std::string_view name = reader.Name();
      if (name == "Guid") {
        if (!reader.ReadText(guid_)) {
          return false;
        }
      } else if (name == "SortOrder") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        sort_order_ = StringToSortOrder(std::string(sv));
      } else if (name == "LastDifficulty") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        last_difficulty_ = StringToDifficulty(std::string(sv));
      } else if (name == "LastCourseDifficulty") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        last_course_difficulty_ = StringToDifficulty(std::string(sv));
      } else if (name == "LastStepsType") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        last_steps_type_ = GAMEMAN->StringToStepsType(std::string(sv));
      } else if (name == "Song") {
        if (!last_song_.LoadFromXml(reader)) {
          return false;
        }
      } else if (name == "Course") {
        if (!last_course_.LoadFromXml(reader)) {
          return false;
        }
      } else if (name == "CurrentCombo") {
        if (!reader.ReadInt(current_combo_)) {
          return false;
        }
      } else if (name == "TotalSessions") {
        if (!reader.ReadInt(total_sessions_)) {
          return false;
        }
      } else if (name == "TotalSessionSeconds") {
        if (!reader.ReadInt(total_session_seconds_)) {
          return false;
        }
      } else if (name == "TotalGameplaySeconds") {
        if (!reader.ReadInt(total_gameplay_seconds_)) {
          return false;
        }
      } else if (name == "TotalCaloriesBurned") {
        if (!reader.ReadFloat(total_calories_burned_)) {
          return false;
        }
      } else if (name == "GoalType") {
        int gt = 0;
        if (!reader.ReadInt(gt)) {
          return false;
        }
        goal_type_ = static_cast<GoalType>(gt);
      } else if (name == "GoalCalories") {
        if (!reader.ReadInt(goal_calories_)) {
          return false;
        }
      } else if (name == "GoalSeconds") {
        if (!reader.ReadInt(goal_seconds_)) {
          return false;
        }
      } else if (name == "LastPlayedMachineGuid") {
        if (!reader.ReadText(last_played_machine_guid_)) {
          return false;
        }
      } else if (name == "LastPlayedDate") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        last_played_date_.FromString(sv);
      } else if (name == "TotalDancePoints") {
        if (!reader.ReadInt(total_dance_points_)) {
          return false;
        }
      } else if (name == "NumExtraStagesPassed") {
        if (!reader.ReadInt(num_extra_stages_passed_)) {
          return false;
        }
      } else if (name == "NumExtraStagesFailed") {
        if (!reader.ReadInt(num_extra_stages_failed_)) {
          return false;
        }
      } else if (name == "NumToasties") {
        if (!reader.ReadInt(num_toasties_)) {
          return false;
        }
      } else if (name == "TotalTapsAndHolds") {
        if (!reader.ReadInt(total_taps_and_holds_)) {
          return false;
        }
      } else if (name == "TotalJumps") {
        if (!reader.ReadInt(total_jumps_)) {
          return false;
        }
      } else if (name == "TotalHolds") {
        if (!reader.ReadInt(total_holds_)) {
          return false;
        }
      } else if (name == "TotalRolls") {
        if (!reader.ReadInt(total_rolls_)) {
          return false;
        }
      } else if (name == "TotalMines") {
        if (!reader.ReadInt(total_mines_)) {
          return false;
        }
      } else if (name == "TotalHands") {
        if (!reader.ReadInt(total_hands_)) {
          return false;
        }
      } else if (name == "TotalLifts") {
        if (!reader.ReadInt(total_lifts_)) {
          return false;
        }
      } else if (name == "DefaultModifiers") {
        if (reader.EnterElement()) {
          while (reader.NextChild()) {
            std::string game_type(reader.Name());
            if (!reader.ReadText(default_modifiers_[std::move(game_type)])) {
              return false;
            }
          }
        }
        if (reader.HasError()) {
          return false;
        }
      } else if (name == "Unlocks") {
        if (reader.EnterElement()) {
          while (reader.NextChild()) {
            std::string unlock_entry_id;
            std::string unlock_auth;
            bool has_id = false;
            bool has_auth = false;
            std::string_view attr_name;
            std::string_view attr_val;
            while (reader.NextAttribute(attr_name, attr_val)) {
              if (attr_name == "UnlockEntryID") {
                unlock_entry_id.assign(attr_val.data(), attr_val.size());
                has_id = true;
              } else if (attr_name == "Auth") {
                unlock_auth.assign(attr_val.data(), attr_val.size());
                has_auth = true;
              }
            }
            if (reader.HasError()) {
              return false;
            }
            if (!has_id) {
              continue;
            }
            if (!UNLOCK_AUTH_STRING.GetValue().empty()) {
              if (!has_auth) {
                continue;
              }
              std::string expected_unlock_auth =
                  BinaryToHex(CRYPTMAN->GetMD5ForString(
                      unlock_entry_id + UNLOCK_AUTH_STRING.GetValue()));
              if (unlock_auth != expected_unlock_auth) {
                continue;
              }
            }
            unlocked_entry_ids_.insert(std::move(unlock_entry_id));
          }
        }
        if (reader.HasError()) {
          return false;
        }
      } else if (name == "NumSongsPlayedByPlayMode") {
        if (!LoadEnumCounts(
                reader, num_songs_played_by_play_mode_, NUM_PlayMode,
                PlayModeToString)) {
          return false;
        }
      } else if (name == "NumSongsPlayedByStyle") {
        if (reader.EnterElement()) {
          while (reader.NextChild()) {
            if (reader.Name() != "Style") {
              continue;
            }
            StyleID id;
            if (!id.LoadFromXml(reader)) {
              return false;
            }
            if (!id.IsValid()) {
              WARN_AND_CONTINUE;
            }
            int count = 0;
            if (!reader.ReadInt(count)) {
              return false;
            }
            num_songs_played_by_style_[std::move(id)] = count;
          }
        }
        if (reader.HasError()) {
          return false;
        }
      } else if (name == "NumSongsPlayedByDifficulty") {
        if (!LoadEnumCounts(
                reader, num_songs_played_by_difficulty_, NUM_Difficulty,
                DifficultyToString)) {
          return false;
        }
      } else if (name == "NumSongsPlayedByMeter") {
        if (reader.EnterElement()) {
          while (reader.NextChild()) {
            std::string_view meter_name = reader.Name();
            if (meter_name.size() > 5 &&
                meter_name.compare(0, 5, "Meter") == 0) {
              std::string_view num_sv = meter_name.substr(5);
              if (num_sv.size() == 1 || num_sv[0] != '0') {
                int meter = -1;
                auto result = std::from_chars(
                    num_sv.data(), num_sv.data() + num_sv.size(), meter);
                if (result.ec == std::errc() &&
                    result.ptr == num_sv.data() + num_sv.size() && meter >= 0 &&
                    meter <= MAX_METER) {
                  if (!reader.ReadInt(num_songs_played_by_meter_[meter])) {
                    return false;
                  }
                }
              }
            }
          }
        }
        if (reader.HasError()) {
          return false;
        }
      } else if (name == "NumTotalSongsPlayed") {
        if (!reader.ReadInt(num_total_songs_played_)) {
          return false;
        }
      } else if (name == "NumStagesPassedByGrade") {
        if (!LoadEnumCounts(
                reader, num_stages_passed_by_grade_, NUM_Grade,
                GradeToString)) {
          return false;
        }
      } else if (name == "NumStagesPassedByPlayMode") {
        if (!LoadEnumCounts(
                reader, num_stages_passed_by_play_mode_, NUM_PlayMode,
                PlayModeToString)) {
          return false;
        }
      } else if (name == "UserTable") {
        if (!IsMachine() && !loaded_user_table) {
          loaded_user_table = true;
          XNode user_table_node;
          if (!XmlFileUtil::LoadNode(reader, user_table_node)) {
            return false;
          }
          Lua* L = LUA->Get();
          LuaHelpers::CreateTableFromXNode(L, &user_table_node);
          user_table_.SetFromStack(L);
          LUA->Release(L);
        }
      }
      // Write-only Editable fields and unknown tags are skipped by NextChild().
    }
  }
  if (reader.HasError()) {
    return false;
  }

  if (!IsMachine() && !loaded_user_table) {
    Lua* L = LUA->Get();
    lua_newtable(L);
    user_table_.SetFromStack(L);
    LUA->Release(L);
  }
  return true;
}

void Profile::AddStepTotals(
    int total_taps_and_holds, int total_jumps, int total_holds, int total_rolls,
    int total_mines, int total_hands, int total_lifts, float calories_burned) {
  total_taps_and_holds_ += total_taps_and_holds;
  total_jumps_ += total_jumps;
  total_holds_ += total_holds;
  total_rolls_ += total_rolls;
  total_mines_ += total_mines;
  total_hands_ += total_hands;
  total_lifts_ += total_lifts;

  if (!ignore_step_count_calories_) {
    total_calories_burned_ += calories_burned;
    DateTime date = DateTime::GetNowDate();
    map_day_to_calories_burned_[date].cals_ += calories_burned;
  }
}

// It's a bit unclean to have this flag for routing around the old step count
// based calorie calculation, but I can't think of a better way to do it.
// AddStepTotals is called (through a couple layers) by CommitStageStats at
// the end of ScreenGameplay, so it can't be moved to somewhere else.  The
// player can't put in their heart rate for calculation until after
// ScreenGameplay
void Profile::AddCaloriesToDailyTotal(float cals) {
  total_calories_burned_ += cals;
  DateTime date = DateTime::GetNowDate();
  map_day_to_calories_burned_[date].cals_ += cals;
}

float Profile::CalculateCaloriesFromHeartRate(
    float heart_rate, float duration) {
  // Copied from
  // http://www.shapesense.com/fitness-exercise/calculators/heart-rate-based-calorie-burn-calculator.aspx
  /*
          Male: ((-55.0969 + (0.6309 x HR) + (0.1988 x W) + (0.2017 x A))/4.184)
     x T Female: ((-20.4022 + (0.4472 x HR) - (0.1263 x W) + (0.074 x A))/4.184)
     x T where

          HR = Heart rate (in beats/minute)
          W = Weight (in kilograms)
          A = Age (in years)
          T = Exercise duration time (in minutes)

          Equations for Determination of Calorie Burn if VO2max is Known

          Male: ((-95.7735 + (0.634 x HR) + (0.404 x VO2max) + (0.394 x W) +
     (0.271 x A))/4.184) x T Female: ((-59.3954 + (0.45 x HR) + (0.380 x VO2max)
     + (0.103 x W) + (0.274 x A))/4.184) x T where

          HR = Heart rate (in beats/minute)
          VO2max = Maximal oxygen consumption (in mL•kg-1•min-1)
          W = Weight (in kilograms)
          A = Age (in years)
          T = Exercise duration time (in minutes)
  */
  // Duration passed in is in seconds.  Convert it to minutes to make the code
  // match the equations from the website.
  duration = duration / 60.0;
  float kilos = GetCalculatedWeightPounds() / 2.205;
  float age = GetAge();

  // Names for the constants in the equations.
  // Assumes male and unknown voomax.
  float gender_factor = -55.0969f;
  float heart_factor = 0.6309f;
  float voo_factor = 0.0f;
  float weight_factor = 0.1988f;
  float age_factor = 0.2017f;
  if (voomax_ > 0) {
    if (is_male_) {
      gender_factor = -95.7735f;
      heart_factor = 0.634f;
      voo_factor = 0.404f;
      weight_factor = 0.394f;
      age_factor = 0.271f;
    } else {
      gender_factor = -59.3954f;
      heart_factor = 0.45f;
      voo_factor = 0.380f;
      weight_factor = 0.103f;
      age_factor = 0.274f;
    }
  } else if (!is_male_) {
    gender_factor = -20.4022f;
    heart_factor = 0.6309f;
    weight_factor = 0.1988f;
    age_factor = 0.2017f;
  }
  return ((gender_factor + (heart_factor * heart_rate) +
           (voo_factor * voomax_) + (weight_factor * kilos) +
           (age_factor + age)) /
          4.184) *
         duration;
}

void Profile::WriteSongScores(XmlWriter& writer) const {
  CHECKPOINT_M("Getting the node to save song scores.");

  writer.BeginElement("SongScores");

  for (const std::pair<const SongID, HighScoresForASong>& i :
       song_high_scores_) {
    const SongID& song_id = i.first;
    const HighScoresForASong& song = i.second;

    // skip songs that have never been played
    if (song.GetNumTimesPlayed() == 0) {
      continue;
    }

    writer.BeginElement("Song");
    song_id.WriteAttrsToXml(writer);

    for (const std::pair<const StepsID, HighScoresForASteps>& j :
         song.steps_high_scores_) {
      const StepsID& steps_id = j.first;
      const HighScoreList& hsl = j.second.hsl_;

      // skip steps that have never been played
      if (hsl.GetNumTimesPlayed() == 0) {
        continue;
      }

      writer.BeginElement("Steps");
      steps_id.WriteAttrsToXml(writer);
      hsl.WriteToXml(writer);
      writer.EndElement();
    }

    writer.EndElement();
  }

  writer.EndElement();
}

bool Profile::LoadSongScores(XmlReader& reader) {
  CHECKPOINT_M("Loading the node that contains song scores.");

  ASSERT(reader.Name() == "SongScores");

  if (!reader.EnterElement()) {
    return !reader.HasError();
  }

  while (reader.NextChild()) {
    if (reader.Name() != "Song") {
      continue;
    }

    SongID song_id;
    if (!song_id.LoadFromXml(reader)) {
      return false;
    }
    // Allow invalid songs so that scores aren't deleted for people that use
    // AdditionalSongsFolders and change it frequently. -Kyz

    if (!reader.EnterElement()) {
      if (reader.HasError()) {
        return false;
      }
      continue;
    }

    HighScoresForASong* hs_song = nullptr;
    while (reader.NextChild()) {
      if (reader.Name() != "Steps") {
        continue;
      }

      StepsID steps_id;
      if (!steps_id.LoadFromXml(reader)) {
        return false;
      }
      if (!steps_id.IsValid()) {
        WARN_AND_CONTINUE;
      }

      bool found_hsl = false;
      if (!LoadChildHighScoreList(reader, found_hsl, [&]() -> HighScoreList& {
            if (hs_song == nullptr) {
              auto it = song_high_scores_.try_emplace(
                  song_high_scores_.end(), std::move(song_id));
              hs_song = &it->second;
            }
            auto steps_it = hs_song->steps_high_scores_.try_emplace(
                hs_song->steps_high_scores_.end(), std::move(steps_id));
            return steps_it->second.hsl_;
          })) {
        return false;
      }

      if (!found_hsl) {
        WARN_AND_CONTINUE;
      }
    }
    if (reader.HasError()) {
      return false;
    }
  }

  return !reader.HasError();
}

void Profile::WriteCourseScores(XmlWriter& writer) const {
  CHECKPOINT_M("Getting the node to save course scores.");

  writer.BeginElement("CourseScores");

  for (const std::pair<const CourseID, HighScoresForACourse>& i :
       course_high_scores_) {
    const CourseID& course_id = i.first;
    const HighScoresForACourse& course = i.second;

    // skip courses that have never been played
    if (course.GetNumTimesPlayed() == 0) {
      continue;
    }

    writer.BeginElement("Course");
    course_id.WriteAttrsToXml(writer);

    for (const std::pair<const TrailID, HighScoresForATrail>& j :
         course.trail_high_scores_) {
      const TrailID& trail_id = j.first;
      const HighScoreList& hsl = j.second.hsl_;

      // skip trails that have never been played
      if (hsl.GetNumTimesPlayed() == 0) {
        continue;
      }

      writer.BeginElement("Trail");
      trail_id.WriteAttrsToXml(writer);
      hsl.WriteToXml(writer);
      writer.EndElement();
    }

    writer.EndElement();
  }

  writer.EndElement();
}

bool Profile::LoadCourseScores(XmlReader& reader) {
  CHECKPOINT_M("Loading the node that contains course scores.");

  ASSERT(reader.Name() == "CourseScores");

  if (!reader.EnterElement()) {
    return !reader.HasError();
  }

  std::vector<Course*> all_courses;
  bool loaded_all_courses = false;

  while (reader.NextChild()) {
    if (reader.Name() != "Course") {
      continue;
    }

    CourseID course_id;
    if (!course_id.LoadFromXml(reader)) {
      return false;
    }
    // Allow invalid courses so that scores aren't deleted for people that use
    // AdditionalCoursesFolders and change it frequently. -Kyz

    // Backward compatibility hack to fix importing scores of old style
    // courses that weren't in group folder but have now been moved into
    // a group folder:
    // If the courseID doesn't resolve, then take the file name part of sPath
    // and search for matches of just the file name.
    {
      Course* p_c = course_id.ToCourse();
      if (p_c == nullptr) {
        if (!loaded_all_courses) {
          SONGMAN->GetAllCourses(all_courses, true);
          loaded_all_courses = true;
        }
        std::string dir, f_name, ext;
        splitpath(course_id.GetPath(), dir, f_name, ext);
        std::string full_file_name = f_name + ext;

        for (Course* c : all_courses) {
          std::string other = Right(c->path_, full_file_name.size());

          if (CompareNoCase(full_file_name, other) == 0) {
            p_c = c;
            course_id.FromCourse(p_c);
            break;
          }
        }
      }
    }

    if (!reader.EnterElement()) {
      if (reader.HasError()) {
        return false;
      }
      continue;
    }

    HighScoresForACourse* hs_course = nullptr;
    while (reader.NextChild()) {
      if (reader.Name() != "Trail") {
        continue;
      }

      TrailID trail_id;
      if (!trail_id.LoadFromXml(reader)) {
        return false;
      }
      if (!trail_id.IsValid()) {
        WARN_AND_CONTINUE;
      }

      bool found_hsl = false;
      if (!LoadChildHighScoreList(reader, found_hsl, [&]() -> HighScoreList& {
            if (hs_course == nullptr) {
              auto it = course_high_scores_.try_emplace(
                  course_high_scores_.end(), std::move(course_id));
              hs_course = &it->second;
            }
            auto trail_it = hs_course->trail_high_scores_.try_emplace(
                hs_course->trail_high_scores_.end(), std::move(trail_id));
            return trail_it->second.hsl_;
          })) {
        return false;
      }

      if (!found_hsl) {
        WARN_AND_CONTINUE;
      }
    }
    if (reader.HasError()) {
      return false;
    }
  }

  return !reader.HasError();
}

void Profile::WriteCategoryScores(XmlWriter& writer) const {
  CHECKPOINT_M("Getting the node that saves category scores.");

  writer.BeginElement("CategoryScores");

  FOREACH_ENUM(StepsType, st) {
    // skip steps types that have never been played
    if (GetCategoryNumTimesPlayed(st) == 0) {
      continue;
    }

    writer.BeginElement("StepsType");
    writer.Attr("Type", GAMEMAN->GetStepsTypeInfo(st).name_);

    FOREACH_ENUM(RankingCategory, rc) {
      const HighScoreList& hsl = GetCategoryHighScoreList(st, rc);
      // skip steps types/categories that have never been played
      if (hsl.GetNumTimesPlayed() == 0) {
        continue;
      }

      writer.BeginElement("RankingCategory");
      writer.Attr("Type", RankingCategoryToString(rc));
      hsl.WriteToXml(writer);
      writer.EndElement();
    }

    writer.EndElement();
  }

  writer.EndElement();
}

bool Profile::LoadCategoryScores(XmlReader& reader) {
  CHECKPOINT_M("Loading the node that contains category scores.");

  ASSERT(reader.Name() == "CategoryScores");

  if (!reader.EnterElement()) {
    return !reader.HasError();
  }

  while (reader.NextChild()) {
    if (reader.Name() != "StepsType") {
      continue;
    }

    std::string str;
    bool has_type = false;
    if (!ReadSingleAttr(reader, "Type", str, has_type)) {
      return false;
    }
    if (!has_type) {
      WARN_AND_CONTINUE;
    }
    StepsType st = GAMEMAN->StringToStepsType(str);
    if (st == StepsType_Invalid) {
      WARN_AND_CONTINUE_M(str);
    }

    if (!reader.EnterElement()) {
      if (reader.HasError()) {
        return false;
      }
      continue;
    }

    while (reader.NextChild()) {
      if (reader.Name() != "RankingCategory") {
        continue;
      }

      std::string rc_str;
      bool has_rc_type = false;
      if (!ReadSingleAttr(reader, "Type", rc_str, has_rc_type)) {
        return false;
      }
      if (!has_rc_type) {
        WARN_AND_CONTINUE;
      }
      RankingCategory rc = StringToRankingCategory(rc_str);
      if (rc == RankingCategory_Invalid) {
        WARN_AND_CONTINUE_M(rc_str);
      }

      bool found_hsl = false;
      if (!LoadChildHighScoreList(reader, found_hsl, [&]() -> HighScoreList& {
            return this->GetCategoryHighScoreList(st, rc);
          })) {
        return false;
      }

      if (!found_hsl) {
        WARN_AND_CONTINUE;
      }
    }
    if (reader.HasError()) {
      return false;
    }
  }

  return !reader.HasError();
}

void Profile::SaveStatsWebPageToDir(std::string) const {
  ASSERT(PROFILEMAN != nullptr);
}

void Profile::AddScreenshot(const Screenshot& screenshot) {
  screenshots_.push_back(screenshot);
}

bool Profile::LoadScreenshotData(XmlReader& reader) {
  CHECKPOINT_M("Loading the node containing screenshot data.");

  ASSERT(reader.Name() == "ScreenshotData");

  if (!reader.EnterElement()) {
    return !reader.HasError();
  }

  while (reader.NextChild()) {
    if (reader.Name() != "Screenshot") {
      WARN_AND_CONTINUE_M(std::string(reader.Name()));
    }

    Screenshot ss;
    if (!ss.LoadFromXml(reader)) {
      return false;
    }

    screenshots_.push_back(std::move(ss));
  }

  return !reader.HasError();
}

void Profile::WriteScreenshotData(XmlWriter& writer) const {
  CHECKPOINT_M("Getting the node containing screenshot data.");

  writer.BeginElement("ScreenshotData");

  for (const Screenshot& ss : screenshots_) {
    ss.WriteToXml(writer);
  }

  writer.EndElement();
}

bool Profile::LoadCalorieData(XmlReader& reader) {
  CHECKPOINT_M("Loading the node containing calorie data.");

  ASSERT(reader.Name() == "CalorieData");

  if (!reader.EnterElement()) {
    return !reader.HasError();
  }

  while (reader.NextChild()) {
    if (reader.Name() != "CaloriesBurned") {
      WARN_AND_CONTINUE_M(std::string(reader.Name()));
    }

    std::string date_str;
    bool has_date = false;
    if (!ReadSingleAttr(reader, "Date", date_str, has_date)) {
      return false;
    }
    if (!has_date) {
      WARN_AND_CONTINUE;
    }
    DateTime date;
    if (!date.FromString(date_str)) {
      WARN_AND_CONTINUE_M(date_str);
    }

    float f_calories_burned = 0;
    if (!reader.ReadFloat(f_calories_burned)) {
      return false;
    }

    map_day_to_calories_burned_[date].cals_ = f_calories_burned;
  }

  return !reader.HasError();
}

void Profile::WriteCalorieData(XmlWriter& writer) const {
  CHECKPOINT_M("Getting the node containing calorie data.");

  writer.BeginElement("CalorieData");

  for (const std::pair<const DateTime, Calories>& i :
       map_day_to_calories_burned_) {
    writer.BeginElement("CaloriesBurned");
    writer.Attr("Date", i.first.GetString());
    writer.Text(i.second.cals_);
    writer.EndElement();
  }

  writer.EndElement();
}

float Profile::GetCaloriesBurnedForDay(DateTime day) const {
  day.StripTime();
  std::map<DateTime, Calories>::const_iterator i =
      map_day_to_calories_burned_.find(day);
  if (i == map_day_to_calories_burned_.end()) {
    return 0;
  } else {
    return i->second.cals_;
  }
}

const Profile::HighScoresForASong* Profile::GetHighScoresForASong(
    const SongID& song_id) const {
  std::map<SongID, HighScoresForASong>::const_iterator it;
  it = song_high_scores_.find(song_id);
  if (it == song_high_scores_.end()) {
    return nullptr;
  }
  return &it->second;
}

const Profile::HighScoresForACourse* Profile::GetHighScoresForACourse(
    const CourseID& course_id) const {
  std::map<CourseID, HighScoresForACourse>::const_iterator it;
  it = course_high_scores_.find(course_id);
  if (it == course_high_scores_.end()) {
    return nullptr;
  }
  return &it->second;
}

bool Profile::IsMachine() const {
  // TODO: Think of a better way to handle this
  return this == PROFILEMAN->GetMachineProfile();
}

void Profile::WriteCoinData(XmlWriter& writer) const {
  CHECKPOINT_M("Getting the node containing coin data.");

  writer.BeginElement("CoinData");

  {
    int coins[NUM_LAST_DAYS];
    BOOKKEEPER->GetCoinsLastDays(coins);
    writer.BeginElement("LastDays");
    for (int i = 0; i < NUM_LAST_DAYS; i++) {
      writer.Element(LastDayToString(i), coins[i]);
    }
    writer.EndElement();
  }
  {
    int coins[NUM_LAST_WEEKS];
    BOOKKEEPER->GetCoinsLastWeeks(coins);
    writer.BeginElement("LastWeeks");
    for (int i = 0; i < NUM_LAST_WEEKS; i++) {
      writer.Element(LastWeekToString(i), coins[i]);
    }
    writer.EndElement();
  }
  {
    int coins[DAYS_IN_WEEK];
    BOOKKEEPER->GetCoinsByDayOfWeek(coins);
    writer.BeginElement("DayOfWeek");
    for (int i = 0; i < DAYS_IN_WEEK; i++) {
      writer.Element(DayOfWeekToString(i), coins[i]);
    }
    writer.EndElement();
  }
  {
    int coins[HOURS_IN_DAY];
    BOOKKEEPER->GetCoinsByHour(coins);
    writer.BeginElement("Hour");
    for (int i = 0; i < HOURS_IN_DAY; i++) {
      writer.Element(HourInDayToString(i), coins[i]);
    }
    writer.EndElement();
  }

  writer.EndElement();
}

void Profile::MoveBackupToDir(std::string from_dir, std::string to_dir) {
  std::string stats_file;
  std::string old_stats_file;
  if (FILEMAN->IsAFile(from_dir + STATS_XML)) {
    stats_file = STATS_XML;
    old_stats_file = STATS_XML_GZ;
  } else if (FILEMAN->IsAFile(from_dir + STATS_XML_GZ)) {
    stats_file = STATS_XML_GZ;
    old_stats_file = STATS_XML;
  }

  if (!stats_file.empty()) {
    bool backup_complete =
        FILEMAN->Move(from_dir + stats_file, to_dir + stats_file);
    const std::string signature_file = stats_file + SIGNATURE_APPEND;
    if (FILEMAN->IsAFile(from_dir + signature_file)) {
      const bool signature_moved =
          FILEMAN->Move(from_dir + signature_file, to_dir + signature_file);
      backup_complete = backup_complete && signature_moved;
    }

    // We should not leave an outdated file in LastGood for an alternate format
    // after the new backup succeeds.
    // Otherwise the wrong backup file might be loaded if LastGood gets used.
    if (backup_complete) {
      FILEMAN->Remove(to_dir + old_stats_file);
      FILEMAN->Remove(to_dir + old_stats_file + SIGNATURE_APPEND);
    }
  }

  if (FILEMAN->IsAFile(from_dir + EDITABLE_INI)) {
    FILEMAN->Move(from_dir + EDITABLE_INI, to_dir + EDITABLE_INI);
  }
  if (FILEMAN->IsAFile(from_dir + DONT_SHARE_SIG)) {
    FILEMAN->Move(from_dir + DONT_SHARE_SIG, to_dir + DONT_SHARE_SIG);
  }
}

std::string Profile::MakeUniqueFileNameNoExtension(
    std::string dir, std::string file_name_beginning) {
  FILEMAN->FlushDirCache(dir);
  // Find a file name for the screenshot
  std::vector<std::string> files;
  GetDirListing(dir + file_name_beginning + "*", files, false, false);
  sort(files.begin(), files.end());

  int index = 0;

  for (int i = files.size() - 1; i >= 0; --i) {
    static Regex re("^" + file_name_beginning + "([0-9]{5})\\....$");
    std::vector<std::string> matches;
    if (!re.Compare(files[i], matches)) {
      continue;
    }

    ASSERT(matches.size() == 1);
    index = StringToInt(matches[0]) + 1;
    break;
  }

  return MakeFileNameNoExtension(file_name_beginning, index);
}

std::string Profile::MakeFileNameNoExtension(
    std::string file_name_beginning, int index) {
  return file_name_beginning + ssprintf("%05d", index);
}

std::string Profile::GetCustomSongsGroupNamePrefix() const {
  std::string group_name = THEME->GetString("Profile", "ProfileCustomSongs");

  return group_name.replace(
      group_name.find("%s"), sizeof("%s") - 1, GetDisplayNameOrHighScoreName());
}

bool Profile::IsCustomSongGroup(std::string song_group) const {
  std::string prefix = GetCustomSongsGroupNamePrefix();

  return song_group.compare(0, prefix.length(), prefix) == 0;
}

// lua start
#include "LuaBinding.h"

/** @brief Allow Lua to have access to the Profile. */
class LunaProfile : public Luna<Profile> {
 public:
  static int AddScreenshot(T* p, lua_State* L) {
    HighScore* hs = Luna<HighScore>::check(L, 1);
    std::string filename = SArg(2);
    Screenshot screenshot;
    screenshot.file_name_ = filename;
    screenshot.md5_ = BinaryToHex(CRYPTMAN->GetMD5ForFile(filename));
    screenshot.high_score_ = *hs;
    p->AddScreenshot(screenshot);
    COMMON_RETURN_SELF;
  }
  DEFINE_METHOD(GetType, type_);
  DEFINE_METHOD(GetPriority, list_priority_);

  static int GetDisplayName(T* p, lua_State* L) {
    lua_pushstring(L, p->display_name_.c_str());
    return 1;
  }
  static int SetDisplayName(T* p, lua_State* L) {
    p->display_name_ = SArg(1);
    COMMON_RETURN_SELF;
  }
  static int GetLastUsedHighScoreName(T* p, lua_State* L) {
    lua_pushstring(L, p->last_used_high_score_name_.c_str());
    return 1;
  }
  static int SetLastUsedHighScoreName(T* p, lua_State* L) {
    p->last_used_high_score_name_ = SArg(1);
    COMMON_RETURN_SELF;
  }
  static int GetHighScoreList(T* p, lua_State* L) {
    if (LuaBinding::CheckLuaObjectType(L, 1, "Song")) {
      const Song* song = Luna<Song>::check(L, 1);
      const Steps* steps = Luna<Steps>::check(L, 2);
      HighScoreList& hsl = p->GetStepsHighScoreList(song, steps);
      hsl.PushSelf(L);
      return 1;
    } else if (LuaBinding::CheckLuaObjectType(L, 1, "Course")) {
      const Course* course = Luna<Course>::check(L, 1);
      const Trail* trail = Luna<Trail>::check(L, 2);
      HighScoreList& hsl = p->GetCourseHighScoreList(course, trail);
      hsl.PushSelf(L);
      return 1;
    }

    luaL_typerror(L, 1, "Song or Course");
    COMMON_RETURN_SELF;
  }
  static int GetCategoryHighScoreList(T* p, lua_State* L) {
    StepsType steps_type = Enum::Check<StepsType>(L, 1);
    RankingCategory rank_cat = Enum::Check<RankingCategory>(L, 2);
    HighScoreList& hsl = p->GetCategoryHighScoreList(steps_type, rank_cat);
    hsl.PushSelf(L);
    return 1;
  }

  static int GetHighScoreListIfExists(T* p, lua_State* L) {
#define GET_IF_EXISTS(arga_type, argb_type, arga_scores, argb_scores)   \
  const arga_type* parga = Luna<arga_type>::check(L, 1);                \
  const argb_type* pargb = Luna<argb_type>::check(L, 2);                \
  arga_type##ID arga_id;                                                \
  arga_id.From##arga_type(parga);                                       \
  argb_type##ID argb_id;                                                \
  argb_id.From##argb_type(pargb);                                       \
  std::map<arga_type##ID, Profile::HighScoresForA##arga_type>::iterator \
      main_scores = p->arga_scores.find(arga_id);                       \
  if (main_scores == p->arga_scores.end()) {                            \
    lua_pushnil(L);                                                     \
    return 1;                                                           \
  }                                                                     \
  std::map<argb_type##ID, Profile::HighScoresForA##argb_type>::iterator \
      sub_scores = main_scores->second.argb_scores.find(argb_id);       \
  if (sub_scores == main_scores->second.argb_scores.end()) {            \
    lua_pushnil(L);                                                     \
    return 1;                                                           \
  }                                                                     \
  sub_scores->second.hsl_.PushSelf(L);                                  \
  return 1;

    if (LuaBinding::CheckLuaObjectType(L, 1, "Song")) {
      GET_IF_EXISTS(Song, Steps, song_high_scores_, steps_high_scores_);
    } else if (LuaBinding::CheckLuaObjectType(L, 1, "Course")) {
      GET_IF_EXISTS(Course, Trail, course_high_scores_, trail_high_scores_);
    }
    luaL_typerror(L, 1, "Song or Course");
    return 0;
#undef GET_IF_EXISTS
  }

  static int GetAllUsedHighScoreNames(T* p, lua_State* L) {
    std::set<std::string> names;
    p->GetAllUsedHighScoreNames(names);
    lua_createtable(L, names.size(), 0);
    int next_name_index = 1;
    for (std::set<std::string>::iterator name = names.begin();
         name != names.end(); ++name) {
      lua_pushstring(L, name->c_str());
      lua_rawseti(L, -2, next_name_index);
      ++next_name_index;
    }
    return 1;
  }

  static int GetCharacter(T* p, lua_State* L) {
    p->GetCharacter()->PushSelf(L);
    return 1;
  }
  static int SetCharacter(T* p, lua_State* L) {
    p->SetCharacter(SArg(1));
    COMMON_RETURN_SELF;
  }
  static int GetWeightPounds(T* p, lua_State* L) {
    lua_pushnumber(L, p->weight_pounds_);
    return 1;
  }
  static int SetWeightPounds(T* p, lua_State* L) {
    p->weight_pounds_ = IArg(1);
    COMMON_RETURN_SELF;
  }
  DEFINE_METHOD(GetVoomax, voomax_);
  DEFINE_METHOD(GetAge, GetAge());
  DEFINE_METHOD(GetBirthYear, birth_year_);
  DEFINE_METHOD(GetIgnoreStepCountCalories, ignore_step_count_calories_);
  DEFINE_METHOD(GetIsMale, is_male_);
  static int SetVoomax(T* p, lua_State* L) {
    p->voomax_ = FArg(1);
    COMMON_RETURN_SELF;
  }
  static int SetBirthYear(T* p, lua_State* L) {
    p->birth_year_ = IArg(1);
    COMMON_RETURN_SELF;
  }
  static int SetIgnoreStepCountCalories(T* p, lua_State* L) {
    p->ignore_step_count_calories_ = BArg(1);
    COMMON_RETURN_SELF;
  }
  static int SetIsMale(T* p, lua_State* L) {
    p->is_male_ = BArg(1);
    COMMON_RETURN_SELF;
  }
  static int AddCaloriesToDailyTotal(T* p, lua_State* L) {
    p->AddCaloriesToDailyTotal(FArg(1));
    COMMON_RETURN_SELF;
  }
  DEFINE_METHOD(
      CalculateCaloriesFromHeartRate,
      CalculateCaloriesFromHeartRate(FArg(1), FArg(2)));
  static int GetGoalType(T* p, lua_State* L) {
    lua_pushnumber(L, p->goal_type_);
    return 1;
  }
  static int SetGoalType(T* p, lua_State* L) {
    p->goal_type_ = Enum::Check<GoalType>(L, 1);
    COMMON_RETURN_SELF;
  }
  static int GetGoalCalories(T* p, lua_State* L) {
    lua_pushnumber(L, p->goal_calories_);
    return 1;
  }
  static int SetGoalCalories(T* p, lua_State* L) {
    p->goal_calories_ = IArg(1);
    COMMON_RETURN_SELF;
  }
  static int GetGoalSeconds(T* p, lua_State* L) {
    lua_pushnumber(L, p->goal_seconds_);
    return 1;
  }
  static int SetGoalSeconds(T* p, lua_State* L) {
    p->goal_seconds_ = IArg(1);
    COMMON_RETURN_SELF;
  }
  static int GetCaloriesBurnedToday(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetCaloriesBurnedToday());
    return 1;
  }
  static int GetTotalNumSongsPlayed(T* p, lua_State* L) {
    lua_pushnumber(L, p->num_total_songs_played_);
    return 1;
  }
  static int IsCodeUnlocked(T* p, lua_State* L) {
    lua_pushboolean(L, p->IsCodeUnlocked(SArg(1)));
    return 1;
  }
  static int GetSongsActual(T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetSongsActual(
               Enum::Check<StepsType>(L, 1), Enum::Check<Difficulty>(L, 2)));
    return 1;
  }
  static int GetCoursesActual(T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetCoursesActual(
               Enum::Check<StepsType>(L, 1), Enum::Check<Difficulty>(L, 2)));
    return 1;
  }
  static int GetSongsPossible(T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetSongsPossible(
               Enum::Check<StepsType>(L, 1), Enum::Check<Difficulty>(L, 2)));
    return 1;
  }
  static int GetCoursesPossible(T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetCoursesPossible(
               Enum::Check<StepsType>(L, 1), Enum::Check<Difficulty>(L, 2)));
    return 1;
  }
  static int GetSongsPercentComplete(T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetSongsPercentComplete(
               Enum::Check<StepsType>(L, 1), Enum::Check<Difficulty>(L, 2)));
    return 1;
  }
  static int GetCoursesPercentComplete(T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetCoursesPercentComplete(
               Enum::Check<StepsType>(L, 1), Enum::Check<Difficulty>(L, 2)));
    return 1;
  }
  static int GetTotalStepsWithTopGrade(T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetTotalStepsWithTopGrade(
               Enum::Check<StepsType>(L, 1), Enum::Check<Difficulty>(L, 2),
               Enum::Check<Grade>(L, 3)));
    return 1;
  }
  static int GetTotalTrailsWithTopGrade(T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetTotalTrailsWithTopGrade(
               Enum::Check<StepsType>(L, 1), Enum::Check<Difficulty>(L, 2),
               Enum::Check<Grade>(L, 3)));
    return 1;
  }
  static int GetNumTotalSongsPlayed(T* p, lua_State* L) {
    lua_pushnumber(L, p->num_total_songs_played_);
    return 1;
  }
  static int GetTotalSessions(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_sessions_);
    return 1;
  }
  static int GetTotalSessionSeconds(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_session_seconds_);
    return 1;
  }
  static int GetTotalGameplaySeconds(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_gameplay_seconds_);
    return 1;
  }
  static int GetSongsAndCoursesPercentCompleteAllDifficulties(
      T* p, lua_State* L) {
    lua_pushnumber(
        L, p->GetSongsAndCoursesPercentCompleteAllDifficulties(
               Enum::Check<StepsType>(L, 1)));
    return 1;
  }
  static int GetTotalCaloriesBurned(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_calories_burned_);
    return 1;
  }
  static int GetDisplayTotalCaloriesBurned(T* p, lua_State* L) {
    lua_pushstring(L, p->GetDisplayTotalCaloriesBurned().c_str());
    return 1;
  }
  static int GetMostPopularSong(T* p, lua_State* L) {
    Song* p2 = p->GetMostPopularSong();
    if (p2) {
      p2->PushSelf(L);
    } else {
      lua_pushnil(L);
    }
    return 1;
  }
  static int GetMostPopularCourse(T* p, lua_State* L) {
    Course* p2 = p->GetMostPopularCourse();
    if (p2) {
      p2->PushSelf(L);
    } else {
      lua_pushnil(L);
    }
    return 1;
  }
  static int GetSongNumTimesPlayed(T* p, lua_State* L) {
    ASSERT(!lua_isnil(L, 1));
    Song* s = Luna<Song>::check(L, 1);
    lua_pushnumber(L, p->GetSongNumTimesPlayed(s));
    return 1;
  }
  static int HasPassedAnyStepsInSong(T* p, lua_State* L) {
    ASSERT(!lua_isnil(L, 1));
    Song* s = Luna<Song>::check(L, 1);
    lua_pushboolean(L, p->HasPassedAnyStepsInSong(s));
    return 1;
  }
  static int GetNumToasties(T* p, lua_State* L) {
    lua_pushnumber(L, p->num_toasties_);
    return 1;
  }
  static int GetTotalTapsAndHolds(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_taps_and_holds_);
    return 1;
  }
  static int GetTotalJumps(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_jumps_);
    return 1;
  }
  static int GetTotalHolds(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_holds_);
    return 1;
  }
  static int GetTotalRolls(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_rolls_);
    return 1;
  }
  static int GetTotalMines(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_mines_);
    return 1;
  }
  static int GetTotalHands(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_hands_);
    return 1;
  }
  static int GetTotalLifts(T* p, lua_State* L) {
    lua_pushnumber(L, p->total_lifts_);
    return 1;
  }
  DEFINE_METHOD(GetTotalDancePoints, total_dance_points_);
  static int GetUserTable(T* p, lua_State* L) {
    p->user_table_.PushSelf(L);
    return 1;
  }
  static int GetLastPlayedSong(T* p, lua_State* L) {
    Song* s = p->last_song_.ToSong();
    if (s) {
      s->PushSelf(L);
    } else {
      lua_pushnil(L);
    }
    return 1;
  }
  static int GetLastPlayedCourse(T* p, lua_State* L) {
    Course* c = p->last_course_.ToCourse();
    if (c) {
      c->PushSelf(L);
    } else {
      lua_pushnil(L);
    }
    return 1;
  }
  DEFINE_METHOD(GetGUID, guid_);
  static int get_songs(T* p, lua_State* L) {
    lua_createtable(L, p->songs_.size(), 0);
    int song_tab = lua_gettop(L);
    for (size_t i = 0; i < p->songs_.size(); ++i) {
      p->songs_[i]->PushSelf(L);
      lua_rawseti(L, song_tab, i + 1);
    }
    return 1;
  }
  LunaProfile() {
    ADD_METHOD(AddScreenshot);
    ADD_METHOD(GetType);
    ADD_METHOD(GetPriority);
    ADD_METHOD(GetDisplayName);
    ADD_METHOD(SetDisplayName);
    ADD_METHOD(GetLastUsedHighScoreName);
    ADD_METHOD(SetLastUsedHighScoreName);
    ADD_METHOD(GetAllUsedHighScoreNames);
    ADD_METHOD(GetHighScoreListIfExists);
    ADD_METHOD(GetHighScoreList);
    ADD_METHOD(GetCategoryHighScoreList);
    ADD_METHOD(GetCharacter);
    ADD_METHOD(SetCharacter);
    ADD_METHOD(GetWeightPounds);
    ADD_METHOD(SetWeightPounds);
    ADD_METHOD(GetVoomax);
    ADD_METHOD(SetVoomax);
    ADD_METHOD(GetAge);
    ADD_METHOD(GetBirthYear);
    ADD_METHOD(SetBirthYear);
    ADD_METHOD(GetIgnoreStepCountCalories);
    ADD_METHOD(SetIgnoreStepCountCalories);
    ADD_METHOD(GetIsMale);
    ADD_METHOD(SetIsMale);
    ADD_METHOD(AddCaloriesToDailyTotal);
    ADD_METHOD(CalculateCaloriesFromHeartRate);
    ADD_METHOD(GetGoalType);
    ADD_METHOD(SetGoalType);
    ADD_METHOD(GetGoalCalories);
    ADD_METHOD(SetGoalCalories);
    ADD_METHOD(GetGoalSeconds);
    ADD_METHOD(SetGoalSeconds);
    ADD_METHOD(GetCaloriesBurnedToday);
    ADD_METHOD(GetTotalNumSongsPlayed);
    ADD_METHOD(IsCodeUnlocked);
    ADD_METHOD(GetSongsActual);
    ADD_METHOD(GetCoursesActual);
    ADD_METHOD(GetSongsPossible);
    ADD_METHOD(GetCoursesPossible);
    ADD_METHOD(GetSongsPercentComplete);
    ADD_METHOD(GetCoursesPercentComplete);
    ADD_METHOD(GetTotalStepsWithTopGrade);
    ADD_METHOD(GetTotalTrailsWithTopGrade);
    ADD_METHOD(GetNumTotalSongsPlayed);
    ADD_METHOD(GetTotalSessions);
    ADD_METHOD(GetTotalSessionSeconds);
    ADD_METHOD(GetTotalGameplaySeconds);
    ADD_METHOD(GetSongsAndCoursesPercentCompleteAllDifficulties);
    ADD_METHOD(GetTotalCaloriesBurned);
    ADD_METHOD(GetDisplayTotalCaloriesBurned);
    ADD_METHOD(GetMostPopularSong);
    ADD_METHOD(GetMostPopularCourse);
    ADD_METHOD(GetSongNumTimesPlayed);
    ADD_METHOD(HasPassedAnyStepsInSong);
    ADD_METHOD(GetNumToasties);
    ADD_METHOD(GetTotalTapsAndHolds);
    ADD_METHOD(GetTotalJumps);
    ADD_METHOD(GetTotalHolds);
    ADD_METHOD(GetTotalRolls);
    ADD_METHOD(GetTotalMines);
    ADD_METHOD(GetTotalHands);
    ADD_METHOD(GetTotalLifts);
    ADD_METHOD(GetTotalDancePoints);
    ADD_METHOD(GetUserTable);
    ADD_METHOD(GetLastPlayedSong);
    ADD_METHOD(GetLastPlayedCourse);
    ADD_METHOD(GetGUID);
    ADD_METHOD(get_songs);
  }
};

LUA_REGISTER_CLASS(Profile)
// lua end

/*
 * (c) 2001-2004 Chris Danford
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, and/or sell copies of the Software, and to permit persons to
 * whom the Software is furnished to do so, provided that the above
 * copyright notice(s) and this permission notice appear in all copies of
 * the Software and that both the above copyright notice(s) and this
 * permission notice appear in supporting documentation.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
 * THIRD PARTY RIGHTS. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS
 * INCLUDED IN THIS NOTICE BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT
 * OR CONSEQUENTIAL DAMAGES, OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS
 * OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
 * OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
 * PERFORMANCE OF THIS SOFTWARE.
 */
