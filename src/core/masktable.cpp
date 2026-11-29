// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/masktable.h"

namespace kgm {

std::shared_ptr<const MaskTable> MaskTable::fromBytes(std::span<const std::uint8_t> bytes,
                                                      std::string *error)
{
    if (bytes.size() < kMinimumSize) {
        if (error)
            *error = "KGM 掩码表无效：数据过短";
        return nullptr;
    }

    std::vector<std::uint8_t> copy(bytes.begin(), bytes.end());
    return std::shared_ptr<const MaskTable>(new MaskTable(std::move(copy)));
}

} // namespace kgm
