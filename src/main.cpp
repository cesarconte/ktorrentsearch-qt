/*
 * SPDX-FileCopyrightText: 2026 Cesar <yugurta@gmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "mainwindow.h"
#include "torrentsearchbackend.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>
#include <QTimer>
#include <QUrl>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ktorrentsearch-qt"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    app.setApplicationDisplayName(QStringLiteral("KTorrentSearch"));
    app.setOrganizationName(QStringLiteral("Cesar"));
    app.setOrganizationDomain(QStringLiteral("cesar.org"));
    app.setDesktopFileName(QStringLiteral("org.cesar.ktorrentsearch-qt"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("org.cesar.ktorrentsearch-qt"),
                                       QIcon::fromTheme(QStringLiteral("ktorrent"))));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Buscador nativo de Torrents (QtWidgets) con integración directa en Transmission Qt"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption screenshotOpt(QStringLiteral("screenshot"),
                                     QStringLiteral("Capture window screenshot and exit"),
                                     QStringLiteral("path"));
    parser.addOption(screenshotOpt);
    parser.addPositionalArgument(QStringLiteral("query"), QStringLiteral("Término de búsqueda inicial opcional"));
    parser.process(app);

    TorrentSearchBackend backend;

    MainWindow window(&backend);
    window.show();

    if (parser.isSet(screenshotOpt)) {
        const QString outPath = parser.value(screenshotOpt);
        QTimer::singleShot(500, &window, [&window, outPath, &app]() {
            const QPixmap pm = window.grab();
            pm.save(outPath);
            app.quit();
        });
    }

    const QStringList posArgs = parser.positionalArguments();
    if (!posArgs.isEmpty()) {
        const QString initialQuery = posArgs.join(QLatin1Char(' ')).trimmed();
        if (!initialQuery.isEmpty()) {
            QTimer::singleShot(200, &backend, [&backend, initialQuery]() {
                backend.search(initialQuery);
            });
        }
    }

    return app.exec();
}
