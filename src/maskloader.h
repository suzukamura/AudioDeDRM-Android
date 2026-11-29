// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/masktable.h"

#include <memory>
#include <string>

// Loads the mask table compiled into the executable as a Qt resource.
std::shared_ptr<const kgm::MaskTable> loadEmbeddedMask(std::string *error = nullptr);
