#pragma once

#include "heater_lib/platform.h"

namespace heater_lib {
using Result = int;

constexpr Result kSuccess = 0;
constexpr Result kDeviceNotFound = -1;
constexpr Result kDeviceInitFailed = -2;
constexpr Result kFailSetPin = -3;
constexpr Result kReadError = -4;
constexpr Result kWriteError = -5;
constexpr Result kTimeout = -9;
constexpr Result kInvalidCrc = -10;
constexpr Result kInvalidData = -11;
constexpr Result kNotSupported = -12;
constexpr Result kInvalidParameters = -13;
constexpr Result kInvalidState = -14;
constexpr Result kNoData = -17;

}  // namespace heater_lib
