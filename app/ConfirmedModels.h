#pragma once

#include <QString>

#include <set>

namespace ccp {

// The product ids of unverified models whose "this model has not been verified" question the user has answered yes
// to. Remembered across runs so it is asked once per model. Never holds anything but ids.
std::set<int> loadConfirmedModels(const QString &file); // missing or damaged file: nothing confirmed
bool saveConfirmedModels(const QString &file, const std::set<int> &pids);

} // namespace ccp
