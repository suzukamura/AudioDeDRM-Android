// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QIcon>

// Draws the application icon at runtime so the build has no binary image
// dependency.  Rendered at 256x256 and downscaled by Qt as needed.
QIcon makeAppIcon();
