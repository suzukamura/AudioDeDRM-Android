// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace dedrm {

// Containers that AudioDeDRM knows about.
enum class Container {
    Unknown,
    Kgm,
    Vpr,
    Ncm,
    Qmc,
    Qishui,
};

// Detects the container from magic bytes first, then from the file extension
// for formats that do not have a reliable magic (QMC).
Container detectContainer(std::span<const std::uint8_t> data,
                          std::string_view fileName = {}) noexcept;

const char *containerName(Container container) noexcept;

} // namespace dedrm
