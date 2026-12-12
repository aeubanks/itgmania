#include <gtest/gtest.h>

#include "NoteData.h"
#include "NoteDataUtil.h"
#include "NoteTypes.h"
#include "TimingData.h"
#include "TimingSegments.h"

namespace {

constexpr float kEpsilon = 1e-4f;

void AddBpm(TimingData& td, float beat, float bpm) {
  td.AddSegment(BPMSegment(BeatToNoteRow(beat), bpm));
}

void AddStop(TimingData& td, float beat, float seconds) {
  td.AddSegment(StopSegment(BeatToNoteRow(beat), seconds));
}

void AddDelay(TimingData& td, float beat, float seconds) {
  td.AddSegment(DelaySegment(BeatToNoteRow(beat), seconds));
}

void AddWarp(TimingData& td, float beat, float length) {
  td.AddSegment(WarpSegment(BeatToNoteRow(beat), length));
}

void ExpectBeat(TimingData& td, float time, float beat) {
  EXPECT_NEAR(td.GetBeatFromElapsedTimeNoOffset(time), beat, kEpsilon)
      << "time " << time;
}

void ExpectTime(TimingData& td, float beat, float time) {
  EXPECT_NEAR(td.GetElapsedTimeFromBeatNoOffset(beat), time, kEpsilon)
      << "beat " << beat;
}

struct TimeBeatCase {
  float time_;
  float beat_;
};

struct BeatTimeCase {
  float beat_;
  float time_;
};

}  // namespace

TEST(TimingDataTest, ConstantBpm) {
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));

  ExpectBeat(td, 60.0f, 120.0f);
  ExpectBeat(td, -60.0f, -120.0f);
  ExpectBeat(td, 100000.0f, 200000.0f);
  ExpectBeat(td, -100000.0f, -200000.0f);

  ExpectTime(td, 60.0f, 30.0f);
  ExpectTime(td, -60.0f, -30.0f);
  ExpectTime(td, 100000.0f, 50000.0f);
  ExpectTime(td, -100000.0f, -50000.0f);

  EXPECT_FLOAT_EQ(td.GetBPMAtBeat(0.0f), 120.0f);
  EXPECT_FLOAT_EQ(td.GetBPMAtBeat(100000.0f), 120.0f);
}

TEST(TimingDataTest, BpmChange) {
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));
  AddBpm(td, 10.0f, 60.0f);

  EXPECT_FLOAT_EQ(td.GetBPMAtBeat(9.9f), 120.0f);
  EXPECT_FLOAT_EQ(td.GetBPMAtBeat(10.0f), 60.0f);

  ExpectBeat(td, 4.0f, 8.0f);
  ExpectBeat(td, 5.0f, 10.0f);
  ExpectBeat(td, 5.5f, 10.5f);

  ExpectTime(td, 9.0f, 4.5f);
  ExpectTime(td, 10.0f, 5.0f);
  ExpectTime(td, 11.0f, 6.0f);
}

TEST(TimingDataTest, Stops) {
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));
  AddBpm(td, 10.0f, 60.0f);
  AddStop(td, 5.0f, 2.0f);
  AddStop(td, 15.0f, 5.0f);

  const TimeBeatCase timeToBeat[] = {
      {1.0f, 2.0f},   {2.5f, 5.0f},   {3.0f, 5.0f},   {4.5f, 5.0f},
      {5.0f, 6.0f},   {7.0f, 10.0f},  {8.0f, 11.0f},  {12.0f, 15.0f},
      {14.0f, 15.0f}, {17.0f, 15.0f}, {18.0f, 16.0f},
  };
  for (const TimeBeatCase& c : timeToBeat) {
    SCOPED_TRACE(c.time_);
    ExpectBeat(td, c.time_, c.beat_);
  }

  const BeatTimeCase beatToTime[] = {
      {1.0f, 0.5f},  {2.0f, 1.0f},  {5.0f, 2.5f},   {6.0f, 5.0f},
      {10.0f, 7.0f}, {12.0f, 9.0f}, {15.0f, 12.0f}, {16.0f, 18.0f},
  };
  for (const BeatTimeCase& c : beatToTime) {
    SCOPED_TRACE(c.beat_);
    ExpectTime(td, c.beat_, c.time_);
  }

  TimingData::GetBeatArgs args;
  args.elapsed_time_ = 3.0f;
  td.GetBeatAndBPSFromElapsedTimeNoOffset(args);
  EXPECT_FLOAT_EQ(args.beat_, 5.0f);
  EXPECT_FLOAT_EQ(args.bps_out_, 2.0f);
  EXPECT_TRUE(args.freeze_out_);
  EXPECT_FALSE(args.delay_out_);
}

TEST(TimingDataTest, StopAtBeatZero) {
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));
  AddStop(td, 0.0f, 1.0f);

  ExpectBeat(td, -1.0f, -2.0f);
  ExpectBeat(td, 0.0f, 0.0f);
  ExpectBeat(td, 0.5f, 0.0f);
  ExpectBeat(td, 1.0f, 0.0f);
  ExpectBeat(td, 2.0f, 2.0f);

  ExpectTime(td, -1.0f, -0.5f);
  ExpectTime(td, 0.0f, 0.0f);
  ExpectTime(td, 1.0f, 1.5f);
  ExpectTime(td, 2.0f, 2.0f);

  TimingData::GetBeatArgs args;
  args.elapsed_time_ = 0.5f;
  td.GetBeatAndBPSFromElapsedTimeNoOffset(args);
  EXPECT_FLOAT_EQ(args.beat_, 0.0f);
  EXPECT_TRUE(args.freeze_out_);
  EXPECT_FALSE(args.delay_out_);
}

TEST(TimingDataTest, DelayAndStopOnSameRow) {
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));
  AddDelay(td, 5.0f, 1.0f);
  AddStop(td, 5.0f, 2.0f);

  ExpectBeat(td, 2.0f, 4.0f);
  ExpectBeat(td, 2.5f, 5.0f);
  ExpectBeat(td, 3.0f, 5.0f);
  ExpectBeat(td, 3.5f, 5.0f);
  ExpectBeat(td, 4.0f, 5.0f);
  ExpectBeat(td, 5.5f, 5.0f);
  ExpectBeat(td, 6.0f, 6.0f);

  ExpectTime(td, 4.0f, 2.0f);
  ExpectTime(td, 5.0f, 3.5f);
  ExpectTime(td, 6.0f, 6.0f);

  TimingData::GetBeatArgs delayArgs;
  delayArgs.elapsed_time_ = 3.0f;
  td.GetBeatAndBPSFromElapsedTimeNoOffset(delayArgs);
  EXPECT_FLOAT_EQ(delayArgs.beat_, 5.0f);
  EXPECT_FALSE(delayArgs.freeze_out_);
  EXPECT_TRUE(delayArgs.delay_out_);

  TimingData::GetBeatArgs stopArgs;
  stopArgs.elapsed_time_ = 4.0f;
  td.GetBeatAndBPSFromElapsedTimeNoOffset(stopArgs);
  EXPECT_FLOAT_EQ(stopArgs.beat_, 5.0f);
  EXPECT_TRUE(stopArgs.freeze_out_);
  EXPECT_FALSE(stopArgs.delay_out_);
}

TEST(TimingDataTest, Warps) {
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));
  AddWarp(td, 2.0f, 2.0f);

  ExpectBeat(td, 0.5f, 1.0f);
  ExpectBeat(td, 0.75f, 1.5f);
  ExpectBeat(td, 1.0f, 4.0f);
  ExpectBeat(td, 1.25f, 4.5f);
  ExpectBeat(td, 1.5f, 5.0f);

  ExpectTime(td, 1.0f, 0.5f);
  ExpectTime(td, 1.5f, 0.75f);
  ExpectTime(td, 2.0f, 1.0f);
  ExpectTime(td, 3.0f, 1.0f);
  ExpectTime(td, 4.0f, 1.0f);
  ExpectTime(td, 5.0f, 1.5f);
  ExpectTime(td, 6.0f, 2.0f);

  TimingData::GetBeatArgs args;
  args.elapsed_time_ = 1.25f;
  td.GetBeatAndBPSFromElapsedTimeNoOffset(args);
  EXPECT_FLOAT_EQ(args.beat_, 4.5f);
  EXPECT_EQ(args.warp_begin_out_, BeatToNoteRow(2.0f));
  EXPECT_FLOAT_EQ(args.warp_dest_out_, 4.0f);
}

TEST(TimingDataTest, LookupInvalidation) {
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));

  ExpectBeat(td, 6.0f, 12.0f);

  AddBpm(td, 10.0f, 60.0f);

  ExpectBeat(td, 6.0f, 11.0f);
  ExpectTime(td, 11.0f, 6.0f);
  ExpectBeat(td, 6.0f, 11.0f);
}

TEST(TimingDataTest, BeatZeroOffset) {
  TimingData td(0.5f);
  td.AddSegment(BPMSegment(0, 120.0f));

  ExpectTime(td, 0.0f, -0.5f);
  ExpectTime(td, 1.0f, 0.0f);
  ExpectTime(td, 2.0f, 0.5f);

  ExpectBeat(td, -0.5f, 0.0f);
  ExpectBeat(td, 0.0f, 1.0f);
  ExpectBeat(td, 0.5f, 2.0f);
}

TEST(TimingDataTest, EmptyDefaultSegments) {
  TimingData empty_td;
  EXPECT_FALSE(empty_td.HasSegmentAtRow(0, SEGMENT_BPM));
  EXPECT_FLOAT_EQ(empty_td.GetBPMAtRow(0), 60.0f);
  empty_td.AdjustBPSAtBeat(0.0f, 1.0f);  // no-op when empty
  EXPECT_FLOAT_EQ(empty_td.GetBPMAtRow(0), 60.0f);
  empty_td.AddSegment(StopSegment(0, 0.0f));
  EXPECT_TRUE(empty_td.GetTimingSegments(SEGMENT_STOP).empty());

  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));
  td.TidyUpData(false);

  EXPECT_TRUE(td.IsSafeFullTiming());
  EXPECT_FLOAT_EQ(td.GetBPMAtRow(-ROWS_PER_BEAT), 120.0f);
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_TIME_SIG).empty());
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_TICKCOUNT).empty());
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_COMBO).empty());
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_LABEL).empty());
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_SPEED).empty());
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_SCROLL).empty());

  EXPECT_EQ(td.GetTimeSignatureNumAtRow(0), 4);
  EXPECT_FLOAT_EQ(td.GetStopAtRow(0), 0.0f);
  EXPECT_FLOAT_EQ(td.GetDelayAtRow(0), 0.0f);
  EXPECT_FLOAT_EQ(td.GetWarpAtRow(0), 0.0f);
  EXPECT_FLOAT_EQ(td.GetFakeAtRow(0), 0.0f);
  EXPECT_EQ(td.GetTickcountAtRow(0), int{TickcountSegment::kDefaultTickCount});
  EXPECT_EQ(td.GetComboAtRow(0), 1);
  EXPECT_EQ(td.GetMissComboAtRow(0), 1);
  EXPECT_EQ(td.GetLabelAtRow(0), "Song Start");
  EXPECT_TRUE(td.DoesLabelExist("Song Start"));
  EXPECT_FALSE(td.DoesLabelExist("Other"));
  EXPECT_FLOAT_EQ(td.GetSpeedPercentAtRow(0), 1.0f);
  EXPECT_FLOAT_EQ(td.GetSpeedWaitAtRow(0), 0.0f);
  EXPECT_EQ(td.GetSpeedModeAtRow(0), SpeedSegment::UNIT_BEATS);
  EXPECT_FLOAT_EQ(td.GetDisplayedSpeedPercent(4.0f, 2.0f), 1.0f);
  EXPECT_FLOAT_EQ(td.GetScrollAtRow(0), 1.0f);
  EXPECT_FALSE(td.HasSpeedChanges());
  EXPECT_FALSE(td.HasScrollChanges());
  EXPECT_FALSE(td.HasSegmentAtRow(0, SEGMENT_SPEED));

  int measure = -1, beat = -1, rem = -1;
  td.NoteRowToMeasureAndBeat(BeatToNoteRow(5.5f), measure, beat, rem);
  EXPECT_EQ(measure, 1);
  EXPECT_EQ(beat, 1);
  EXPECT_EQ(rem, ROWS_PER_BEAT / 2);

  td.DeleteRows(0, ROWS_PER_BEAT * 4);
  EXPECT_EQ(td.GetTimeSignatureNumAtRow(0), 4);
  EXPECT_EQ(td.GetLabelAtRow(0), "Song Start");

  // AdjustBPSAtBeat updates BPM and invalidates cached beat/time lookups.
  td.AdjustBPSAtBeat(0.0f, 1.0f);  // 2 BPS (120 BPM) -> 3 BPS (180 BPM)
  EXPECT_FLOAT_EQ(td.GetBPMAtBeat(0.0f), 180.0f);
  ExpectBeat(td, 1.0f, 3.0f);
}

TEST(TimingDataTest, IndefiniteSegmentsStartingAfterRowZero) {
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));
  td.TidyUpData(false);

  const int row4 = BeatToNoteRow(4.0f);
  td.AddSegment(TimeSignatureSegment(row4, 3, 4));
  td.AddSegment(TickcountSegment(row4, 2));
  td.AddSegment(ComboSegment(row4, 3, 2));
  td.AddSegment(LabelSegment(row4, "Chorus"));
  td.AddSegment(SpeedSegment(row4, 2.0f, 0.0f, SpeedSegment::UNIT_BEATS));
  td.AddSegment(ScrollSegment(row4, 0.5f));

  // Before beat 4: row-0 default was materialized when adding at beat 4.
  EXPECT_TRUE(td.HasSegmentAtRow(0, SEGMENT_TIME_SIG));
  EXPECT_TRUE(td.HasSegmentAtRow(0, SEGMENT_SPEED));
  EXPECT_TRUE(td.HasSegmentAtRow(row4, SEGMENT_SPEED));
  EXPECT_EQ(td.GetTimingSegments(SEGMENT_TIME_SIG).size(), 2u);
  EXPECT_EQ(td.GetTimingSegments(SEGMENT_TIME_SIG)[0]->GetRow(), 0);
  EXPECT_EQ(td.GetTimingSegments(SEGMENT_SCROLL).size(), 2u);
  EXPECT_EQ(td.GetTimingSegments(SEGMENT_SCROLL)[0]->GetRow(), 0);

  EXPECT_EQ(td.GetTimeSignatureNumAtRow(0), 4);
  EXPECT_EQ(td.GetTickcountAtRow(0), int{TickcountSegment::kDefaultTickCount});
  EXPECT_EQ(td.GetComboAtRow(0), 1);
  EXPECT_EQ(td.GetMissComboAtRow(0), 1);
  EXPECT_EQ(td.GetLabelAtRow(0), "Song Start");
  EXPECT_TRUE(td.DoesLabelExist("Song Start"));
  EXPECT_TRUE(td.DoesLabelExist("Chorus"));
  EXPECT_FLOAT_EQ(td.GetSpeedPercentAtRow(0), 1.0f);
  EXPECT_FLOAT_EQ(
      td.GetDisplayedSpeedPercent(0.0f, td.GetElapsedTimeFromBeat(0.0f)), 1.0f);
  EXPECT_FLOAT_EQ(
      td.GetDisplayedSpeedPercent(4.0f, td.GetElapsedTimeFromBeat(4.0f)), 2.0f);
  EXPECT_FLOAT_EQ(td.GetScrollAtRow(0), 1.0f);
  EXPECT_TRUE(td.HasScrollChanges());

  // At beat 4: explicit segments apply.
  EXPECT_EQ(td.GetTimeSignatureNumAtRow(row4), 3);
  EXPECT_EQ(td.GetTickcountAtRow(row4), 2);
  EXPECT_EQ(td.GetComboAtRow(row4), 3);
  EXPECT_EQ(td.GetMissComboAtRow(row4), 2);
  EXPECT_EQ(td.GetLabelAtRow(row4), "Chorus");
  EXPECT_FLOAT_EQ(td.GetSpeedPercentAtRow(row4), 2.0f);
  EXPECT_FLOAT_EQ(td.GetScrollAtRow(row4), 0.5f);

  // Leading 4/4 before 3/4 at beat 4.
  int measure = -1, beat = -1, rem = -1;
  td.NoteRowToMeasureAndBeat(BeatToNoteRow(2.0f), measure, beat, rem);
  EXPECT_EQ(measure, 0);
  EXPECT_EQ(beat, 2);
  EXPECT_EQ(rem, 0);
  td.NoteRowToMeasureAndBeat(BeatToNoteRow(5.0f), measure, beat, rem);
  EXPECT_EQ(measure, 1);
  EXPECT_EQ(beat, 1);
  EXPECT_EQ(rem, 0);
  td.NoteRowToMeasureAndBeat(BeatToNoteRow(7.0f), measure, beat, rem);
  EXPECT_EQ(measure, 2);
  EXPECT_EQ(beat, 0);
  EXPECT_EQ(rem, 0);

  // Hold ticks across default tickcount [0, beat 4) and beat 4+ (2/beat).
  // Holds are [start, end): [0, 4) = 16 ticks, [4, 6) = 4 ticks.
  NoteData nd;
  nd.SetNumTracks(4);
  nd.AddHoldNote(0, 0, BeatToNoteRow(6.0f), TAP_ORIGINAL_HOLD_HEAD);
  EXPECT_EQ(NoteDataUtil::GetTotalHoldTicks(&nd, &td), 20u);

  TimingData empty_ticks_td;
  empty_ticks_td.AddSegment(BPMSegment(0, 120.0f));
  empty_ticks_td.TidyUpData(false);
  EXPECT_EQ(NoteDataUtil::GetTotalHoldTicks(&nd, &empty_ticks_td), 24u);

  // ClearRange removes the beat-4 scroll and collapses sole row-0 default to
  // empty.
  td.ClearRange(row4, row4, SEGMENT_SCROLL);
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_SCROLL).empty());
  EXPECT_FALSE(td.HasScrollChanges());

  // Resetting beat-4 time signature back to 4/4 collapses back to empty.
  td.AddSegment(TimeSignatureSegment(row4, 4, 4));
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_TIME_SIG).empty());
}

TEST(TimingDataTest, CanonicalDefaultCollapsingAndEquality) {
  TimingData clean;
  clean.AddSegment(BPMSegment(0, 120.0f));
  clean.TidyUpData(false);

  // Explicit .ssc row-0 default tags collapse to empty and compare equal.
  TimingData ssc_defaults;
  ssc_defaults.AddSegment(BPMSegment(0, 120.0f));
  ssc_defaults.AddSegment(TimeSignatureSegment(0, 4, 4));
  ssc_defaults.AddSegment(TickcountSegment(0, 4));
  ssc_defaults.AddSegment(ComboSegment(0, 1, 1));
  ssc_defaults.AddSegment(LabelSegment(0, "Song Start"));
  ssc_defaults.AddSegment(
      SpeedSegment(0, 1.0f, 0.0f, SpeedSegment::UNIT_BEATS));
  ssc_defaults.AddSegment(ScrollSegment(0, 1.0f));
  ssc_defaults.TidyUpData(false);

  EXPECT_TRUE(ssc_defaults.GetTimingSegments(SEGMENT_TIME_SIG).empty());
  EXPECT_TRUE(ssc_defaults.GetTimingSegments(SEGMENT_TICKCOUNT).empty());
  EXPECT_TRUE(ssc_defaults.GetTimingSegments(SEGMENT_COMBO).empty());
  EXPECT_TRUE(ssc_defaults.GetTimingSegments(SEGMENT_LABEL).empty());
  EXPECT_TRUE(ssc_defaults.GetTimingSegments(SEGMENT_SPEED).empty());
  EXPECT_TRUE(ssc_defaults.GetTimingSegments(SEGMENT_SCROLL).empty());
  EXPECT_EQ(clean, ssc_defaults);

  // SetTimingSegments canonicalizes cached sole row-0 defaults too.
  TimingData from_cache;
  from_cache.AddSegment(BPMSegment(0, 120.0f));
  std::vector<TimingSegment*> cached_scroll = {new ScrollSegment(0, 1.0f)};
  from_cache.SetTimingSegments(SEGMENT_SCROLL, std::move(cached_scroll));
  EXPECT_TRUE(from_cache.GetTimingSegments(SEGMENT_SCROLL).empty());
  EXPECT_EQ(clean, from_cache);

  // Near-default floats within TimingSegment::kEpsilon collapse consistently
  // with operator==.
  TimingData eps_td;
  eps_td.AddSegment(BPMSegment(0, 120.0f));
  eps_td.AddSegment(ScrollSegment(BeatToNoteRow(4.0f), 1.0f + 1e-7f));
  eps_td.AddSegment(SpeedSegment(
      BeatToNoteRow(4.0f), 1.0f + 1e-7f, 1e-7f, SpeedSegment::UNIT_BEATS));
  EXPECT_TRUE(eps_td.GetTimingSegments(SEGMENT_SCROLL).empty());
  EXPECT_TRUE(eps_td.GetTimingSegments(SEGMENT_SPEED).empty());

  // Negative-row sole default collapses to empty, and Copy preserves exact
  // equality (including negative-row segments + InsertRows(0, ...)).
  TimingData neg_td;
  neg_td.AddSegment(BPMSegment(0, 120.0f));
  neg_td.AddSegment(ScrollSegment(-ROWS_PER_BEAT, 2.0f));
  neg_td.AddSegment(ScrollSegment(-ROWS_PER_BEAT, 1.0f));
  EXPECT_TRUE(neg_td.GetTimingSegments(SEGMENT_SCROLL).empty());
  EXPECT_FALSE(neg_td.HasScrollChanges());

  neg_td.AddSegment(ScrollSegment(-ROWS_PER_BEAT, 2.0f));
  neg_td.AddSegment(ScrollSegment(BeatToNoteRow(4.0f), 3.0f));
  neg_td.AddSegment(ScrollSegment(-ROWS_PER_BEAT, 1.0f));
  TimingData neg_copy(neg_td);
  EXPECT_EQ(neg_copy, neg_td);

  neg_td.InsertRows(0, BeatToNoteRow(4.0f));
  EXPECT_EQ(
      neg_td.GetTimingSegments(SEGMENT_SCROLL)[0]->GetRow(), -ROWS_PER_BEAT);
  EXPECT_EQ(
      neg_td.GetTimingSegments(SEGMENT_SCROLL)[1]->GetRow(),
      BeatToNoteRow(8.0f));

  // Shifting a negative-row first segment past row 0 pins it to row 0.
  neg_td.InsertRows(-ROWS_PER_BEAT, BeatToNoteRow(2.0f));
  EXPECT_EQ(neg_td.GetTimingSegments(SEGMENT_SCROLL)[0]->GetRow(), 0);
  EXPECT_EQ(
      neg_td.GetTimingSegments(SEGMENT_SCROLL)[1]->GetRow(),
      BeatToNoteRow(10.0f));

  // InsertRows(0, ...) on empty TimingData is a safe no-op.
  TimingData empty_ins;
  empty_ins.InsertRows(0, BeatToNoteRow(4.0f));
  EXPECT_TRUE(empty_ins.empty());
}

TEST(TimingDataTest, AddSegmentBeforeAndOverwritingFirstSegment) {
  TimingData td;
  const int row0 = 0;
  const int row2 = BeatToNoteRow(2.0f);
  const int row4 = BeatToNoteRow(4.0f);
  const int row8 = BeatToNoteRow(8.0f);

  // Inserting before segs[0] on BPM (which can start at > 0 pre-TidyUp) keeps
  // sorted order even when matching segs[1].
  td.AddSegment(BPMSegment(row4, 180.0f));
  td.AddSegment(BPMSegment(row8, 120.0f));
  td.AddSegment(BPMSegment(row2, 120.0f));
  const auto& bpms = td.GetTimingSegments(SEGMENT_BPM);
  ASSERT_EQ(bpms.size(), 3u);
  EXPECT_EQ(bpms[0]->GetRow(), row2);
  EXPECT_EQ(bpms[1]->GetRow(), row4);
  EXPECT_EQ(bpms[2]->GetRow(), row8);

  // Inserting before segs[0] with same value moves segs[0] earlier.
  td.AddSegment(BPMSegment(row0, 120.0f));
  ASSERT_EQ(bpms.size(), 3u);
  EXPECT_EQ(bpms[0]->GetRow(), row0);

  // Overwriting segs[0] with same value as segs[1] merges cleanly without
  // leaving duplicate segments on the same row.
  td.AddSegment(BPMSegment(row0, 180.0f));
  ASSERT_EQ(bpms.size(), 2u);
  EXPECT_EQ(bpms[0]->GetRow(), row0);
  EXPECT_FLOAT_EQ(ToBPM(bpms[0])->GetBPM(), 180.0f);
  EXPECT_EQ(bpms[1]->GetRow(), row8);

  // Overwriting row-0 optional indefinite segment to match next default
  // collapses all the way back to empty.
  td.AddSegment(SpeedSegment(row0, 2.0f, 0.0f, SpeedSegment::UNIT_BEATS));
  td.AddSegment(SpeedSegment(row8, 1.0f, 0.0f, SpeedSegment::UNIT_BEATS));
  EXPECT_EQ(td.GetTimingSegments(SEGMENT_SPEED).size(), 2u);
  td.AddSegment(SpeedSegment(row0, 1.0f, 0.0f, SpeedSegment::UNIT_BEATS));
  EXPECT_TRUE(td.GetTimingSegments(SEGMENT_SPEED).empty());
}

TEST(TimingDataTest, RegionClipboardAndInsertRows) {
  const int row4 = BeatToNoteRow(4.0f);
  const int row6 = BeatToNoteRow(6.0f);
  const int row8 = BeatToNoteRow(8.0f);
  const int row12 = BeatToNoteRow(12.0f);

  // Copy a region containing a scroll gimmick and a reset-to-default, then
  // paste it into another song without losing the reset or clobbering row 0.
  TimingData src;
  src.AddSegment(BPMSegment(0, 120.0f));
  src.AddSegment(ScrollSegment(row4, 2.0f));
  src.AddSegment(ScrollSegment(row6, 1.0f));

  TimingData::SegmentClipboard clip;
  src.CopyRange(row4, row8, SEGMENT_SCROLL, clip);
  EXPECT_FALSE(clip.empty());

  TimingData dst;
  dst.AddSegment(BPMSegment(0, 120.0f));
  dst.AddSegment(ScrollSegment(0, 0.5f));
  dst.PasteRange(row12, clip);
  EXPECT_FLOAT_EQ(dst.GetScrollAtRow(0), 0.5f);
  EXPECT_FLOAT_EQ(dst.GetScrollAtRow(row12), 2.0f);
  EXPECT_FLOAT_EQ(dst.GetScrollAtRow(row12 + (row6 - row4)), 1.0f);

  // InsertRows at row 0 pins both BPM and optional indefinite segments at 0.
  TimingData ins;
  ins.AddSegment(BPMSegment(0, 120.0f));
  ins.AddSegment(TimeSignatureSegment(row4, 3, 4));
  ins.InsertRows(0, row4);
  EXPECT_EQ(ins.GetTimingSegments(SEGMENT_BPM)[0]->GetRow(), 0);
  ASSERT_EQ(ins.GetTimingSegments(SEGMENT_TIME_SIG).size(), 2u);
  EXPECT_EQ(ins.GetTimingSegments(SEGMENT_TIME_SIG)[0]->GetRow(), 0);
  EXPECT_EQ(ins.GetTimingSegments(SEGMENT_TIME_SIG)[1]->GetRow(), row8);
}

TEST(TimingDataTest, EdgeCasesLeadInTimeSigBoundsHoldTicksWarpAndDelete) {
  // IsSafeFullTiming requires a BPM at row 0.
  TimingData mid_bpm_td;
  mid_bpm_td.AddSegment(BPMSegment(BeatToNoteRow(4.0f), 120.0f));
  EXPECT_FALSE(mid_bpm_td.IsSafeFullTiming());
  mid_bpm_td.AddSegment(BPMSegment(0, 120.0f));
  EXPECT_TRUE(mid_bpm_td.IsSafeFullTiming());

  // Explicit row-0 non-BPM indefinite segments apply during negative lead-in.
  TimingData lead_td;
  lead_td.AddSegment(BPMSegment(0, 120.0f));
  lead_td.AddSegment(TimeSignatureSegment(0, 3, 4));
  lead_td.AddSegment(SpeedSegment(0, 2.0f, 0.0f, SpeedSegment::UNIT_BEATS));
  lead_td.AddSegment(LabelSegment(0, "Intro"));
  lead_td.AddSegment(ScrollSegment(0, 0.5f));
  const int neg_row = -ROWS_PER_BEAT;
  EXPECT_EQ(lead_td.GetTimeSignatureNumAtRow(neg_row), 3);
  EXPECT_FLOAT_EQ(lead_td.GetSpeedPercentAtRow(neg_row), 2.0f);
  EXPECT_EQ(lead_td.GetLabelAtRow(neg_row), "Intro");
  EXPECT_FLOAT_EQ(lead_td.GetScrollAtRow(neg_row), 0.5f);
  EXPECT_FALSE(lead_td.HasSegmentAtRow(neg_row, SEGMENT_SPEED));

  // ForEachTimeSignatureRange respects end_row bounds.
  TimingData ts_td;
  ts_td.AddSegment(TimeSignatureSegment(192, 3, 4));
  ts_td.AddSegment(TimeSignatureSegment(384, 5, 4));
  std::vector<TimingData::TimeSignatureRange> ranges;
  ts_td.ForEachTimeSignatureRange(
      0, [&](const TimingData::TimeSignatureRange& r) { ranges.push_back(r); });
  EXPECT_TRUE(ranges.empty());

  ts_td.ForEachTimeSignatureRange(
      100,
      [&](const TimingData::TimeSignatureRange& r) { ranges.push_back(r); });
  ASSERT_EQ(ranges.size(), 1u);
  EXPECT_EQ(ranges[0].start_row, 0);
  EXPECT_EQ(ranges[0].end_row, 100);
  EXPECT_EQ(ranges[0].num, 4);

  ranges.clear();
  ts_td.ForEachTimeSignatureRange(
      300,
      [&](const TimingData::TimeSignatureRange& r) { ranges.push_back(r); });
  ASSERT_EQ(ranges.size(), 2u);
  EXPECT_EQ(ranges[0].start_row, 0);
  EXPECT_EQ(ranges[0].end_row, 192);
  EXPECT_EQ(ranges[1].start_row, 192);
  EXPECT_EQ(ranges[1].end_row, 300);
  EXPECT_EQ(ranges[1].num, 3);

  // GetTotalHoldTicks ignores tickcount segments starting at/after end.
  TimingData tick_td;
  tick_td.AddSegment(BPMSegment(0, 120.0f));
  tick_td.AddSegment(TickcountSegment(BeatToNoteRow(1000.0f), 2));
  NoteData empty_nd;
  empty_nd.SetNumTracks(4);
  EXPECT_EQ(NoteDataUtil::GetTotalHoldTicks(&empty_nd, &tick_td), 0u);
  NoteData short_nd;
  short_nd.SetNumTracks(4);
  short_nd.AddHoldNote(0, 0, BeatToNoteRow(2.0f), TAP_ORIGINAL_HOLD_HEAD);
  EXPECT_EQ(NoteDataUtil::GetTotalHoldTicks(&short_nd, &tick_td), 8u);

  // GetDisplayedSpeedPercent returns 1.0 before speeds[0] even across a warp.
  TimingData warp_td;
  warp_td.AddSegment(BPMSegment(0, 120.0f));
  warp_td.AddSegment(WarpSegment(BeatToNoteRow(2.0f), 4.0f));
  warp_td.AddSegment(
      SpeedSegment(BeatToNoteRow(4.0f), 2.0f, 0.0f, SpeedSegment::UNIT_BEATS));
  EXPECT_FLOAT_EQ(
      warp_td.GetDisplayedSpeedPercent(3.0f, warp_td.GetElapsedTimeFromBeat(3)),
      1.0f);
  EXPECT_FLOAT_EQ(
      warp_td.GetDisplayedSpeedPercent(4.0f, warp_td.GetElapsedTimeFromBeat(4)),
      2.0f);

  // DeleteRows before, after, and spanning across the first non-BPM segment.
  TimingData del_td;
  del_td.AddSegment(BPMSegment(0, 120.0f));
  del_td.AddSegment(
      SpeedSegment(BeatToNoteRow(4.0f), 2.0f, 0.0f, SpeedSegment::UNIT_BEATS));
  // Delete [0, beat 2): before speed segment -> shifts speed to beat 2.
  del_td.DeleteRows(0, BeatToNoteRow(2.0f));
  EXPECT_FLOAT_EQ(del_td.GetSpeedPercentAtRow(0), 1.0f);
  EXPECT_FLOAT_EQ(del_td.GetSpeedPercentAtRow(BeatToNoteRow(2.0f)), 2.0f);
  // Delete [beat 4, beat 6): after speed segment -> speed stays at beat 2.
  del_td.DeleteRows(BeatToNoteRow(4.0f), BeatToNoteRow(2.0f));
  EXPECT_FLOAT_EQ(del_td.GetSpeedPercentAtRow(BeatToNoteRow(2.0f)), 2.0f);
  // Delete [beat 1, beat 3): spans across speed at beat 2 -> speed moves to
  // beat 1 (end of deleted range carried back).
  del_td.DeleteRows(BeatToNoteRow(1.0f), BeatToNoteRow(2.0f));
  EXPECT_FLOAT_EQ(del_td.GetSpeedPercentAtRow(0), 1.0f);
  EXPECT_FLOAT_EQ(del_td.GetSpeedPercentAtRow(BeatToNoteRow(1.0f)), 2.0f);
}
