#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "CryptManager.h"
#include "GameConstantsAndTypes.h"
#include "PrefsManager.h"
#include "Profile.h"
#include "ProfileManager.h"
#include "RageFileManager.h"

namespace {

const char* kLocalProfilesDir = "/Save/LocalProfiles/";

void CleanLocalProfilesDir() {
  FILEMAN->FlushDirCache(kLocalProfilesDir);
  FILEMAN->DeleteRecursive(kLocalProfilesDir);
}

class ProfileManagerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    saved_sort_order_ = PREFSMAN->profile_sort_order_.Get();
    saved_ascending_ = PREFSMAN->profile_sort_order_ascending_.Get();
    PREFSMAN->profile_sort_order_.Set(ProfileSortOrder_Priority);
    PREFSMAN->profile_sort_order_ascending_.Set(true);
    pm_.UnloadAllLocalProfiles();
    CleanLocalProfilesDir();
  }

  void TearDown() override {
    pm_.UnloadAllLocalProfiles();
    PREFSMAN->profile_sort_order_.Set(saved_sort_order_);
    PREFSMAN->profile_sort_order_ascending_.Set(saved_ascending_);
    CleanLocalProfilesDir();
  }

  Profile* AddProfile(
      const std::string& id, ProfileType type = ProfileType_Normal,
      const std::string& name = "") {
    auto profile = std::make_unique<Profile>();
    profile->type_ = type;
    profile->display_name_ = name.empty() ? id : name;
    Profile* raw = profile.get();
    pm_.AddLocalProfileByID(std::move(profile), id);
    return raw;
  }

  std::vector<std::string> GetIDs() const {
    std::vector<std::string> ids;
    pm_.GetLocalProfileIDs(ids);
    return ids;
  }

  CryptManager crypt_man_;
  ProfileManager pm_;
  ProfileSortOrder saved_sort_order_ = ProfileSortOrder_Priority;
  bool saved_ascending_ = true;
};

}  // namespace

TEST_F(ProfileManagerTest, MoveProfileTopBottomNormalOnly) {
  AddProfile("n0");
  AddProfile("n1");
  AddProfile("n2");

  pm_.MoveProfileTopBottom(2, true);
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"n2", "n0", "n1"}));

  // Already at top: no-op.
  pm_.MoveProfileTopBottom(0, true);
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"n2", "n0", "n1"}));

  // Move middle and top to bottom.
  pm_.MoveProfileTopBottom(1, false);
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"n2", "n1", "n0"}));

  pm_.MoveProfileTopBottom(0, false);
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"n1", "n0", "n2"}));

  // Already at bottom: no-op.
  pm_.MoveProfileTopBottom(2, false);
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"n1", "n0", "n2"}));
}

TEST_F(
    ProfileManagerTest, MoveProfileTopBottomPreservesGuestAndTestPartitions) {
  AddProfile("g0", ProfileType_Guest);
  AddProfile("g1", ProfileType_Guest);
  AddProfile("n0", ProfileType_Normal);
  AddProfile("n1", ProfileType_Normal);
  AddProfile("n2", ProfileType_Normal);
  AddProfile("t0", ProfileType_Test);
  AddProfile("t1", ProfileType_Test);

  const std::vector<std::string> initial = {"g0", "g1", "n0", "n1",
                                            "n2", "t0", "t1"};
  ASSERT_EQ(GetIDs(), initial);

  pm_.MoveProfileTopBottom(4, true);
  const std::vector<std::string> n2_at_top = {"g0", "g1", "n2", "n0",
                                              "n1", "t0", "t1"};
  EXPECT_EQ(GetIDs(), n2_at_top);

  // Already at top of Normal partition: no-op.
  pm_.MoveProfileTopBottom(2, true);
  EXPECT_EQ(GetIDs(), n2_at_top);

  pm_.MoveProfileTopBottom(2, false);
  EXPECT_EQ(GetIDs(), initial);

  // Already at bottom of Normal partition: no-op.
  pm_.MoveProfileTopBottom(4, false);
  EXPECT_EQ(GetIDs(), initial);

  // Guest and Test profiles are left untouched.
  for (int idx : {0, 1, 5, 6}) {
    pm_.MoveProfileTopBottom(idx, true);
    EXPECT_EQ(GetIDs(), initial);
    pm_.MoveProfileTopBottom(idx, false);
    EXPECT_EQ(GetIDs(), initial);
  }
}

TEST_F(ProfileManagerTest, MoveProfileTopBottomBoundaryCases) {
  // Empty list.
  for (int idx : {-1, 0, 1}) {
    pm_.MoveProfileTopBottom(idx, true);
    pm_.MoveProfileTopBottom(idx, false);
    EXPECT_TRUE(GetIDs().empty());
  }

  // Single Normal profile and out-of-bounds indices.
  AddProfile("n0");
  for (int idx : {-1, 0, 1}) {
    pm_.MoveProfileTopBottom(idx, true);
    pm_.MoveProfileTopBottom(idx, false);
    EXPECT_EQ(GetIDs(), (std::vector<std::string>{"n0"}));
  }

  // Guest and Test only (no Normal profiles).
  pm_.UnloadAllLocalProfiles();
  AddProfile("g0", ProfileType_Guest);
  AddProfile("t0", ProfileType_Test);
  for (int idx : {0, 1}) {
    pm_.MoveProfileTopBottom(idx, true);
    pm_.MoveProfileTopBottom(idx, false);
    EXPECT_EQ(GetIDs(), (std::vector<std::string>{"g0", "t0"}));
  }
}

TEST_F(ProfileManagerTest, LocalProfilePointersRemainStableAcrossMutations) {
  std::vector<std::pair<std::string, Profile*>> tracked = {
      {"g0", AddProfile("g0", ProfileType_Guest, "Guest")},
      {"n0", AddProfile("n0", ProfileType_Normal, "Charlie")},
      {"n1", AddProfile("n1", ProfileType_Normal, "Alice")},
      {"n2", AddProfile("n2", ProfileType_Normal, "Bob")},
      {"t0", AddProfile("t0", ProfileType_Test, "Test")},
  };

  auto expect_stable = [&]() {
    for (const auto& [id, ptr] : tracked) {
      EXPECT_EQ(pm_.GetLocalProfile(id), ptr);
    }
  };
  expect_stable();

  pm_.MoveProfileTopBottom(3, true);
  pm_.MoveProfileTopBottom(1, false);
  expect_stable();

  pm_.MoveProfileSorted(1, true);
  expect_stable();

  pm_.MoveProfilePriority(2, true);
  expect_stable();
  EXPECT_EQ(pm_.GetLocalProfileFromIndex(1)->list_priority_, 0);
  EXPECT_EQ(pm_.GetLocalProfileFromIndex(2)->list_priority_, 1);

  pm_.ChangeProfileType(1, ProfileType_Test);
  expect_stable();

  // Trigger multiple vector reallocations via additional insertions.
  for (int i = 0; i < 12; ++i) {
    const std::string id = "extra_" + std::to_string(i);
    tracked.emplace_back(id, AddProfile(id, ProfileType_Normal, id));
  }
  expect_stable();
}

TEST_F(ProfileManagerTest, AddLocalProfileByIDRecentSortOrder) {
  PREFSMAN->profile_sort_order_.Set(ProfileSortOrder_Recent);

  // Ascending (most recent first) without Guest/Test profiles.
  PREFSMAN->profile_sort_order_ascending_.Set(true);
  AddProfile("n0");
  AddProfile("n1");
  AddProfile("n2");
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"n2", "n1", "n0"}));

  // Ascending with Guest and Test profiles.
  pm_.UnloadAllLocalProfiles();
  AddProfile("g0", ProfileType_Guest);
  AddProfile("t0", ProfileType_Test);
  AddProfile("n0");
  AddProfile("n1");
  AddProfile("n2");
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"g0", "n2", "n1", "n0", "t0"}));

  // Descending (most recent last) without Guest/Test profiles.
  pm_.UnloadAllLocalProfiles();
  PREFSMAN->profile_sort_order_ascending_.Set(false);
  AddProfile("n0");
  AddProfile("n1");
  AddProfile("n2");
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"n0", "n1", "n2"}));

  // Descending with Guest and Test profiles.
  pm_.UnloadAllLocalProfiles();
  AddProfile("g0", ProfileType_Guest);
  AddProfile("t0", ProfileType_Test);
  AddProfile("n0");
  AddProfile("n1");
  AddProfile("n2");
  EXPECT_EQ(GetIDs(), (std::vector<std::string>{"g0", "n0", "n1", "n2", "t0"}));
}
