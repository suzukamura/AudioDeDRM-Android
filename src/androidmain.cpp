// SPDX-License-Identifier: GPL-3.0-or-later
#include "androidwindow.h"
#include "appicon.h"

#include <QApplication>
#include <QCoreApplication>

#ifndef AUDIODEDRM_VERSION
#define AUDIODEDRM_VERSION "0.1.0"
#endif

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName(QStringLiteral("AudioDeDRM"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("audiodedrm.local"));
    QCoreApplication::setApplicationName(QStringLiteral("AudioDeDRM"));
    QCoreApplication::setApplicationVersion(QStringLiteral(AUDIODEDRM_VERSION));

    QApplication app(argc, argv);
    // Software name stays AudioDeDRM; only the window title is generic.
    QApplication::setApplicationDisplayName(QString());
    app.setWindowIcon(makeAppIcon());

    AndroidWindow window;
    window.show();
    return app.exec();
}
