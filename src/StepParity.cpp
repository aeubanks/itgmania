#include "StepParity.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "EnumHelper.h"
#include "LocalizedString.h"
#include "LuaBinding.h"
#include "NoteData.h"
#include "NoteTypes.h"
#include "RageLog.h"
#include "TimingData.h"

using namespace StepParity;

// ---------------------------------------------------------------------------
// Lua enum bindings for StepParity::Foot
// ---------------------------------------------------------------------------

static const char* FootNames[] = {
    "None", "LeftHeel", "LeftToe", "RightHeel", "RightToe"};

XToString(Foot);
XToLocalizedString(Foot);
LuaFunction(
    FootToLocalizedString, FootToLocalizedString(Enum::Check<Foot>(L, 1)));
LuaXType(Foot);

namespace {

// ---------------------------------------------------------------------------
// Cost weights, timing thresholds, and bit helpers
// ---------------------------------------------------------------------------

constexpr int kDoubleStepCost = 850;
constexpr int kBracketJackCost = 20;
constexpr int kJackCost = 30;
constexpr int kSlowBracketCost = 300;
constexpr int kTwistedFootCost = 100000;
constexpr int kBracketTapCost = 400;
constexpr int kHoldSwitchCost = 55;
constexpr int kMineCost = 10000;
constexpr int kFootswitchCost = 325;
constexpr int kMissedFootswitchCost = 500;
constexpr int kFacingCost = 2;
constexpr int kDistanceCost = 6;
constexpr int kSpinCost = 1000;
constexpr int kSideswitchCost = 130;

// 0.1s = 1/16th note at 150 BPM. Jacks faster than this are penalized.
constexpr float kJackThreshold = 0.1f;
// 0.15s = 1/8th at 200 BPM or 3/16th at 150 BPM. Slower brackets are penalized.
constexpr float kSlowBracketThreshold = 0.15f;
// 0.2s = 1/8th at 150 BPM. Footswitches slower than this (up to 0.4s) are
// penalized so jacks are preferred instead.
constexpr float kSlowFootswitchThreshold = 0.2f;
constexpr float kSlowFootswitchIgnore = 0.4f;

constexpr float kInvalidTime = -1.0f;

constexpr std::array<uint8_t, NUM_Foot> kFootMasks = {0, 1, 2, 4, 8};
constexpr uint8_t kLeftFootMask =
    kFootMasks[Foot_LeftHeel] | kFootMasks[Foot_LeftToe];
constexpr uint8_t kRightFootMask =
    kFootMasks[Foot_RightHeel] | kFootMasks[Foot_RightToe];
constexpr uint8_t kToesMask =
    kFootMasks[Foot_LeftToe] | kFootMasks[Foot_RightToe];
constexpr uint8_t kAllFeetMask = kLeftFootMask | kRightFootMask;

// Returns the index (0..7) of the lowest set bit in a non-zero 8-bit mask.
int CountTrailingZeros(uint8_t x) {
  int n = 0;
  if ((x & 0x0Fu) == 0) {
    n += 4;
    x >>= 4;
  }
  if ((x & 0x03u) == 0) {
    n += 2;
    x >>= 2;
  }
  if ((x & 0x01u) == 0) {
    n += 1;
  }
  return n;
}

int PopLowestBit(uint8_t& mask) {
  int idx = CountTrailingZeros(mask);
  mask &= static_cast<uint8_t>(mask - 1);
  return idx;
}

int PopCount(uint32_t x) {
  int n = 0;
  while (x != 0) {
    x &= x - 1;
    n++;
  }
  return n;
}

constexpr bool HasMultipleBits(uint8_t mask) {
  return (mask & (mask - 1)) != 0;
}

constexpr bool IsSameFoot(uint8_t a, uint8_t b) {
  return a == b || a == OTHER_PART_OF_FOOT[b];
}

constexpr uint16_t PackFootCol(uint16_t packed, int foot_idx, uint8_t col) {
  int shift = foot_idx * 4;
  return static_cast<uint16_t>(
      (packed & ~(0xFu << shift)) | (static_cast<uint32_t>(col) << shift));
}

// Given a 4-bit mask of feet moving on the current row, returns the 4-bit mask
// of feet from the previous state that remain in place. Moving a heel also
// lifts that foot's toe.
constexpr uint8_t ComputeKeepMask(uint8_t moved_foot_mask) {
  uint8_t keep = 0;
  if ((moved_foot_mask & kFootMasks[Foot_LeftHeel]) == 0) {
    keep |= kFootMasks[Foot_LeftHeel];
    if ((moved_foot_mask & kFootMasks[Foot_LeftToe]) == 0) {
      keep |= kFootMasks[Foot_LeftToe];
    }
  }
  if ((moved_foot_mask & kFootMasks[Foot_RightHeel]) == 0) {
    keep |= kFootMasks[Foot_RightHeel];
    if ((moved_foot_mask & kFootMasks[Foot_RightToe]) == 0) {
      keep |= kFootMasks[Foot_RightToe];
    }
  }
  return keep;
}

// ---------------------------------------------------------------------------
// Stage 0: Precomputed stage geometry and foot-placement permutations
// ---------------------------------------------------------------------------

struct FootPerm {
  std::array<uint8_t, MAX_COLUMNS> columns = {};
  std::array<int8_t, NUM_Foot> foot_col = {
      INVALID_COLUMN, INVALID_COLUMN, INVALID_COLUMN, INVALID_COLUMN,
      INVALID_COLUMN};
  std::array<uint8_t, 4> active_cols = {};
  std::array<uint8_t, 4> active_feet = {};
  // 4 bits per foot part (LH, LT, RH, RT): column 0..7 or 0xF if unplaced.
  uint16_t feet_packed = 0xFFFFu;
  uint8_t active_count = 0;
  uint8_t foot_mask = 0;
  uint8_t keep_mask = kAllFeetMask;
  uint8_t active_col_mask = 0;
  uint8_t side_arrow_col_mask = 0;
  bool has_bracket = false;
  bool is_twisted_foot = false;
};

struct SolverLayout : StageLayout {
  // Index 0 represents INVALID_COLUMN (-1); indices 1..MAX_COLUMNS are panels
  // 0..MAX_COLUMNS-1.
  static constexpr int kColSlots = MAX_COLUMNS + 1;
  static constexpr int kMaxUniqueDists = 32;
  static constexpr int kMaxPermMasks = 1 << MAX_COLUMNS;

  uint8_t side_arrows_mask = 0;

  std::array<std::array<float, MAX_COLUMNS>, MAX_COLUMNS> distances = {};
  std::array<std::array<uint8_t, MAX_COLUMNS>, MAX_COLUMNS> dist_index = {};
  std::array<float, kMaxUniqueDists> unique_dists = {};
  int unique_dist_count = 0;

  std::array<std::array<StagePoint, kColSlots>, kColSlots> avg_points = {};
  std::array<std::array<float, kColSlots>, kColSlots> facing_x = {};
  std::array<std::array<float, kColSlots>, kColSlots> facing_y = {};

  // Valid foot placements indexed by column bitmask (note_mask | hold_mask).
  // perms_by_mask[0] holds a single all-Foot_None no-op placement used as a
  // fallback when a row has >4 notes or no tappable notes.
  std::array<std::vector<FootPerm>, kMaxPermMasks> perms_by_mask;

  SolverLayout(
      const std::vector<StagePoint>& cols, const std::vector<int>& up,
      const std::vector<int>& down, const std::vector<int>& side) {
    column_count_ = static_cast<int>(cols.size());
    for (int i = 0; i < column_count_; i++) {
      columns_[i] = cols[i];
    }
    up_arrows_ = up;
    down_arrows_ = down;
    side_arrows_ = side;
    PrecomputeTables();
    PrecomputePermutations();
  }

  StagePoint AveragePoint(int left, int right) const {
    return avg_points[left + 1][right + 1];
  }
  float XFacingPenalty(int left, int right) const {
    return facing_x[left + 1][right + 1];
  }
  float YFacingPenalty(int left, int right) const {
    return facing_y[left + 1][right + 1];
  }

  const std::vector<FootPerm>& GetPerms(
      uint8_t note_mask, uint8_t hold_mask) const {
    uint8_t key = note_mask | hold_mask;
    if (!perms_by_mask[key].empty()) {
      return perms_by_mask[key];
    }
    // If no valid placement covers both notes and holds, drop holds.
    if (!perms_by_mask[note_mask].empty()) {
      return perms_by_mask[note_mask];
    }
    // Fallback to the 1-element no-op placement so the DP remains alive.
    return perms_by_mask[0];
  }

 private:
  static float FacingPenalty(float v) {
    float base = -1.0f * std::min(v, 0.0f);
    return static_cast<float>(std::pow(base, 1.8) * 100);
  }

  float AxisDifference(int left, int right, bool use_y) const {
    if (left == right) {
      return 0.0f;
    }
    float dx = columns_[right].x_ - columns_[left].x_;
    float dy = columns_[right].y_ - columns_[left].y_;
    float distance = std::sqrt(dx * dx + dy * dy);
    float d = (use_y ? dy : dx) / distance;
    bool negative = d <= 0.0f;
    d = std::pow(d, 4);
    return negative ? -d : d;
  }

  bool BracketCheck(int c1, int c2) const {
    float dist = distances[c1][c2];
    return (dist * dist) <= 2.0f;
  }

  void PrecomputeTables() {
    side_arrows_mask = 0;
    for (int c : side_arrows_) {
      side_arrows_mask |= static_cast<uint8_t>(1u << c);
    }

    unique_dist_count = 0;
    for (int l = 0; l < column_count_; l++) {
      for (int r = 0; r < column_count_; r++) {
        float dx = columns_[l].x_ - columns_[r].x_;
        float dy = columns_[l].y_ - columns_[r].y_;
        float dist = std::sqrt(dx * dx + dy * dy);

        distances[l][r] = dist;

        int u = 0;
        for (; u < unique_dist_count; u++) {
          if (unique_dists[u] == dist) {
            break;
          }
        }
        if (u == unique_dist_count) {
          unique_dists[unique_dist_count++] = dist;
        }
        dist_index[l][r] = static_cast<uint8_t>(u);

        if (dist != 0.0f) {
          facing_x[l + 1][r + 1] =
              std::max(0.0f, FacingPenalty(AxisDifference(l, r, false)));
          facing_y[l + 1][r + 1] =
              std::max(0.0f, FacingPenalty(AxisDifference(l, r, true)));
        }
      }
    }

    for (int l = INVALID_COLUMN; l < column_count_; l++) {
      for (int r = INVALID_COLUMN; r < column_count_; r++) {
        avg_points[l + 1][r + 1] = averagePoint(l, r);
      }
    }
  }

  void EnumeratePerms(
      uint32_t col_mask, int col, uint8_t used_feet_mask,
      std::array<Foot, MAX_COLUMNS>& cur, std::vector<FootPerm>& out) const {
    if (col >= column_count_) {
      FootPerm perm;
      for (int i = 0; i < column_count_; i++) {
        Foot f = cur[i];
        perm.columns[i] = static_cast<uint8_t>(f);
        if (f != Foot_None) {
          perm.foot_col[f] = static_cast<int8_t>(i);
          perm.active_cols[perm.active_count] = static_cast<uint8_t>(i);
          perm.active_feet[perm.active_count] = static_cast<uint8_t>(f);
          perm.active_count++;
          perm.feet_packed =
              PackFootCol(perm.feet_packed, f - 1, static_cast<uint8_t>(i));
          perm.foot_mask |= kFootMasks[f];
          perm.active_col_mask |= static_cast<uint8_t>(1u << i);
        }
      }

      const int lh = perm.foot_col[Foot_LeftHeel];
      const int lt = perm.foot_col[Foot_LeftToe];
      const int rh = perm.foot_col[Foot_RightHeel];
      const int rt = perm.foot_col[Foot_RightToe];

      // A toe cannot be placed without its heel, and heel+toe must be
      // bracketable.
      if ((lh == INVALID_COLUMN && lt != INVALID_COLUMN) ||
          (rh == INVALID_COLUMN && rt != INVALID_COLUMN)) {
        return;
      }
      if (lh != INVALID_COLUMN && lt != INVALID_COLUMN &&
          !BracketCheck(lh, lt)) {
        return;
      }
      if (rh != INVALID_COLUMN && rt != INVALID_COLUMN &&
          !BracketCheck(rh, rt)) {
        return;
      }

      perm.keep_mask = ComputeKeepMask(perm.foot_mask);
      perm.side_arrow_col_mask = perm.active_col_mask & side_arrows_mask;
      perm.has_bracket = (lt != INVALID_COLUMN) || (rt != INVALID_COLUMN);

      if (perm.has_bracket) {
        StagePoint left_pos = AveragePoint(lh, lt);
        StagePoint right_pos = AveragePoint(rh, rt);
        bool crossed_over = right_pos.x_ < left_pos.x_;
        bool right_backwards = rh != INVALID_COLUMN && rt != INVALID_COLUMN &&
                               columns_[rt].y_ < columns_[rh].y_;
        bool left_backwards = lh != INVALID_COLUMN && lt != INVALID_COLUMN &&
                              columns_[lt].y_ < columns_[lh].y_;
        perm.is_twisted_foot =
            !crossed_over && (right_backwards || left_backwards);
      }

      out.push_back(perm);
      return;
    }

    if ((col_mask & (1u << col)) == 0) {
      EnumeratePerms(col_mask, col + 1, used_feet_mask, cur, out);
      return;
    }

    for (Foot foot : FEET) {
      uint8_t fbit = kFootMasks[foot];
      if ((used_feet_mask & fbit) != 0) {
        continue;
      }
      cur[col] = foot;
      EnumeratePerms(
          col_mask, col + 1, static_cast<uint8_t>(used_feet_mask | fbit), cur,
          out);
    }
    cur[col] = Foot_None;
  }

  void PrecomputePermutations() {
    const uint32_t mask_limit = 1u << column_count_;
    std::array<Foot, MAX_COLUMNS> cur = {};
    for (uint32_t mask = 0; mask < mask_limit; mask++) {
      if (PopCount(mask) > 4) {
        continue;
      }
      EnumeratePerms(mask, 0, 0, cur, perms_by_mask[mask]);
    }
  }
};

// ---------------------------------------------------------------------------
// Stage 1: Extract compact per-row inputs from NoteData + TimingData
// ---------------------------------------------------------------------------

struct InputRow {
  float second = 0.0f;
  float beat = 0.0f;
  uint8_t note_mask = 0;            // Tap or HoldHead columns
  uint8_t hold_mask = 0;            // Active holds started on an earlier row
  uint8_t any_mine_mask = 0;        // Mines or fake mines on/preceding this row
  uint8_t non_empty_note_mask = 0;  // All non-empty non-mine non-fake notes
  bool prev_hold_prevents_doublestep = false;
};

std::vector<InputRow> ExtractInputRows(
    const NoteData& note_data, const TimingData& timing, int column_count) {
  std::vector<InputRow> rows;

  float last_second = kInvalidTime;
  float last_beat = kInvalidTime;
  uint8_t pending_note_mask = 0;
  uint8_t pending_non_empty_mask = 0;
  uint8_t cur_mine_mask = 0;
  uint8_t cur_fake_mine_mask = 0;
  uint8_t next_mine_mask = 0;
  uint8_t next_fake_mine_mask = 0;

  uint8_t active_hold_mask = 0;
  std::array<float, MAX_COLUMNS> active_hold_second = {};
  std::array<float, MAX_COLUMNS> active_hold_end_beat = {};

  uint8_t prev_row_hold_mask = 0;
  std::array<float, MAX_COLUMNS> prev_row_hold_end_beat = {};
  float prev_row_beat = 0.0f;

  auto emit_row = [&]() {
    InputRow& row = rows.emplace_back();
    row.second = last_second;
    row.beat = last_beat;
    row.note_mask = pending_note_mask;
    row.non_empty_note_mask = pending_non_empty_mask;
    row.any_mine_mask = next_mine_mask | next_fake_mine_mask;

    uint8_t cur_hold_mask = 0;
    std::array<float, MAX_COLUMNS> cur_hold_end_beat = {};
    uint8_t hm = active_hold_mask;
    while (hm != 0) {
      int c = PopLowestBit(hm);
      if (active_hold_second[c] < last_second) {
        cur_hold_mask |= static_cast<uint8_t>(1u << c);
        cur_hold_end_beat[c] = active_hold_end_beat[c];
      }
    }
    row.hold_mask = cur_hold_mask;

    // A hold active on the previous row that extends past prev_row_beat or
    // continues across this row allows a doublestep without penalty.
    bool prevents = false;
    uint8_t phm = prev_row_hold_mask;
    while (phm != 0) {
      int c = PopLowestBit(phm);
      float hold_end = prev_row_hold_end_beat[c];
      if (hold_end > prev_row_beat || hold_end >= last_beat) {
        prevents = true;
        break;
      }
    }
    row.prev_hold_prevents_doublestep = prevents;

    prev_row_hold_mask = cur_hold_mask;
    prev_row_hold_end_beat = cur_hold_end_beat;
    prev_row_beat = last_beat;
  };

  const bool has_fakes = timing.HasFakes();
  int last_note_row = -1;
  float cached_beat = 0.0f;
  float cached_second = 0.0f;
  bool cached_row_is_fake = false;

  NoteData::all_tracks_const_iterator it =
      note_data.GetTapNoteRangeAllTracks(0, MAX_NOTE_ROW);
  for (; !it.IsAtEnd(); ++it) {
    TapNoteType type = it->type_;
    if (type == TapNoteType_Empty || type == TapNoteType_AutoKeysound ||
        type == TapNoteType_Fake) {
      continue;
    }

    int col = it.Track();
    if (col < 0 || col >= column_count) {
      continue;
    }

    int note_row = it.Row();
    if (note_row != last_note_row) {
      last_note_row = note_row;
      cached_beat = NoteRowToBeat(note_row);
      cached_second = timing.GetElapsedTimeFromBeat(cached_beat);
      cached_row_is_fake = has_fakes && timing.IsFakeAtRow(note_row);
    }

    uint8_t bit = static_cast<uint8_t>(1u << col);

    if (type == TapNoteType_Mine) {
      // Mines at second == 0.0f are ignored; mines sharing the current row's
      // timestamp apply to the next row once at least one row has been emitted.
      uint8_t& target =
          (cached_second == last_second && !rows.empty())
              ? (cached_row_is_fake ? next_fake_mine_mask : next_mine_mask)
              : (cached_row_is_fake ? cur_fake_mine_mask : cur_mine_mask);
      if (cached_second != 0.0f) {
        target |= bit;
      } else {
        target &= static_cast<uint8_t>(~bit);
      }
      continue;
    }

    if (cached_row_is_fake) {
      continue;
    }

    if (last_second != cached_second) {
      if (last_second != kInvalidTime) {
        emit_row();
      }

      last_second = cached_second;
      last_beat = cached_beat;
      next_mine_mask = cur_mine_mask;
      next_fake_mine_mask = cur_fake_mine_mask;
      cur_mine_mask = 0;
      cur_fake_mine_mask = 0;
      pending_note_mask = 0;
      pending_non_empty_mask = 0;

      // Expire holds whose tail ended before this row's beat.
      uint8_t hm = active_hold_mask;
      while (hm != 0) {
        int c = PopLowestBit(hm);
        if (cached_beat > active_hold_end_beat[c]) {
          active_hold_mask &= static_cast<uint8_t>(~(1u << c));
        }
      }
    }

    pending_non_empty_mask |= bit;
    if (type == TapNoteType_Tap || type == TapNoteType_HoldHead) {
      pending_note_mask |= bit;
    } else {
      pending_note_mask &= static_cast<uint8_t>(~bit);
    }
    if (type == TapNoteType_HoldHead) {
      active_hold_mask |= bit;
      active_hold_second[col] = cached_second;
      active_hold_end_beat[col] = cached_beat + NoteRowToBeat(it->duration_);
    }
  }

  // Always emit a final row, including an empty placeholder row on
  // empty/mine-only charts.
  emit_row();
  return rows;
}

// ---------------------------------------------------------------------------
// Stage 2: 2-layer Viterbi DP, cost evaluation, and stamp-cleared state map
// ---------------------------------------------------------------------------

struct State {
  std::array<uint8_t, MAX_COLUMNS> combined_columns = {};
  // Zero-initialized for the initial state before row 0; StepState overwrites
  // this from FootPerm::foot_col (INVALID_COLUMN for unplaced feet).
  std::array<int8_t, NUM_Foot> where_the_feet_are = {};
  uint8_t present_mask = 0;       // 4-bit mask of feet on the pad
  uint8_t occupied_col_mask = 0;  // 8-bit mask of occupied columns
  uint8_t moved_mask = 0;         // 4-bit mask of feet that moved on this row
  uint8_t holding_mask = 0;       // 4-bit mask of feet holding on this row
  // 4 bits per foot part (LH, LT, RH, RT): column 0..7 or 0xF if unplaced.
  uint16_t feet_packed = 0xFFFFu;

  uint32_t PackedKey() const {
    return feet_packed | (static_cast<uint32_t>(moved_mask) << 16) |
           (static_cast<uint32_t>(holding_mask) << 20);
  }
};

struct LayerNode {
  State state;
  float total_cost = 0.0f;
  int32_t backptr_id = -1;
  bool did_jump = false;
  bool left_tapped = false;
  bool right_tapped = false;
  // Sign of (right_pos.y - left_pos.y) when crossed over (right_pos.x <
  // left_pos.x), or 0 if not crossed over.
  int8_t crossed_y_cmp = 0;

  static LayerNode Make(
      const State& s, float cost, int32_t id, const SolverLayout& layout) {
    LayerNode node;
    node.state = s;
    node.total_cost = cost;
    node.backptr_id = id;
    uint8_t tapped = static_cast<uint8_t>(s.moved_mask & ~s.holding_mask);
    node.left_tapped = (tapped & kLeftFootMask) != 0;
    node.right_tapped = (tapped & kRightFootMask) != 0;
    node.did_jump = node.left_tapped && node.right_tapped;

    StagePoint lp = layout.AveragePoint(
        s.where_the_feet_are[Foot_LeftHeel],
        s.where_the_feet_are[Foot_LeftToe]);
    StagePoint rp = layout.AveragePoint(
        s.where_the_feet_are[Foot_RightHeel],
        s.where_the_feet_are[Foot_RightToe]);
    if (rp.x_ < lp.x_) {
      if (rp.y_ > lp.y_) {
        node.crossed_y_cmp = 1;
      } else if (rp.y_ < lp.y_) {
        node.crossed_y_cmp = -1;
      }
    }
    return node;
  }
};

struct Backpointer {
  int32_t prev_id;
  uint16_t feet_packed;
};

// Per-row cost scalars and distance tables precomputed once per row.
struct RowCostContext {
  uint8_t any_mine_mask = 0;
  uint8_t hold_mask = 0;
  bool prev_hold_prevents_doublestep = false;
  bool has_slow_bracket = false;
  bool has_footswitch = false;
  bool has_jack = false;
  float slow_bracket_cost = 0.0f;
  float footswitch_cost = 0.0f;
  float jack_cost = 0.0f;
  float bracket_tap_jack_cost = 0.0f;
  std::array<std::array<float, MAX_COLUMNS>, MAX_COLUMNS> dist_cost = {};
  std::array<float, SolverLayout::kMaxUniqueDists> dist_cost_bracket = {};
};

void PrepareRowContext(
    const SolverLayout& layout, const InputRow& row, float elapsed_time,
    RowCostContext& ctx) {
  ctx.any_mine_mask = row.any_mine_mask;
  ctx.hold_mask = row.hold_mask;
  ctx.prev_hold_prevents_doublestep = row.prev_hold_prevents_doublestep;

  ctx.has_slow_bracket = elapsed_time > kSlowBracketThreshold &&
                         HasMultipleBits(row.non_empty_note_mask);
  ctx.slow_bracket_cost =
      ctx.has_slow_bracket
          ? (elapsed_time - kSlowBracketThreshold) * kSlowBracketCost
          : 0.0f;

  ctx.has_footswitch = ctx.any_mine_mask == 0 &&
                       elapsed_time >= kSlowFootswitchThreshold &&
                       elapsed_time < kSlowFootswitchIgnore;
  if (ctx.has_footswitch) {
    float time_scaled = elapsed_time - kSlowFootswitchThreshold;
    ctx.footswitch_cost =
        (time_scaled / (kSlowFootswitchThreshold + time_scaled)) *
        kFootswitchCost;
  } else {
    ctx.footswitch_cost = 0.0f;
  }

  ctx.has_jack = elapsed_time < kJackThreshold;
  if (ctx.has_jack) {
    float time_scaled = kJackThreshold - elapsed_time;
    ctx.jack_cost = (1.0f / time_scaled - 1.0f / kJackThreshold) * kJackCost;
  } else {
    ctx.jack_cost = 0.0f;
  }

  ctx.bracket_tap_jack_cost =
      (ctx.hold_mask != 0) ? (kBracketTapCost * (1.0f / elapsed_time)) : 0.0f;

  std::array<float, SolverLayout::kMaxUniqueDists> unique_cost;
  for (int u = 0; u < layout.unique_dist_count; u++) {
    float d = (layout.unique_dists[u] * kDistanceCost) / elapsed_time;
    unique_cost[u] = d;
    ctx.dist_cost_bracket[u] = static_cast<float>(static_cast<double>(d) * 0.2);
  }
  const int n = layout.column_count_;
  for (int l = 0; l < n; l++) {
    for (int r = 0; r < n; r++) {
      ctx.dist_cost[l][r] = unique_cost[layout.dist_index[l][r]];
    }
  }
}

// Compute the resulting foot state after applying `perm` to `initial_state`,
// using sparse bitmask iteration over surviving feet.
State StepState(
    const State& initial_state, uint8_t hold_mask, const FootPerm& perm) {
  uint8_t moved_mask;
  uint8_t holding_mask;
  uint8_t keep_mask;

  if (hold_mask == 0) {
    moved_mask = perm.foot_mask;
    holding_mask = 0;
    keep_mask = perm.keep_mask;
  } else {
    moved_mask = 0;
    holding_mask = 0;
    for (uint8_t k = 0; k < perm.active_count; k++) {
      uint8_t col = perm.active_cols[k];
      uint8_t f = perm.active_feet[k];
      uint8_t fbit = kFootMasks[f];
      if ((hold_mask & (1u << col)) != 0) {
        holding_mask |= fbit;
        if (initial_state.combined_columns[col] != f) {
          moved_mask |= fbit;
        }
      } else {
        moved_mask |= fbit;
      }
    }
    keep_mask = ComputeKeepMask(moved_mask);
  }

  State result;
  result.combined_columns = perm.columns;
  result.where_the_feet_are = perm.foot_col;

  uint16_t feet_packed = perm.feet_packed;
  uint8_t present_mask = perm.foot_mask;
  uint8_t occupied_col_mask = perm.active_col_mask;

  // Carry over feet from initial_state that did not move (and whose heel did
  // not move) and whose column is not overwritten by perm.
  uint8_t surviving =
      static_cast<uint8_t>(initial_state.present_mask & keep_mask);
  while (surviving != 0) {
    int bit_idx = PopLowestBit(surviving);
    uint8_t fbit = static_cast<uint8_t>(1u << bit_idx);
    uint8_t f = static_cast<uint8_t>(bit_idx + 1);  // Foot enum is 1-based.
    int8_t col = initial_state.where_the_feet_are[f];
    uint8_t cbit = static_cast<uint8_t>(1u << col);
    if ((perm.active_col_mask & cbit) == 0) {
      result.combined_columns[col] = f;
      result.where_the_feet_are[f] = col;
      feet_packed =
          PackFootCol(feet_packed, bit_idx, static_cast<uint8_t>(col));
      present_mask |= fbit;
      occupied_col_mask |= cbit;
    }
  }

  result.present_mask = present_mask;
  result.occupied_col_mask = occupied_col_mask;
  result.moved_mask = moved_mask;
  result.holding_mask = holding_mask;
  result.feet_packed = feet_packed;
  return result;
}

// Cold cost helpers factored out so EvalTransitionCost stays compact.
void AddHoldCosts(
    const SolverLayout& layout, const State& initial_state,
    const State& result_state, const RowCostContext& row_ctx,
    const FootPerm& perm, float& cost) {
  float hold_switch_cost = 0.0f;
  uint8_t hm = row_ctx.hold_mask;
  while (hm != 0) {
    int c = PopLowestBit(hm);
    uint8_t rf = result_state.combined_columns[c];
    if (rf == Foot_None) {
      continue;
    }
    uint8_t init_f = initial_state.combined_columns[c];
    if (!IsSameFoot(init_f, rf)) {
      int prev_col = initial_state.where_the_feet_are[rf];
      hold_switch_cost +=
          kHoldSwitchCost *
          (prev_col == INVALID_COLUMN ? 1.0f : layout.distances[c][prev_col]);
    }
  }
  cost += hold_switch_cost;

  if (!perm.has_bracket) {
    return;
  }

  auto check_bracket_tap = [&](Foot heel, Foot toe, uint8_t foot_mask) {
    int h = perm.foot_col[heel];
    int t = perm.foot_col[toe];
    if (h == INVALID_COLUMN || t == INVALID_COLUMN) {
      return 0.0f;
    }
    bool h_hold = (row_ctx.hold_mask & (1u << h)) != 0;
    bool t_hold = (row_ctx.hold_mask & (1u << t)) != 0;
    if (h_hold == t_hold) {
      return 0.0f;
    }
    return ((initial_state.moved_mask & foot_mask) != 0)
               ? row_ctx.bracket_tap_jack_cost
               : static_cast<float>(kBracketTapCost);
  };

  float bracket_tap_cost =
      check_bracket_tap(Foot_LeftHeel, Foot_LeftToe, kLeftFootMask) +
      check_bracket_tap(Foot_RightHeel, Foot_RightToe, kRightFootMask);
  cost += bracket_tap_cost;
}

float CalcBracketingFacingCost(
    const SolverLayout& layout, int end_lh, int end_lt, int end_rh,
    int end_rt) {
  if (end_lt == INVALID_COLUMN) {
    end_lt = end_lh;
  }
  if (end_rt == INVALID_COLUMN) {
    end_rt = end_rh;
  }
  float heel_p = layout.XFacingPenalty(end_lh, end_rh) * kFacingCost;
  float toe_p = layout.XFacingPenalty(end_lt, end_rt) * kFacingCost;
  float left_p = layout.YFacingPenalty(end_lh, end_lt) * kFacingCost;
  float right_p = layout.YFacingPenalty(end_rh, end_rt) * kFacingCost;
  return heel_p + toe_p + left_p + right_p;
}

float CalcSpinCost(
    const SolverLayout& layout, int8_t prev_y_cmp, int end_lh, int end_lt,
    int end_rh, int end_rt) {
  StagePoint left_pos = layout.AveragePoint(end_lh, end_lt);
  StagePoint right_pos = layout.AveragePoint(end_rh, end_rt);
  if (right_pos.x_ < left_pos.x_) {
    if ((prev_y_cmp > 0 && right_pos.y_ < left_pos.y_) ||
        (prev_y_cmp < 0 && right_pos.y_ > left_pos.y_)) {
      return static_cast<float>(kSpinCost);
    }
  }
  return 0.0f;
}

float CalcFootswitchCost(
    const State& initial_state, const RowCostContext& row_ctx,
    const FootPerm& perm) {
  for (uint8_t k = 0; k < perm.active_count; k++) {
    uint8_t col = perm.active_cols[k];
    uint8_t init_f = initial_state.combined_columns[col];
    if (init_f != Foot_None && !IsSameFoot(init_f, perm.active_feet[k])) {
      return row_ctx.footswitch_cost;
    }
  }
  return 0.0f;
}

float CalcSideswitchCost(
    const State& initial_state, const State& result_state,
    const FootPerm& perm) {
  float cost = 0.0f;
  uint8_t cols = perm.side_arrow_col_mask & initial_state.occupied_col_mask;
  while (cols != 0) {
    int c = PopLowestBit(cols);
    uint8_t cur_f = perm.columns[c];
    uint8_t init_f = initial_state.combined_columns[c];
    if (init_f != cur_f &&
        (result_state.moved_mask & kFootMasks[init_f]) == 0) {
      cost += kSideswitchCost;
    }
  }
  return cost;
}

float CalcBracketingMoveCost(
    const SolverLayout& layout, const State& initial_state,
    const State& result_state, const RowCostContext& row_ctx,
    const FootPerm& perm) {
  float cost = 0.0f;
  for (Foot f : FEET) {
    if ((result_state.moved_mask & kFootMasks[f]) == 0) {
      continue;
    }
    int init_pos = initial_state.where_the_feet_are[f];
    if (init_pos == INVALID_COLUMN) {
      continue;
    }
    int result_pos = perm.foot_col[f];
    int other_pos = perm.foot_col[OTHER_PART_OF_FOOT[f]];
    bool is_bracketing = other_pos != INVALID_COLUMN;
    if (is_bracketing && other_pos == init_pos) {
      continue;
    }
    if (is_bracketing) {
      cost +=
          row_ctx.dist_cost_bracket[layout.dist_index[init_pos][result_pos]];
    } else {
      cost += row_ctx.dist_cost[init_pos][result_pos];
    }
  }
  return cost;
}

float EvalTransitionCost(
    const SolverLayout& layout, const LayerNode& initial_node,
    const State& result_state, const RowCostContext& row_ctx,
    const FootPerm& perm) {
  const State& initial_state = initial_node.state;
  const bool moved_left = (result_state.moved_mask & kLeftFootMask) != 0;
  const bool moved_right = (result_state.moved_mask & kRightFootMask) != 0;
  const bool did_jump = initial_node.did_jump;

  auto part_jacked = [&](Foot f) {
    int col = perm.foot_col[f];
    return col != INVALID_COLUMN && initial_state.combined_columns[col] == f &&
           (result_state.holding_mask & kFootMasks[f]) == 0;
  };
  auto did_jack = [&](bool moved, bool prev_tapped, Foot heel, Foot toe) {
    return !did_jump && moved && prev_tapped &&
           (part_jacked(heel) || part_jacked(toe));
  };

  const bool jacked_left = did_jack(
      moved_left, initial_node.left_tapped, Foot_LeftHeel, Foot_LeftToe);
  const bool jacked_right = did_jack(
      moved_right, initial_node.right_tapped, Foot_RightHeel, Foot_RightToe);

  float cost = 0.0f;

  // 1. Mine avoidance
  if ((result_state.occupied_col_mask & row_ctx.any_mine_mask) != 0) {
    cost += kMineCost;
  }

  // 2. Hold switch & 3. Bracket tap during hold
  if (row_ctx.hold_mask != 0) {
    AddHoldCosts(layout, initial_state, result_state, row_ctx, perm, cost);
  }

  // 4. Bracket jack & 5. Doublestep
  if (moved_left != moved_right && result_state.holding_mask == 0 &&
      !did_jump) {
    if (jacked_left &&
        (result_state.moved_mask & kLeftFootMask) == kLeftFootMask) {
      cost += kBracketJackCost;
    }
    if (jacked_right &&
        (result_state.moved_mask & kRightFootMask) == kRightFootMask) {
      cost += kBracketJackCost;
    }
    if (!row_ctx.prev_hold_prevents_doublestep) {
      if ((moved_left && !jacked_left && initial_node.left_tapped) ||
          (moved_right && !jacked_right && initial_node.right_tapped)) {
        cost += kDoubleStepCost;
      }
    }
  }

  // 6. Slow bracket
  if (row_ctx.has_slow_bracket && moved_left != moved_right) {
    cost += row_ctx.slow_bracket_cost;
  }

  // 7. Twisted foot (precomputed per permutation)
  if (perm.is_twisted_foot) {
    cost += kTwistedFootCost;
  }

  // 8. Facing
  const int end_lh = result_state.where_the_feet_are[Foot_LeftHeel];
  const int end_lt = result_state.where_the_feet_are[Foot_LeftToe];
  const int end_rh = result_state.where_the_feet_are[Foot_RightHeel];
  const int end_rt = result_state.where_the_feet_are[Foot_RightToe];

  if ((result_state.present_mask & kToesMask) == 0) {
    cost += layout.XFacingPenalty(end_lh, end_rh) *
            static_cast<float>(kFacingCost * 2);
  } else {
    cost += CalcBracketingFacingCost(layout, end_lh, end_lt, end_rh, end_rt);
  }

  // 9. Spin
  if (initial_node.crossed_y_cmp != 0) {
    cost += CalcSpinCost(
        layout, initial_node.crossed_y_cmp, end_lh, end_lt, end_rh, end_rt);
  }

  // 10. Footswitch
  if (row_ctx.has_footswitch &&
      (perm.active_col_mask & initial_state.occupied_col_mask) != 0) {
    cost += CalcFootswitchCost(initial_state, row_ctx, perm);
  }

  // 11. Sideswitch
  if ((perm.side_arrow_col_mask & initial_state.occupied_col_mask) != 0) {
    cost += CalcSideswitchCost(initial_state, result_state, perm);
  }

  // 12. Missed footswitch
  if ((jacked_left || jacked_right) && row_ctx.any_mine_mask != 0) {
    cost += kMissedFootswitchCost;
  }

  // 13. Fast jack
  if (row_ctx.has_jack && moved_left != moved_right &&
      (jacked_left || jacked_right)) {
    cost += row_ctx.jack_cost;
  }

  // 14. Fast big movements
  if (!perm.has_bracket) {
    float move_cost = 0.0f;
    for (uint8_t k = 0; k < perm.active_count; k++) {
      uint8_t f = perm.active_feet[k];
      if ((result_state.moved_mask & kFootMasks[f]) == 0) {
        continue;
      }
      int init_pos = initial_state.where_the_feet_are[f];
      if (init_pos != INVALID_COLUMN) {
        move_cost += row_ctx.dist_cost[init_pos][perm.active_cols[k]];
      }
    }
    cost += move_cost;
  } else {
    cost += CalcBracketingMoveCost(
        layout, initial_state, result_state, row_ctx, perm);
  }

  return cost;
}

// Stamp-cleared open-addressed hash table mapping a 32-bit packed state key to
// its index in the current DP layer. Resetting between rows is O(1).
class FlatStateMap {
 public:
  FlatStateMap() { Resize(64); }

  void Clear() {
    size_ = 0;
    stamp_++;
    if (stamp_ == 0) {
      for (Slot& s : slots_) {
        s.stamp = 0;
      }
      stamp_ = 1;
    }
  }

  // Returns {existing_value, false} if key is already present, or inserts
  // {key, new_value} and returns {new_value, true}.
  std::pair<uint32_t, bool> Emplace(uint32_t key, uint32_t new_value) {
    if ((size_ + 1) * 2 > slots_.size()) {
      Grow();
    }
    uint32_t idx = Hash(key);
    while (true) {
      Slot& s = slots_[idx];
      if (s.stamp != stamp_) {
        s.stamp = stamp_;
        s.key = key;
        s.value = new_value;
        size_++;
        return {new_value, true};
      }
      if (s.key == key) {
        return {s.value, false};
      }
      idx = (idx + 1) & mask_;
    }
  }

 private:
  static constexpr uint32_t kHashMultiplier = 2654435769u;

  struct Slot {
    uint32_t key = 0;
    uint32_t value = 0;
    uint32_t stamp = 0;
  };

  uint32_t Hash(uint32_t k) const { return (k * kHashMultiplier) >> shift_; }

  void Resize(uint32_t cap) {
    slots_.assign(cap, Slot{});
    mask_ = cap - 1;
    uint32_t log2_cap = 0;
    while ((1u << log2_cap) < cap) {
      log2_cap++;
    }
    shift_ = 32u - log2_cap;
    stamp_ = 1;
    size_ = 0;
  }

  void Grow() {
    std::vector<Slot> old_slots = std::move(slots_);
    uint32_t old_stamp = stamp_;
    size_t old_size = size_;
    Resize(static_cast<uint32_t>(old_slots.size()) * 2);
    for (const Slot& s : old_slots) {
      if (s.stamp != old_stamp) {
        continue;
      }
      uint32_t idx = Hash(s.key);
      while (slots_[idx].stamp == stamp_) {
        idx = (idx + 1) & mask_;
      }
      slots_[idx] = Slot{s.key, s.value, stamp_};
    }
    size_ = old_size;
  }

  std::vector<Slot> slots_;
  uint32_t mask_ = 0;
  uint32_t shift_ = 0;
  uint32_t stamp_ = 1;
  size_t size_ = 0;
};

// https://en.wikipedia.org/wiki/Viterbi_algorithm
int32_t RunViterbiDP(
    const SolverLayout& layout, const std::vector<InputRow>& input_rows,
    std::vector<Backpointer>& backpointers) {
  backpointers.clear();
  backpointers.reserve(
      input_rows.size() * (layout.column_count_ <= 4 ? 8 : 32));

  std::vector<LayerNode> prev_layer;
  std::vector<LayerNode> curr_layer;
  prev_layer.reserve(64);
  curr_layer.reserve(64);

  // Layer -1: beginning state (where_the_feet_are zero-initialized) at
  // second = input_rows[0].second - 1.0f.
  prev_layer.push_back(LayerNode::Make(State{}, 0.0f, -1, layout));

  FlatStateMap state_map;
  RowCostContext row_ctx;
  float prev_second = input_rows[0].second - 1.0f;

  for (const InputRow& row : input_rows) {
    state_map.Clear();
    curr_layer.clear();

    const std::vector<FootPerm>& perms =
        layout.GetPerms(row.note_mask, row.hold_mask);
    const float elapsed_time = row.second - prev_second;
    PrepareRowContext(layout, row, elapsed_time, row_ctx);

    for (const LayerNode& initial_node : prev_layer) {
      for (const FootPerm& perm : perms) {
        State result_state = StepState(initial_node.state, row.hold_mask, perm);
        float cost = EvalTransitionCost(
            layout, initial_node, result_state, row_ctx, perm);

        uint32_t key = result_state.PackedKey();
        float total_cost = initial_node.total_cost + cost;

        auto [node_idx, inserted] =
            state_map.Emplace(key, static_cast<uint32_t>(curr_layer.size()));
        if (!inserted) {
          LayerNode& existing = curr_layer[node_idx];
          if (total_cost < existing.total_cost) {
            existing.total_cost = total_cost;
            backpointers[existing.backptr_id].prev_id = initial_node.backptr_id;
          }
        } else {
          int32_t new_id = static_cast<int32_t>(backpointers.size());
          backpointers.push_back(
              {initial_node.backptr_id, result_state.feet_packed});
          curr_layer.push_back(
              LayerNode::Make(result_state, total_cost, new_id, layout));
        }
      }
    }

    prev_second = row.second;
    std::swap(prev_layer, curr_layer);
  }

  float best_cost = FLT_MAX;
  int32_t best_final_id = -1;
  for (const LayerNode& node : prev_layer) {
    if (node.total_cost < best_cost) {
      best_cost = node.total_cost;
      best_final_id = node.backptr_id;
    }
  }
  return best_final_id;
}

// ---------------------------------------------------------------------------
// Stage 3: Reconstruct solved per-row foot placements from backpointers
// ---------------------------------------------------------------------------

bool ReconstructRows(
    const std::vector<InputRow>& input_rows,
    const std::vector<Backpointer>& backpointers, int32_t best_final_id,
    std::vector<Row>& out_rows) {
  out_rows.clear();
  out_rows.resize(input_rows.size());
  for (size_t i = 0; i < input_rows.size(); i++) {
    out_rows[i].second_ = input_rows[i].second;
    out_rows[i].beat_ = input_rows[i].beat;
  }

  if (best_final_id < 0) {
    LOG->Info("StepParity::Analyze: no valid path found");
    return false;
  }

  int32_t cur = best_final_id;
  for (size_t i = input_rows.size(); i-- > 0;) {
    if (cur < 0) {
      LOG->Info("StepParity::Analyze: path did not reach start node");
      return false;
    }
    uint16_t feet_packed = backpointers[cur].feet_packed;
    std::array<Foot, MAX_COLUMNS> state_cols = {};
    for (int bit_idx = 0; bit_idx < 4; bit_idx++) {
      int col = (feet_packed >> (bit_idx * 4)) & 0xFu;
      if (col < MAX_COLUMNS) {
        state_cols[col] = static_cast<Foot>(bit_idx + 1);
      }
    }

    uint8_t mask = input_rows[i].non_empty_note_mask;
    Row& row = out_rows[i];
    int note_count = 0;
    while (mask != 0) {
      int c = PopLowestBit(mask);
      Foot f = state_cols[c];
      row.columns_[c] = f;
      row.where_the_feet_are_[f] = static_cast<int8_t>(c);
      note_count++;
    }
    row.note_count_ = note_count;
    cur = backpointers[cur].prev_id;
  }
  return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

const StageLayout* StepParity::GetStageLayout(StepsType type) {
  switch (type) {
    case StepsType_dance_single:
    case StepsType_dance_couple: {
      static const SolverLayout kSingleLayout(
          {
              {0, 1},  // Left
              {1, 0},  // Down
              {1, 2},  // Up
              {2, 1},  // Right
          },
          {2}, {1}, {0, 3});
      return &kSingleLayout;
    }

    case StepsType_dance_double:
    case StepsType_dance_routine: {
      static const SolverLayout kDoubleLayout(
          {
              {0, 1},  // P1 Left
              {1, 0},  // P1 Down
              {1, 2},  // P1 Up
              {2, 1},  // P1 Right
              {3, 1},  // P2 Left
              {4, 0},  // P2 Down
              {4, 2},  // P2 Up
              {5, 1},  // P2 Right
          },
          {2, 6}, {1, 5}, {0, 3, 4, 7});
      return &kDoubleLayout;
    }

    default:
      return nullptr;
  }
}

bool StepParity::Analyze(
    const StageLayout& layout, const NoteData& note_data,
    const TimingData& timing, std::vector<Row>& out_rows) {
  const auto& solver_layout = static_cast<const SolverLayout&>(layout);
  const int column_count =
      std::min(note_data.GetNumTracks(), solver_layout.column_count_);

  std::vector<InputRow> input_rows =
      ExtractInputRows(note_data, timing, column_count);
  if (input_rows.empty()) {
    out_rows.clear();
    return false;
  }

  std::vector<Backpointer> backpointers;
  int32_t best_final_id = RunViterbiDP(solver_layout, input_rows, backpointers);
  return ReconstructRows(input_rows, backpointers, best_final_id, out_rows);
}
