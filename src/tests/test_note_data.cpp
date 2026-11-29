#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "NoteData.h"
#include "NoteDataUtil.h"
#include "NoteTypes.h"
#include "TimingData.h"
#include "TimingSegments.h"

namespace {

TEST(NoteDataTest, SetTapNoteMonotonicOutOfOrderOverwriteErase) {
  NoteData nd;
  nd.SetNumTracks(4);

  // Monotonic append fast-path.
  nd.SetTapNote(0, 0, TAP_ORIGINAL_TAP);
  nd.SetTapNote(0, 48, TAP_ORIGINAL_MINE);
  nd.SetTapNote(0, 96, TAP_ORIGINAL_LIFT);

  // Out-of-order insert.
  nd.SetTapNote(0, 24, TAP_ORIGINAL_FAKE);

  // Negative rows ignored.
  nd.SetTapNote(0, -1, TAP_ORIGINAL_TAP);

  // Overwrite existing row.
  nd.SetTapNote(0, 48, TAP_ORIGINAL_TAP);

  // Erase existing & non-existing rows.
  nd.SetTapNote(0, 96, TAP_EMPTY);
  nd.SetTapNote(0, 192, TAP_EMPTY);

  std::vector<std::pair<int, TapNoteType>> actual;
  for (auto it = nd.begin(0); it != nd.end(0); ++it) {
    actual.emplace_back(it->first, it->second.type_);
  }

  ASSERT_EQ(actual.size(), 3u);
  EXPECT_EQ(actual[0], std::make_pair(0, TapNoteType_Tap));
  EXPECT_EQ(actual[1], std::make_pair(24, TapNoteType_Fake));
  EXPECT_EQ(actual[2], std::make_pair(48, TapNoteType_Tap));
  EXPECT_EQ(nd.GetTapNote(0, 96).type_, TapNoteType_Empty);
}

TEST(NoteDataTest, AddHoldNoteAndClearRangeSplitsHold) {
  NoteData nd;
  nd.SetNumTracks(4);

  nd.SetTapNote(1, 24, TAP_ORIGINAL_TAP);
  nd.SetTapNote(1, 96, TAP_ORIGINAL_TAP);
  nd.AddHoldNote(1, 0, 96, TAP_ORIGINAL_HOLD_HEAD);

  // Taps underneath and at end_row should be cleared.
  EXPECT_EQ(nd.GetTapNote(1, 0).type_, TapNoteType_HoldHead);
  EXPECT_EQ(nd.GetTapNote(1, 0).duration_, 96);
  EXPECT_EQ(nd.GetTapNote(1, 24).type_, TapNoteType_Empty);
  EXPECT_EQ(nd.GetTapNote(1, 96).type_, TapNoteType_Empty);

  // Clearing the middle splits the hold into [0, 24] and [72, 96].
  nd.ClearRangeForTrack(24, 72, 1);
  EXPECT_EQ(nd.GetTapNote(1, 0).type_, TapNoteType_HoldHead);
  EXPECT_EQ(nd.GetTapNote(1, 0).duration_, 24);
  EXPECT_EQ(nd.GetTapNote(1, 72).type_, TapNoteType_HoldHead);
  EXPECT_EQ(nd.GetTapNote(1, 72).duration_, 24);
}

TEST(NoteDataTest, BulkRemovalsAndRangeTransforms) {
  NoteData nd;
  nd.SetNumTracks(4);
  for (int i = 0; i < 100; ++i) {
    int row = i * 12;
    nd.SetTapNote(0, row, TAP_ORIGINAL_TAP);
    nd.SetTapNote(1, row, TAP_ORIGINAL_MINE);
    nd.SetTapNote(2, row, TAP_ORIGINAL_AUTO_KEYSOUND);
    nd.SetTapNote(3, row, TAP_ORIGINAL_FAKE);
  }

  // RemoveMines in sub-range [240, 480).
  NoteData mines_test = nd;
  NoteDataUtil::RemoveMines(mines_test, 240, 480);
  EXPECT_EQ(mines_test.GetTapNote(1, 228).type_, TapNoteType_Mine);
  EXPECT_EQ(mines_test.GetTapNote(1, 240).type_, TapNoteType_Empty);
  EXPECT_EQ(mines_test.GetTapNote(1, 468).type_, TapNoteType_Empty);
  EXPECT_EQ(mines_test.GetTapNote(1, 480).type_, TapNoteType_Mine);

  // RemoveFakes removes explicit Fake notes and notes inside FakeSegment.
  NoteData fakes_test = nd;
  TimingData td;
  td.AddSegment(FakeSegment(120, 1.0f));  // 1 beat = rows [120, 168) are fake
  NoteDataUtil::RemoveFakes(fakes_test, td, 0, MAX_NOTE_ROW);
  EXPECT_TRUE(fakes_test.IsTrackEmpty(3));
  EXPECT_EQ(fakes_test.GetTapNote(0, 108).type_, TapNoteType_Tap);
  EXPECT_EQ(fakes_test.GetTapNote(0, 120).type_, TapNoteType_Empty);
  EXPECT_EQ(fakes_test.GetTapNote(0, 156).type_, TapNoteType_Empty);
  EXPECT_EQ(fakes_test.GetTapNote(0, 168).type_, TapNoteType_Tap);

  // Little keeps only quarter-note rows (row % 48 == 0).
  NoteData little_test = nd;
  NoteDataUtil::Little(little_test, 0, MAX_NOTE_ROW);
  EXPECT_EQ(little_test.GetTapNote(0, 0).type_, TapNoteType_Tap);
  EXPECT_EQ(little_test.GetTapNote(0, 12).type_, TapNoteType_Empty);
  EXPECT_EQ(little_test.GetTapNote(0, 48).type_, TapNoteType_Tap);

  // RemoveAllTapsOfType & RemoveAllTapsExceptForType.
  NoteData ak_removed = nd;
  NoteDataUtil::RemoveAllTapsOfType(ak_removed, TapNoteType_AutoKeysound);
  EXPECT_TRUE(ak_removed.IsTrackEmpty(2));
  EXPECT_FALSE(ak_removed.IsTrackEmpty(0));

  NoteData ak_only = nd;
  NoteDataUtil::RemoveAllTapsExceptForType(ak_only, TapNoteType_AutoKeysound);
  EXPECT_TRUE(ak_only.IsTrackEmpty(0));
  EXPECT_TRUE(ak_only.IsTrackEmpty(1));
  EXPECT_FALSE(ak_only.IsTrackEmpty(2));
  EXPECT_TRUE(ak_only.IsTrackEmpty(3));
}

TEST(NoteDataTest, LoadAndSerializeSMRoundTripWithHoldsAndQuantizations) {
  const std::string sm_data =
      "1000\n"
      "0200\n"
      "004M\n"
      "L30F\n"
      ",\n"
      "0030\n"
      "0000\n"
      "1000\n"
      "0000\n"
      "0100\n"
      "0000\n"
      "0010\n"
      "0001\n";

  NoteData nd;
  nd.SetNumTracks(4);
  NoteDataUtil::LoadFromSMNoteDataString(nd, sm_data, false);

  std::string out;
  NoteDataUtil::GetSMNoteDataString(nd, out, false);
  const std::string expected_sm =
      "1000\n"
      "0200\n"
      "004M\n"
      "L30F\n"
      ",0030\n"
      "0000\n"
      "1000\n"
      "0000\n"
      "0100\n"
      "0000\n"
      "0010\n"
      "0001\n";
  EXPECT_EQ(out, expected_sm);

  // Round-trip on a chart with zero holds.
  const std::string no_holds =
      "1000\n"
      "0100\n"
      "0010\n"
      "0001\n";
  NoteData nd_no_holds;
  nd_no_holds.SetNumTracks(4);
  NoteDataUtil::LoadFromSMNoteDataString(nd_no_holds, no_holds, false);
  std::string out_no_holds;
  NoteDataUtil::GetSMNoteDataString(nd_no_holds, out_no_holds, false);
  EXPECT_EQ(out_no_holds, no_holds);
}

TEST(NoteDataTest, SerializeHoldTailQuantizationKeysoundAndAutoKeysoundInside) {
  // Hold on track 0 starts on beat 0 and ends on a 16th note (row 12) within
  // the same measure, forcing 16th quantization even though no note head is on
  // a 16th. Hold on track 1 has a keysound [7] and an AutoKeysound inside it,
  // spanning into measure 1.
  NoteData nd;
  nd.SetNumTracks(4);
  TapNote hold0 = TAP_ORIGINAL_HOLD_HEAD;
  hold0.duration_ = 12;
  nd.SetTapNote(0, 0, hold0);

  TapNote hold1 = TAP_ORIGINAL_HOLD_HEAD;
  hold1.duration_ = 240;  // ends at row 240 (beat 5, inside measure 1)
  hold1.keysound_index_ = 7;
  nd.SetTapNote(1, 0, hold1);
  nd.SetTapNote(1, 96, TAP_ORIGINAL_AUTO_KEYSOUND);

  std::string out;
  NoteDataUtil::GetSMNoteDataString(nd, out, false);
  const std::string expected =
      "22[7]00\n"
      "3000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0K00\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      ",0000\n"
      "03[7]00\n"
      "0000\n"
      "0000\n";
  EXPECT_EQ(out, expected);
}

TEST(NoteDataTest, SerializeEmptyAndMeasureComments) {
  NoteData empty;
  empty.SetNumTracks(4);
  std::string out;
  NoteDataUtil::GetSMNoteDataString(empty, out, true);
  EXPECT_EQ(
      out,
      "  // measure 0\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n");

  empty.SetTapNote(0, 192, TAP_ORIGINAL_TAP);
  NoteDataUtil::GetSMNoteDataString(empty, out, true);
  EXPECT_EQ(
      out,
      "  // measure 0\n"
      "0000\n"
      "0000\n"
      "0000\n"
      "0000\n"
      ",  // measure 1\n"
      "1000\n"
      "0000\n"
      "0000\n"
      "0000\n");
}

TEST(NoteDataTest, SerializeTouchingOverlappingAndOverwritingHoldTails) {
  NoteData nd;
  nd.SetNumTracks(4);

  // Track 0: Hold A [0, 48] touches Hold B [48, 96].
  // Tail of A overwrites head of B at row 48, and tail of B still emits at 96.
  TapNote hold_a = TAP_ORIGINAL_HOLD_HEAD;
  hold_a.duration_ = 48;
  hold_a.keysound_index_ = 1;
  TapNote hold_b = TAP_ORIGINAL_HOLD_HEAD;
  hold_b.duration_ = 48;
  hold_b.keysound_index_ = 2;
  nd.SetTapNote(0, 0, hold_a);
  nd.SetTapNote(0, 48, hold_b);

  // Track 1: Nested holds sharing tail at row 144 (later head's keysound wins)
  // plus a tap at row 144 overwritten by the tail.
  TapNote outer = TAP_ORIGINAL_HOLD_HEAD;
  outer.duration_ = 144;
  outer.keysound_index_ = 3;
  TapNote inner = TAP_ORIGINAL_HOLD_HEAD;
  inner.duration_ = 96;
  inner.keysound_index_ = 4;
  nd.SetTapNote(1, 0, outer);
  nd.SetTapNote(1, 48, inner);
  nd.SetTapNote(1, 144, TAP_ORIGINAL_TAP);

  // Track 2: Nested hold ending strictly earlier than outer hold.
  TapNote outer2 = TAP_ORIGINAL_HOLD_HEAD;
  outer2.duration_ = 144;
  TapNote inner2 = TAP_ORIGINAL_HOLD_HEAD;
  inner2.duration_ = 48;
  nd.SetTapNote(2, 0, outer2);
  nd.SetTapNote(2, 48, inner2);

  std::string out;
  NoteDataUtil::GetSMNoteDataString(nd, out, false);
  EXPECT_EQ(
      out,
      "2[1]2[3]20\n"
      "3[1]2[4]20\n"
      "3[2]030\n"
      "03[4]30\n");
}

TEST(NoteDataTest, SerializeMixedQuantizations) {
  // 12th (row 16) + 16th (row 12) -> gcd = 4 -> 48th (48 rows in measure).
  NoteData nd;
  nd.SetNumTracks(4);
  nd.SetTapNote(0, 12, TAP_ORIGINAL_TAP);
  nd.SetTapNote(1, 16, TAP_ORIGINAL_TAP);

  std::string out;
  NoteDataUtil::GetSMNoteDataString(nd, out, false);
  int lines = 0;
  for (char c : out) {
    if (c == '\n') {
      ++lines;
    }
  }
  EXPECT_EQ(lines, 48);

  // Row 2 -> gcd = 2 -> 192nd (192 rows in measure).
  NoteData nd192;
  nd192.SetNumTracks(4);
  nd192.SetTapNote(0, 2, TAP_ORIGINAL_TAP);
  NoteDataUtil::GetSMNoteDataString(nd192, out, false);
  lines = 0;
  for (char c : out) {
    if (c == '\n') {
      ++lines;
    }
  }
  EXPECT_EQ(lines, 192);
}

}  // namespace
