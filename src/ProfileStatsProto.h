#ifndef PROFILE_STATS_PROTO_H
#define PROFILE_STATS_PROTO_H

#include <string>
#include <string_view>

#include "GameConstantsAndTypes.h"

class Profile;

namespace ProfileStatsProto {

bool Serialize(const Profile& profile, std::string& out);
ProfileLoadResult Deserialize(
    Profile& profile, std::string_view data, bool ignore_editable = true);

}  // namespace ProfileStatsProto

#endif
