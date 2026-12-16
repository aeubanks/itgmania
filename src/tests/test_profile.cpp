#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "CryptManager.h"
#include "HighScore.h"
#include "Profile.h"
#include "ProfileManager.h"
#include "RageFile.h"
#include "RageFileDriverDeflate.h"
#include "RageFileManager.h"
#include "RageUtil.h"
#include "SongUtil.h"
#include "StepsUtil.h"
#include "XmlFile.h"
#include "XmlFileUtil.h"

namespace {

const char* kTestDir = "/unit_test_profile/";

void RemoveTestDir() {
  FILEMAN->FlushDirCache(kTestDir);
  FILEMAN->DeleteRecursive(kTestDir);
}

StepsID MakeDanceSingleChallengeStepsID() {
  XNode node("Steps");
  node.AppendAttr("StepsType", "dance-single");
  node.AppendAttr("Difficulty", "Challenge");
  StepsID id;
  id.LoadFromNode(&node);
  return id;
}

void AddSongScore(
    Profile& profile, const std::string& song_dir, const StepsID& steps_id,
    unsigned int score) {
  SongID song_id;
  song_id.FromString(song_dir);
  HighScore hs;
  hs.SetName("TEST");
  hs.SetScore(score);
  int index = 0;
  HighScoreList& hsl =
      profile.song_high_scores_[song_id].steps_high_scores_[steps_id].hsl_;
  hsl.AddHighScore(hs, index, false);
  hsl.IncrementPlayCount(DateTime::GetNowDateTime());
}

void WriteStatsFile(
    const std::string& path, const Profile& profile, bool compressed) {
  std::unique_ptr<XNode> xml(profile.SaveStatsXmlCreateNode());
  RageFile f;
  ASSERT_TRUE(f.Open(path, RageFile::WRITE));
  if (compressed) {
    RageFileObjGzip gzip(&f);
    gzip.Start();
    ASSERT_TRUE(XmlFileUtil::SaveToFile(xml.get(), gzip, "", false));
    ASSERT_NE(gzip.Finish(), -1);
  } else {
    ASSERT_TRUE(XmlFileUtil::SaveToFile(xml.get(), f, "", false));
  }
  f.Close();
  FILEMAN->FlushDirCache(kTestDir);
}

class ProfileStatsPrefixTest : public ::testing::Test {
 protected:
  void SetUp() override {
    RemoveTestDir();
    CRYPTMAN = new CryptManager;
    PROFILEMAN = new ProfileManager;
  }

  void TearDown() override {
    RageUtil::SafeDelete(PROFILEMAN);
    RageUtil::SafeDelete(CRYPTMAN);
    RemoveTestDir();
  }
};

}  // namespace

TEST_F(
    ProfileStatsPrefixTest,
    MissingStatsFileClearsScoresPreservesMetadataWithoutSaving) {
  Profile profile;
  profile.display_name_ = "Alice";
  profile.guid_ = "0123456789abcdef";
  profile.type_ = ProfileType_Test;
  profile.character_id_ = "default";
  profile.total_sessions_ = 12;
  profile.num_total_songs_played_ = 5;
  AddSongScore(
      profile, "Songs/Pack/OldSong", MakeDanceSingleChallengeStepsID(), 900000);

  PROFILEMAN->SetStatsPrefix("Pump_");
  EXPECT_TRUE(profile.HandleStatsPrefixChange(kTestDir, false));

  EXPECT_TRUE(profile.song_high_scores_.empty());
  EXPECT_EQ(profile.num_total_songs_played_, 0);
  EXPECT_EQ(profile.display_name_, "Alice");
  EXPECT_EQ(profile.guid_, "0123456789abcdef");
  EXPECT_EQ(profile.type_, ProfileType_Test);
  EXPECT_EQ(profile.character_id_, "default");
  EXPECT_EQ(profile.total_sessions_, 12);

  FILEMAN->FlushDirCache(kTestDir);
  EXPECT_FALSE(
      FILEMAN->DoesFileExist(std::string(kTestDir) + "Pump_Stats.xml"));
  EXPECT_FALSE(
      FILEMAN->DoesFileExist(std::string(kTestDir) + "Pump_Stats.xml.gz"));
  EXPECT_FALSE(FILEMAN->DoesFileExist(std::string(kTestDir) + "Editable.ini"));
  EXPECT_FALSE(FILEMAN->DoesFileExist(std::string(kTestDir) + "Type.ini"));
}

TEST_F(
    ProfileStatsPrefixTest,
    ExistingXmlAndGzipStatsLoadScoresAndPreserveMetadata) {
  const StepsID steps_id = MakeDanceSingleChallengeStepsID();

  Profile xml_source;
  AddSongScore(xml_source, "Songs/Pack/XmlSong", steps_id, 987654);
  WriteStatsFile(std::string(kTestDir) + "Xml_Stats.xml", xml_source, false);

  Profile gz_source;
  AddSongScore(gz_source, "Songs/Pack/GzSong", steps_id, 876543);
  WriteStatsFile(std::string(kTestDir) + "Gz_Stats.xml.gz", gz_source, true);

  Profile profile;
  profile.display_name_ = "Bob";
  profile.guid_ = "fedcba9876543210";
  profile.type_ = ProfileType_Guest;
  profile.total_sessions_ = 7;

  SongID xml_song_id;
  xml_song_id.FromString("Songs/Pack/XmlSong");
  SongID gz_song_id;
  gz_song_id.FromString("Songs/Pack/GzSong");

  PROFILEMAN->SetStatsPrefix("Xml_");
  ASSERT_TRUE(profile.HandleStatsPrefixChange(kTestDir, false));
  ASSERT_EQ(profile.song_high_scores_.count(xml_song_id), 1u);
  EXPECT_EQ(profile.song_high_scores_.count(gz_song_id), 0u);
  EXPECT_EQ(
      profile.song_high_scores_[xml_song_id]
          .steps_high_scores_[steps_id]
          .hsl_.GetTopScore()
          .GetScore(),
      987654u);
  EXPECT_EQ(profile.display_name_, "Bob");
  EXPECT_EQ(profile.guid_, "fedcba9876543210");
  EXPECT_EQ(profile.type_, ProfileType_Guest);
  EXPECT_EQ(profile.total_sessions_, 7);

  PROFILEMAN->SetStatsPrefix("Gz_");
  ASSERT_TRUE(profile.HandleStatsPrefixChange(kTestDir, false));
  ASSERT_EQ(profile.song_high_scores_.count(gz_song_id), 1u);
  EXPECT_EQ(profile.song_high_scores_.count(xml_song_id), 0u);
  EXPECT_EQ(
      profile.song_high_scores_[gz_song_id]
          .steps_high_scores_[steps_id]
          .hsl_.GetTopScore()
          .GetScore(),
      876543u);
  EXPECT_EQ(profile.display_name_, "Bob");
  EXPECT_EQ(profile.guid_, "fedcba9876543210");
  EXPECT_EQ(profile.type_, ProfileType_Guest);
  EXPECT_EQ(profile.total_sessions_, 7);
}

TEST_F(ProfileStatsPrefixTest, MalformedExistingStatsFileReturnsFalse) {
  {
    RageFile f;
    ASSERT_TRUE(
        f.Open(std::string(kTestDir) + "Bad_Stats.xml", RageFile::WRITE));
    ASSERT_GT(f.Write("<NotStats></NotStats>"), 0);
    f.Close();
  }
  FILEMAN->FlushDirCache(kTestDir);

  Profile profile;
  profile.display_name_ = "Carol";
  profile.guid_ = "1122334455667788";
  profile.type_ = ProfileType_Normal;

  PROFILEMAN->SetStatsPrefix("Bad_");
  EXPECT_FALSE(profile.HandleStatsPrefixChange(kTestDir, false));
  EXPECT_EQ(profile.display_name_, "Carol");
  EXPECT_EQ(profile.guid_, "1122334455667788");
  EXPECT_EQ(profile.type_, ProfileType_Normal);
}
