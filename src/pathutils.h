// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class QDir;

namespace util {

// Returns true when the file name looks like a supported container, including
// double-extension KGM names (song.kgm.mp3) and NCM/QMC extensions.
bool hasSupportedSuffix(const QString &fileName);

// Builds the output base name for a decrypted file: removes the container
// extension and appends "-dedrm".
//   song.kgm / song.kgm.mp3 / song.ncm / song.mflac -> song-dedrm
QString decryptedBaseName(const QString &fileName);

// Returns a non-existing path inside `dir` for the decoded audio.  When
// `overwrite` is false and the preferred name exists, "-2", "-3", ... are
// appended until a free name is found (song-dedrm-2.mp3, ...).
QString uniqueFilePath(const QDir &dir, const QString &baseName, const QString &extension,
                       bool overwrite);

} // namespace util
