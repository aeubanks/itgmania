#include "HighScore.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "EnumHelper.h"
#include "GameConstantsAndTypes.h"
#include "Grade.h"
#include "LuaManager.h"
#include "PlayerNumber.h"
#include "PrefsManager.h"
#include "RadarValues.h"
#include "RageLog.h"
#include "RageUtil.h"
#include "RageUtil_AutoPtr.h"
#include "ThemeMetric.h"
#include "XmlStream.h"
#include "global.h"

namespace {

template <typename EnumT, typename ToStringFn>
void WriteNoteScores(
    XmlWriter& writer, std::string_view tag, const int* scores, EnumT count,
    EnumT skip, ToStringFn to_string) {
  writer.BeginElement(tag);
  for (int i = 0; i < static_cast<int>(count); ++i) {
    EnumT e = static_cast<EnumT>(i);
    if (e != skip) {  // HACK: don't save meaningless "none" count
      writer.Element(to_string(e), scores[i]);
    }
  }
  writer.EndElement();
}

template <typename EnumT, typename ToStringFn>
bool LoadNoteScores(
    XmlReader& reader, int* scores, EnumT count, ToStringFn to_string) {
  if (!reader.EnterElement()) {
    return !reader.HasError();
  }
  while (reader.NextChild()) {
    std::string_view name = reader.Name();
    for (int i = 0; i < static_cast<int>(count); ++i) {
      if (name == to_string(static_cast<EnumT>(i))) {
        if (!reader.ReadInt(scores[i])) {
          return false;
        }
        break;
      }
    }
  }
  return !reader.HasError();
}

void WriteTapNoteScores(XmlWriter& writer, const int* scores) {
  WriteNoteScores(
      writer, "TapNoteScores", scores, NUM_TapNoteScore, TNS_None,
      TapNoteScoreToString);
}

void WriteHoldNoteScores(XmlWriter& writer, const int* scores) {
  WriteNoteScores(
      writer, "HoldNoteScores", scores, NUM_HoldNoteScore, HNS_None,
      HoldNoteScoreToString);
}

bool LoadTapNoteScores(XmlReader& reader, int* scores) {
  return LoadNoteScores(reader, scores, NUM_TapNoteScore, TapNoteScoreToString);
}

bool LoadHoldNoteScores(XmlReader& reader, int* scores) {
  return LoadNoteScores(
      reader, scores, NUM_HoldNoteScore, HoldNoteScoreToString);
}

}  // namespace

ThemeMetric<std::string> EMPTY_NAME("HighScore", "EmptyName");

struct HighScoreImpl {
  std::string name_;  // name that shows in the machine's ranking screen
  Grade grade_;
  unsigned int score_;
  float percent_dp_;
  float survive_seconds_;
  unsigned int max_combo_;           // maximum combo obtained [SM5 alpha 1a+]
  StageAward stage_award_;           // stage award [SM5 alpha 1a+]
  PeakComboAward peak_combo_award_;  // peak combo award [SM5 alpha 1a+]
  std::string modifiers_;
  DateTime date_time_;       // return value of time() when screenshot was taken
  std::string player_guid_;  // who made this high score
  std::string machine_guid_;  // where this high score was made
  int product_id_;
  int tap_note_scores_[NUM_TapNoteScore];
  int hold_note_scores_[NUM_HoldNoteScore];
  RadarValues radar_values_;
  float life_remaining_seconds_;
  bool disqualified_;
  bool is_routine_;

  // Additional player-specific attributes for HighScore
  std::vector<std::string> player_names_;
  std::vector<Grade> player_grades_;
  std::vector<unsigned int> player_scores_;
  std::vector<float> player_percent_d_ps_;
  std::vector<unsigned int> player_max_combos_;
  std::vector<std::string> player_guids_;
  std::vector<std::array<int, NUM_TapNoteScore>> player_tap_note_scores_;
  std::vector<std::array<int, NUM_HoldNoteScore>> player_hold_note_scores_;

  HighScoreImpl();
  void WriteFieldsToXml(XmlWriter& writer) const;
  bool LoadFromXml(XmlReader& reader);

  bool operator==(const HighScoreImpl& other) const;
  bool operator!=(const HighScoreImpl& other) const {
    return !(*this == other);
  }
};

bool HighScoreImpl::operator==(const HighScoreImpl& other) const {
  if (name_ != other.name_) {
    return false;
  }
  if (grade_ != other.grade_) {
    return false;
  }
  if (score_ != other.score_) {
    return false;
  }
  if (max_combo_ != other.max_combo_) {
    return false;
  }
  if (stage_award_ != other.stage_award_) {
    return false;
  }
  if (peak_combo_award_ != other.peak_combo_award_) {
    return false;
  }
  if (percent_dp_ != other.percent_dp_) {
    return false;
  }
  if (survive_seconds_ != other.survive_seconds_) {
    return false;
  }
  if (modifiers_ != other.modifiers_) {
    return false;
  }
  if (date_time_ != other.date_time_) {
    return false;
  }
  if (player_guid_ != other.player_guid_) {
    return false;
  }
  if (machine_guid_ != other.machine_guid_) {
    return false;
  }
  if (product_id_ != other.product_id_) {
    return false;
  }
  FOREACH_ENUM(TapNoteScore, tns) {
    if (tap_note_scores_[tns] != other.tap_note_scores_[tns]) {
      return false;
    }
  }
  FOREACH_ENUM(HoldNoteScore, hns) {
    if (hold_note_scores_[hns] != other.hold_note_scores_[hns]) {
      return false;
    }
  }
  if (radar_values_ != other.radar_values_) {
    return false;
  }
  if (life_remaining_seconds_ != other.life_remaining_seconds_) {
    return false;
  }
  if (disqualified_ != other.disqualified_) {
    return false;
  }
  return true;
}

HighScoreImpl::HighScoreImpl() {
  name_ = "";
  grade_ = Grade_NoData;
  score_ = 0;
  percent_dp_ = 0;
  survive_seconds_ = 0;
  max_combo_ = 0;
  stage_award_ = StageAward_Invalid;
  peak_combo_award_ = PeakComboAward_Invalid;
  modifiers_ = "";
  date_time_.Init();
  player_guid_ = "";
  machine_guid_ = "";
  product_id_ = 0;
  ZERO(tap_note_scores_);
  ZERO(hold_note_scores_);
  radar_values_.MakeUnknown();
  life_remaining_seconds_ = 0;
  disqualified_ = false;
  is_routine_ = false;

  player_names_ = std::vector<std::string>(NUM_PLAYERS, "");
  player_grades_ = std::vector<Grade>(NUM_PLAYERS, Grade_NoData);
  player_scores_ = std::vector<unsigned int>(NUM_PLAYERS, 0);
  player_percent_d_ps_ = std::vector<float>(NUM_PLAYERS, 0);
  player_max_combos_ = std::vector<unsigned int>(NUM_PLAYERS, 0);
  player_guids_ = std::vector<std::string>(NUM_PLAYERS, "");

  player_tap_note_scores_.resize(
      NUM_PLAYERS, std::array<int, NUM_TapNoteScore>{});
  player_hold_note_scores_.resize(
      NUM_PLAYERS, std::array<int, NUM_HoldNoteScore>{});

  // Initialize each array to zeros
  for (auto& scores_array : player_tap_note_scores_) {
    std::fill(scores_array.begin(), scores_array.end(), 0);
  }
  for (auto& scores_array : player_hold_note_scores_) {
    std::fill(scores_array.begin(), scores_array.end(), 0);
  }
}

void HighScoreImpl::WriteFieldsToXml(XmlWriter& writer) const {
  const bool write_simple_values = RadarValues::WRITE_SIMPLE_VALIES;
  const bool write_complex_values = RadarValues::WRITE_COMPLEX_VALIES;

  // TRICKY:  Don't write "name to fill in" markers.
  writer.Element(
      "Name", IsRankingToFillIn(name_) ? std::string_view("")
                                       : std::string_view(name_));
  writer.Element("Grade", GradeToString(grade_));
  writer.Element("Score", score_);
  writer.Element("PercentDP", percent_dp_);
  writer.Element("SurviveSeconds", survive_seconds_);
  writer.Element("MaxCombo", max_combo_);
  writer.Element("StageAward", StageAwardToString(stage_award_));
  writer.Element("PeakComboAward", PeakComboAwardToString(peak_combo_award_));
  writer.Element("Modifiers", modifiers_);
  writer.Element("DateTime", date_time_.GetString());
  writer.Element("PlayerGuid", player_guid_);
  writer.Element("MachineGuid", machine_guid_);
  writer.Element("ProductID", product_id_);
  WriteTapNoteScores(writer, tap_note_scores_);
  WriteHoldNoteScores(writer, hold_note_scores_);
  radar_values_.WriteToXml(writer, write_simple_values, write_complex_values);
  writer.Element("LifeRemainingSeconds", life_remaining_seconds_);
  writer.Element("Disqualified", disqualified_);
  if (is_routine_) {
    writer.BeginElement("RoutineData");
    // Loop through each player and add their specific data to "RoutineData"
    for (size_t i = 0; i < player_names_.size(); ++i) {
      writer.BeginElement(PlayerNumberToString((PlayerNumber)i));
      writer.Element("Grade", GradeToString(player_grades_[i]));
      writer.Element("Score", player_scores_[i]);
      writer.Element("PercentDP", player_percent_d_ps_[i]);
      writer.Element("MaxCombo", player_max_combos_[i]);
      writer.Element("PlayerGuid", player_guids_[i]);
      WriteTapNoteScores(writer, player_tap_note_scores_[i].data());
      WriteHoldNoteScores(writer, player_hold_note_scores_[i].data());
      writer.EndElement();
    }
    writer.EndElement();
  }
}

bool HighScoreImpl::LoadFromXml(XmlReader& reader) {
  ASSERT(reader.Name() == "HighScore");
  disqualified_ = false;
  is_routine_ = false;

  if (reader.EnterElement()) {
    while (reader.NextChild()) {
      std::string_view name = reader.Name();
      if (name == "Name") {
        if (!reader.ReadText(name_)) {
          return false;
        }
      } else if (name == "Grade") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        grade_ = StringToGrade(sv);
      } else if (name == "Score") {
        if (!reader.ReadUnsigned(score_)) {
          return false;
        }
      } else if (name == "PercentDP") {
        if (!reader.ReadFloat(percent_dp_)) {
          return false;
        }
      } else if (name == "SurviveSeconds") {
        if (!reader.ReadFloat(survive_seconds_)) {
          return false;
        }
      } else if (name == "MaxCombo") {
        if (!reader.ReadUnsigned(max_combo_)) {
          return false;
        }
      } else if (name == "StageAward") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        stage_award_ = sv.empty() ? StageAward_Invalid
                                  : StringToStageAward(std::string(sv));
      } else if (name == "PeakComboAward") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        peak_combo_award_ = sv.empty()
                                ? PeakComboAward_Invalid
                                : StringToPeakComboAward(std::string(sv));
      } else if (name == "Modifiers") {
        if (!reader.ReadText(modifiers_)) {
          return false;
        }
      } else if (name == "DateTime") {
        std::string_view sv;
        if (!reader.ReadText(sv)) {
          return false;
        }
        date_time_.FromString(sv);
      } else if (name == "PlayerGuid") {
        if (!reader.ReadText(player_guid_)) {
          return false;
        }
      } else if (name == "MachineGuid") {
        if (!reader.ReadText(machine_guid_)) {
          return false;
        }
      } else if (name == "ProductID") {
        if (!reader.ReadInt(product_id_)) {
          return false;
        }
      } else if (name == "TapNoteScores") {
        if (!LoadTapNoteScores(reader, tap_note_scores_)) {
          return false;
        }
      } else if (name == "HoldNoteScores") {
        if (!LoadHoldNoteScores(reader, hold_note_scores_)) {
          return false;
        }
      } else if (name == "RadarValues") {
        if (!radar_values_.LoadFromXml(reader)) {
          return false;
        }
      } else if (name == "LifeRemainingSeconds") {
        if (!reader.ReadFloat(life_remaining_seconds_)) {
          return false;
        }
      } else if (name == "Disqualified") {
        if (!reader.ReadBool(disqualified_)) {
          return false;
        }
      } else if (name == "RoutineData") {
        is_routine_ = true;
        if (!reader.EnterElement()) {
          if (reader.HasError()) {
            return false;
          }
          continue;
        }
        while (reader.NextChild()) {
          std::string_view player_name = reader.Name();
          PlayerNumber pn = PlayerNumber_Invalid;
          FOREACH_PlayerNumber(candidate) {
            if (player_name == PlayerNumberToString(candidate)) {
              pn = candidate;
              break;
            }
          }
          if (pn == PlayerNumber_Invalid) {
            continue;
          }
          if (!reader.EnterElement()) {
            if (reader.HasError()) {
              return false;
            }
            continue;
          }
          while (reader.NextChild()) {
            std::string_view field = reader.Name();
            if (field == "Name") {
              if (!reader.ReadText(player_names_[pn])) {
                return false;
              }
            } else if (field == "Grade") {
              std::string_view sv;
              if (!reader.ReadText(sv)) {
                return false;
              }
              player_grades_[pn] = StringToGrade(sv);
            } else if (field == "Score") {
              if (!reader.ReadUnsigned(player_scores_[pn])) {
                return false;
              }
            } else if (field == "PercentDP") {
              if (!reader.ReadFloat(player_percent_d_ps_[pn])) {
                return false;
              }
            } else if (field == "MaxCombo") {
              if (!reader.ReadUnsigned(player_max_combos_[pn])) {
                return false;
              }
            } else if (field == "PlayerGuid") {
              if (!reader.ReadText(player_guids_[pn])) {
                return false;
              }
            } else if (field == "TapNoteScores") {
              if (!LoadTapNoteScores(
                      reader, player_tap_note_scores_[pn].data())) {
                return false;
              }
            } else if (field == "HoldNoteScores") {
              if (!LoadHoldNoteScores(
                      reader, player_hold_note_scores_[pn].data())) {
                return false;
              }
            }
          }
          if (reader.HasError()) {
            return false;
          }
        }
        if (reader.HasError()) {
          return false;
        }
      }
    }
  }
  if (reader.HasError()) {
    return false;
  }

  // Validate input.
  grade_ = std::clamp(grade_, Grade_Tier01, Grade_Failed);
  return true;
}

REGISTER_CLASS_TRAITS(HighScoreImpl, new HighScoreImpl(*pCopy))

HighScore::HighScore() { impl_ = new HighScoreImpl; }

bool HighScore::IsEmpty() const {
  if (impl_->tap_note_scores_[TNS_W1] || impl_->tap_note_scores_[TNS_W2] ||
      impl_->tap_note_scores_[TNS_W3] || impl_->tap_note_scores_[TNS_W4] ||
      impl_->tap_note_scores_[TNS_W5]) {
    return false;
  }
  if (impl_->hold_note_scores_[HNS_Held] > 0) {
    return false;
  }
  return true;
}

std::string HighScore::GetName() const { return impl_->name_; }
Grade HighScore::GetGrade() const { return impl_->grade_; }
unsigned int HighScore::GetScore() const { return impl_->score_; }
unsigned int HighScore::GetMaxCombo() const { return impl_->max_combo_; }
StageAward HighScore::GetStageAward() const { return impl_->stage_award_; }
PeakComboAward HighScore::GetPeakComboAward() const {
  return impl_->peak_combo_award_;
}
float HighScore::GetPercentDP() const { return impl_->percent_dp_; }
float HighScore::GetSurviveSeconds() const { return impl_->survive_seconds_; }
float HighScore::GetSurvivalSeconds() const {
  return GetSurviveSeconds() + GetLifeRemainingSeconds();
}
std::string HighScore::GetModifiers() const { return impl_->modifiers_; }
DateTime HighScore::GetDateTime() const { return impl_->date_time_; }
int HighScore::GetTapNoteScore(TapNoteScore tns) const {
  return impl_->tap_note_scores_[tns];
}
int HighScore::GetHoldNoteScore(HoldNoteScore hns) const {
  return impl_->hold_note_scores_[hns];
}
const RadarValues& HighScore::GetRadarValues() const {
  return impl_->radar_values_;
}
float HighScore::GetLifeRemainingSeconds() const {
  return impl_->life_remaining_seconds_;
}
bool HighScore::GetDisqualified() const { return impl_->disqualified_; }

void HighScore::SetName(const std::string& name) { impl_->name_ = name; }
void HighScore::SetGrade(Grade g) { impl_->grade_ = g; }
void HighScore::SetScore(unsigned int score) { impl_->score_ = score; }
void HighScore::SetMaxCombo(unsigned int i) { impl_->max_combo_ = i; }
void HighScore::SetStageAward(StageAward a) { impl_->stage_award_ = a; }
void HighScore::SetPeakComboAward(PeakComboAward a) {
  impl_->peak_combo_award_ = a;
}
void HighScore::SetPercentDP(float f) { impl_->percent_dp_ = f; }
void HighScore::SetAliveSeconds(float f) { impl_->survive_seconds_ = f; }
void HighScore::SetModifiers(std::string s) { impl_->modifiers_ = s; }
void HighScore::SetDateTime(DateTime d) { impl_->date_time_ = d; }
void HighScore::SetPlayerGuid(std::string s) { impl_->player_guid_ = s; }
void HighScore::SetMachineGuid(std::string s) { impl_->machine_guid_ = s; }
void HighScore::SetProductID(int i) { impl_->product_id_ = i; }
void HighScore::SetTapNoteScore(TapNoteScore tns, int i) {
  impl_->tap_note_scores_[tns] = i;
}
void HighScore::SetHoldNoteScore(HoldNoteScore hns, int i) {
  impl_->hold_note_scores_[hns] = i;
}
void HighScore::SetRadarValues(const RadarValues& rv) {
  impl_->radar_values_ = rv;
}
void HighScore::SetLifeRemainingSeconds(float f) {
  impl_->life_remaining_seconds_ = f;
}
void HighScore::SetDisqualified(bool b) { impl_->disqualified_ = b; }

void HighScore::SetRoutine(bool b) { impl_->is_routine_ = b; }

bool HighScore::IsRoutine() const { return impl_->is_routine_; }

// Getters
std::string HighScore::GetPlayerGuid(const PlayerNumber& player_num) const {
  return impl_->player_guids_.at(player_num);
}

void HighScore::SetPlayerGrade(const PlayerNumber& player_num, Grade grade) {
  impl_->player_grades_[player_num] = grade;
}

void HighScore::SetPlayerScore(
    const PlayerNumber& player_num, unsigned int score) {
  impl_->player_scores_[player_num] = score;
}

void HighScore::SetPlayerPercentDP(
    const PlayerNumber& player_num, float percent_dp) {
  impl_->player_percent_d_ps_[player_num] = percent_dp;
}

void HighScore::SetPlayerMaxCombo(
    const PlayerNumber& player_num, unsigned int max_combo) {
  impl_->player_max_combos_[player_num] = max_combo;
}

void HighScore::SetPlayerGuid(
    const PlayerNumber& player_num, const std::string& guid) {
  impl_->player_guids_[player_num] = guid;
}

// Assuming TapNoteScores and HoldNoteScores are stored in a similar format to
// HighScoreImpl
void HighScore::SetPlayerTapNoteScore(
    const PlayerNumber& player_num, TapNoteScore tns, int score) {
  impl_->player_tap_note_scores_[player_num][tns] = score;
}

void HighScore::SetPlayerHoldNoteScore(
    const PlayerNumber& player_num, HoldNoteScore hns, int score) {
  impl_->player_hold_note_scores_[player_num][hns] = score;
}

/* We normally don't give direct access to the members.  We need this one
 * for NameToFillIn; use a special accessor so it's easy to find where this
 * is used. */
std::string* HighScore::GetNameMutable() { return &impl_->name_; }

bool HighScore::operator<(const HighScore& other) const {
  /* Make sure we treat AAAA as higher than AAA, even though the score
   * is the same. */
  if (PREFSMAN->percentage_scoring_) {
    if (GetPercentDP() != other.GetPercentDP()) {
      return GetPercentDP() < other.GetPercentDP();
    }
  } else {
    if (GetScore() != other.GetScore()) {
      return GetScore() < other.GetScore();
    }
  }

  return GetGrade() < other.GetGrade();
}

bool HighScore::operator>=(const HighScore& other) const {
  return !operator<(other);
}

bool HighScore::operator==(const HighScore& other) const {
  return *impl_ == *other.impl_;
}

void HighScore::WriteFieldsToXml(XmlWriter& writer) const {
  impl_->WriteFieldsToXml(writer);
}

void HighScore::WriteToXml(XmlWriter& writer) const {
  writer.BeginElement("HighScore");
  impl_->WriteFieldsToXml(writer);
  writer.EndElement();
}

bool HighScore::LoadFromXml(XmlReader& reader) {
  return impl_->LoadFromXml(reader);
}

std::string HighScore::GetDisplayName() const {
  if (GetName().empty()) {
    return EMPTY_NAME;
  } else {
    return GetName();
  }
}

/* begin HighScoreList */
void HighScoreList::Init() {
  num_times_played_ = 0;
  high_scores_.clear();
  high_grade_ = Grade_NoData;
}

void HighScoreList::AddHighScore(
    HighScore hs, int& index_out, bool is_machine) {
  int i;
  for (i = 0; i < (int)high_scores_.size(); i++) {
    if (hs >= high_scores_[i]) {
      break;
    }
  }
  const int max_scores = is_machine
                             ? PREFSMAN->max_high_scores_per_list_for_machine_
                             : PREFSMAN->max_high_scores_per_list_for_player_;
  if (i < max_scores) {
    high_scores_.insert(high_scores_.begin() + i, hs);
    index_out = i;

    // Delete extra machine high scores in RemoveAllButOneOfEachNameAndClampSize
    // and not here so that we don't end up with less than iMaxScores after
    // removing HighScores with duplicate names.
    //
    if (!is_machine) {
      ClampSize(is_machine);
    }
  }
  high_grade_ = std::min(hs.GetGrade(), high_grade_);
}

void HighScoreList::IncrementPlayCount(DateTime last_played) {
  last_played_ = last_played;
  num_times_played_++;
}

const HighScore& HighScoreList::GetTopScore() const {
  if (high_scores_.empty()) {
    static HighScore hs;
    hs = HighScore();
    return hs;
  } else {
    return high_scores_[0];
  }
}

void HighScoreList::WriteToXml(XmlWriter& writer) const {
  writer.BeginElement("HighScoreList");

  writer.Element("NumTimesPlayed", num_times_played_);
  writer.Element("LastPlayed", last_played_.GetString());
  if (high_grade_ != Grade_NoData) {
    writer.Element("HighGrade", GradeToString(high_grade_));
  }

  for (const HighScore& hs : high_scores_) {
    hs.WriteToXml(writer);
  }

  writer.EndElement();
}

bool HighScoreList::LoadFromXml(XmlReader& reader) {
  Init();

  ASSERT(reader.Name() == "HighScoreList");
  if (!reader.EnterElement()) {
    return !reader.HasError();
  }

  while (reader.NextChild()) {
    std::string_view name = reader.Name();
    if (name == "NumTimesPlayed") {
      if (!reader.ReadInt(num_times_played_)) {
        return false;
      }
    } else if (name == "LastPlayed") {
      std::string_view sv;
      if (!reader.ReadText(sv)) {
        return false;
      }
      last_played_.FromString(sv);
    } else if (name == "HighGrade") {
      std::string_view sv;
      if (!reader.ReadText(sv)) {
        return false;
      }
      high_grade_ = StringToGrade(sv);
    } else if (name == "HighScore") {
      high_scores_.emplace_back();
      if (!high_scores_.back().LoadFromXml(reader)) {
        return false;
      }

      high_grade_ = std::min(high_scores_.back().GetGrade(), high_grade_);
    }
  }
  return !reader.HasError();
}

void HighScoreList::RemoveAllButOneOfEachName() {
  for (std::vector<HighScore>::iterator i = high_scores_.begin();
       i != high_scores_.end(); ++i) {
    for (std::vector<HighScore>::iterator j = i + 1; j != high_scores_.end();
         j++) {
      if (i->GetName() == j->GetName()) {
        j--;
        high_scores_.erase(j + 1);
      }
    }
  }
}

void HighScoreList::ClampSize(bool is_machine) {
  const int max_scores = is_machine
                             ? PREFSMAN->max_high_scores_per_list_for_machine_
                             : PREFSMAN->max_high_scores_per_list_for_player_;
  if (high_scores_.size() > unsigned(max_scores)) {
    high_scores_.erase(high_scores_.begin() + max_scores, high_scores_.end());
  }
}

void HighScoreList::MergeFromOtherHSL(HighScoreList& other, bool is_machine) {
  num_times_played_ += other.num_times_played_;
  if (other.last_played_ > last_played_) {
    last_played_ = other.last_played_;
  }
  if (other.high_grade_ > high_grade_) {
    high_grade_ = other.high_grade_;
  }
  high_scores_.insert(
      high_scores_.end(), other.high_scores_.begin(), other.high_scores_.end());
  std::sort(high_scores_.begin(), high_scores_.end());
  // Remove non-unique scores because they probably come from an accidental
  // repeated merge. -Kyz
  std::vector<HighScore>::iterator unique_end =
      std::unique(high_scores_.begin(), high_scores_.end());
  high_scores_.erase(unique_end, high_scores_.end());
  // Reverse it because sort moved the lesser scores to the top.
  std::reverse(high_scores_.begin(), high_scores_.end());

  if (!PREFSMAN->allow_multiple_high_score_with_same_name_) {
    // erase all but the highest score for each name
    RemoveAllButOneOfEachName();
  }
  ClampSize(is_machine);
}

void Screenshot::WriteToXml(XmlWriter& writer) const {
  writer.BeginElement("Screenshot");

  // TRICKY:  Don't write "name to fill in" markers.
  writer.Element("FileName", file_name_);
  writer.Element("MD5", md5_);
  high_score_.WriteToXml(writer);

  writer.EndElement();
}

bool Screenshot::LoadFromXml(XmlReader& reader) {
  ASSERT(reader.Name() == "Screenshot");
  if (!reader.EnterElement()) {
    return !reader.HasError();
  }

  while (reader.NextChild()) {
    std::string_view name = reader.Name();
    if (name == "FileName") {
      if (!reader.ReadText(file_name_)) {
        return false;
      }
    } else if (name == "MD5") {
      if (!reader.ReadText(md5_)) {
        return false;
      }
    } else if (name == "HighScore") {
      if (!high_score_.LoadFromXml(reader)) {
        return false;
      }
    }
  }
  return !reader.HasError();
}

// lua start
#include "LuaBinding.h"

/** @brief Allow Lua to have access to the HighScore. */
class LunaHighScore : public Luna<HighScore> {
 public:
  static int GetName(T* p, lua_State* L) {
    lua_pushstring(L, p->GetName().c_str());
    return 1;
  }
  static int GetScore(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetScore());
    return 1;
  }
  static int GetPercentDP(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetPercentDP());
    return 1;
  }
  static int GetDate(T* p, lua_State* L) {
    lua_pushstring(L, p->GetDateTime().GetString().c_str());
    return 1;
  }
  static int GetSurvivalSeconds(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetSurvivalSeconds());
    return 1;
  }
  static int IsFillInMarker(T* p, lua_State* L) {
    bool is_fill_in_marker = false;
    FOREACH_PlayerNumber(pn) is_fill_in_marker |=
        p->GetName() == RANKING_TO_FILL_IN_MARKER[pn];
    lua_pushboolean(L, is_fill_in_marker);
    return 1;
  }
  static int GetMaxCombo(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetMaxCombo());
    return 1;
  }
  static int GetModifiers(T* p, lua_State* L) {
    lua_pushstring(L, p->GetModifiers().c_str());
    return 1;
  }
  static int GetTapNoteScore(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetTapNoteScore(Enum::Check<TapNoteScore>(L, 1)));
    return 1;
  }
  static int GetHoldNoteScore(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetHoldNoteScore(Enum::Check<HoldNoteScore>(L, 1)));
    return 1;
  }
  static int GetRadarValues(T* p, lua_State* L) {
    RadarValues& rv = const_cast<RadarValues&>(p->GetRadarValues());
    rv.PushSelf(L);
    return 1;
  }
  static int GetPlayerGuid(T* p, lua_State* L) {
    PlayerNumber pn = Enum::Check<PlayerNumber>(L, 1);
    lua_pushstring(L, p->GetPlayerGuid(pn).c_str());
    return 1;
  }
  DEFINE_METHOD(GetGrade, GetGrade())
  DEFINE_METHOD(GetStageAward, GetStageAward())
  DEFINE_METHOD(GetPeakComboAward, GetPeakComboAward())

  LunaHighScore() {
    ADD_METHOD(GetName);
    ADD_METHOD(GetScore);
    ADD_METHOD(GetPercentDP);
    ADD_METHOD(GetDate);
    ADD_METHOD(GetSurvivalSeconds);
    ADD_METHOD(IsFillInMarker);
    ADD_METHOD(GetModifiers);
    ADD_METHOD(GetTapNoteScore);
    ADD_METHOD(GetHoldNoteScore);
    ADD_METHOD(GetRadarValues);
    ADD_METHOD(GetPlayerGuid);
    ADD_METHOD(GetGrade);
    ADD_METHOD(GetMaxCombo);
    ADD_METHOD(GetStageAward);
    ADD_METHOD(GetPeakComboAward);
  }
};

LUA_REGISTER_CLASS(HighScore)

/** @brief Allow Lua to have access to the HighScoreList. */
class LunaHighScoreList : public Luna<HighScoreList> {
 public:
  static int GetHighScores(T* p, lua_State* L) {
    lua_newtable(L);
    for (int i = 0; i < (int)p->high_scores_.size(); ++i) {
      p->high_scores_[i].PushSelf(L);
      lua_rawseti(L, -2, i + 1);
    }

    return 1;
  }

  static int GetHighestScoreOfName(T* p, lua_State* L) {
    std::string name = SArg(1);
    for (size_t i = 0; i < p->high_scores_.size(); ++i) {
      if (name == p->high_scores_[i].GetName()) {
        p->high_scores_[i].PushSelf(L);
        return 1;
      }
    }
    lua_pushnil(L);
    return 1;
  }

  static int GetRankOfName(T* p, lua_State* L) {
    std::string name = SArg(1);
    size_t rank = 0;
    for (size_t i = 0; i < p->high_scores_.size(); ++i) {
      if (name == p->high_scores_[i].GetName()) {
        // Indices from Lua are one-indexed.  +1 to adjust.
        rank = i + 1;
        break;
      }
    }
    // The themer is expected to check for validity before using.
    lua_pushnumber(L, rank);
    return 1;
  }

  LunaHighScoreList() {
    ADD_METHOD(GetHighScores);
    ADD_METHOD(GetHighestScoreOfName);
    ADD_METHOD(GetRankOfName);
  }
};

LUA_REGISTER_CLASS(HighScoreList)
// lua end

/*
 * (c) 2004 Chris Danford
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
