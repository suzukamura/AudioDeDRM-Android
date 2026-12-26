// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/masktable.h"

#include <QMainWindow>
#include <QStringList>

#include <memory>

class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QThread;
class DecryptWorker;

class AndroidWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit AndroidWindow(QWidget *parent = nullptr);
    ~AndroidWindow() override;

private slots:
    void addFile();
    void clearFiles();
    void startDecrypt();
    void shareOutput();
    void onFileFinished(int index, bool ok, const QString &message, const QString &outputPath);
    void onAllFinished(int successCount, int failureCount, qint64 elapsedMs);

private:
    QString copyToCache(const QString &source);
    void setBusy(bool busy);
    void updateUi();

    std::shared_ptr<const kgm::MaskTable> m_mask;
    QStringList m_files;
    QString m_lastOutput;
    QListWidget *m_list = nullptr;
    QLineEdit *m_qishuiKey = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_addButton = nullptr;
    QPushButton *m_clearButton = nullptr;
    QPushButton *m_startButton = nullptr;
    QPushButton *m_shareButton = nullptr;
    QThread *m_thread = nullptr;
    DecryptWorker *m_worker = nullptr;
    bool m_busy = false;
    bool m_publicSaveFailed = false;
    int m_inputSequence = 0;
};
