#pragma once

#include <string_view>

namespace nar {

constexpr int kVersionMajor = 0;
constexpr int kVersionMinor = 1;
constexpr int kVersionPatch = 0;

[[nodiscard]] std::string_view version_string() noexcept;

}  // namespace nar
