// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/masktable.h"

#include <QObject>
#include <QStringList>

#include <atomic>
#include <memory>

class DecryptWorker : public QObject
{
    Q_OBJECT
public:
    explicit DecryptWorker(std::shared_ptr<const kgm::MaskTable> mask, QObject *parent = nullptr);

    // Safe to call from the GUI thread while run() is executing.
    void requestCancel() noexcept { m_cancel.store(true, std::memory_order_relaxed); }

public slots:
    void run(const QStringList &files, const QString &outputDir, bool outputToSourceDir,
             bool overwrite, const QString &qishuiKey);

signals:
    void fileStarted(int index, const QString &fileName);
    void fileProgress(int index, int percent);
    void fileFinished(int index, bool ok, const QString &message, const QString &outputPath);
    void finished(int successCount, int failureCount, qint64 elapsedMs);

private:
    std::shared_ptr<const kgm::MaskTable> m_mask;
    std::atomic_bool m_cancel{false};
};
