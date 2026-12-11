/*
 * SPDX-FileCopyrightText: 2026 Cesar <yugurta@gmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "enginesettingsdialog.h"
#include "mainwindow.h"
#include "torrentmodel.h"
#include "torrentsearchbackend.h"

#include <QAction>
#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QMenu>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>

class TestTorrentSearch : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testParseNovaLineMagnet()
    {
        const QString line = QStringLiteral(
            "magnet:?xt=urn:btih:2C6B6858D61DA9543D4231A71DB4B1C9264B0685&dn=Ubuntu+22.04+LTS"
            "|Ubuntu%2022.04%20LTS%20%28x86_64%29|3654957056|34|11|https://thepiratebay.org"
            "|https://thepiratebay.org/description.php?id=59191690|1652877231");

        auto itemOpt = TorrentListModel::parseNovaLine(line, QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay"));
        QVERIFY(itemOpt.has_value());
        QCOMPARE(itemOpt->name, QStringLiteral("Ubuntu 22.04 LTS (x86_64)"));
        QCOMPARE(itemOpt->sizeBytes, 3654957056LL);
        QCOMPARE(itemOpt->formattedSize, QStringLiteral("3.40 GB"));
        QCOMPARE(itemOpt->seeds, 34);
        QCOMPARE(itemOpt->leechers, 11);
        QCOMPARE(itemOpt->engineId, QStringLiteral("piratebay"));
        QCOMPARE(itemOpt->engineName, QStringLiteral("The Pirate Bay"));
        QVERIFY(itemOpt->isMagnet);
        QCOMPARE(itemOpt->dedupKey, QStringLiteral("btih:2c6b6858d61da9543d4231a71db4b1c9264b0685"));
    }

    void testParseNovaLineInvalid()
    {
        QVERIFY(!TorrentListModel::parseNovaLine(QString()).has_value());
        QVERIFY(!TorrentListModel::parseNovaLine(QStringLiteral("invalid line without pipes")).has_value());
        QVERIFY(!TorrentListModel::parseNovaLine(QStringLiteral("only|three|fields")).has_value());
    }

    void testDeduplicationAndMerge()
    {
        TorrentListModel model;

        auto item1 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:AABBCCDDEEFF00112233445566778899AABBCCDD|CachyOS%20ISO|2147483648|25|5|https://thepiratebay.org||1700000000"),
            QStringLiteral("piratebay"),
            QStringLiteral("The Pirate Bay"));
        auto item2 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:aabbccddeeff00112233445566778899aabbccdd|CachyOS%20ISO|2147483648|80|12|https://torrents-csv.com|https://torrents-csv.com/1|1700000000"),
            QStringLiteral("torrentscsv"),
            QStringLiteral("torrents-csv"));

        QVERIFY(item1.has_value());
        QVERIFY(item2.has_value());

        QVERIFY(model.addOrMergeItem(*item1));
        QCOMPARE(model.rowCount(), 1);

        // Second item has identical btih hash -> should merge rather than duplicate
        QVERIFY(!model.addOrMergeItem(*item2));
        QCOMPARE(model.rowCount(), 1);

        const TorrentItem *merged = model.itemAt(0);
        QVERIFY(merged != nullptr);
        QCOMPARE(merged->seeds, 80);
        QCOMPARE(merged->leechers, 12);
        QVERIFY(merged->engineName.contains(QStringLiteral("The Pirate Bay")));
        QVERIFY(merged->engineName.contains(QStringLiteral("torrents-csv")));
        QCOMPARE(merged->descLink, QStringLiteral("https://torrents-csv.com/1"));
    }

    void testFilterAndSortProxy()
    {
        TorrentListModel source;
        TorrentFilterProxyModel proxy;
        proxy.setSourceModel(&source);

        auto t1 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:1111111111111111111111111111111111111111|Ubuntu%2024.04%20Desktop|4000000000|10|2|https://e1.org||1700000100"),
            QStringLiteral("piratebay"),
            QStringLiteral("The Pirate Bay"));
        auto t2 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:2222222222222222222222222222222222222222|CachyOS%20Desktop%20KDE|3000000000|150|20|https://e2.org||1700000500"),
            QStringLiteral("yts"),
            QStringLiteral("YTS"));
        auto t3 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:3333333333333333333333333333333333333333|Dead%20Torrent%20ISO|1000000000|0|0|https://e1.org||1600000000"),
            QStringLiteral("piratebay"),
            QStringLiteral("The Pirate Bay"));

        source.addOrMergeItem(*t1);
        source.addOrMergeItem(*t2);
        source.addOrMergeItem(*t3);

        QCOMPARE(proxy.rowCount(), 3);

        // Default sort is seeds descending -> t2 (150), t1 (10), t3 (0)
        QCOMPARE(proxy.getRow(0).value(QStringLiteral("seeds")).toInt(), 150);
        QCOMPARE(proxy.getRow(1).value(QStringLiteral("seeds")).toInt(), 10);
        QCOMPARE(proxy.getRow(2).value(QStringLiteral("seeds")).toInt(), 0);

        // Filter minSeeds >= 1
        proxy.setMinSeeds(1);
        QCOMPARE(proxy.rowCount(), 2);

        // Filter by multi-word text "cachyos kde"
        proxy.setFilterText(QStringLiteral("cachyos kde"));
        QCOMPARE(proxy.rowCount(), 1);
        QCOMPARE(proxy.getRow(0).value(QStringLiteral("name")).toString(), QStringLiteral("CachyOS Desktop KDE"));

        // Reset text filter and sort by size descending
        proxy.setFilterText(QString());
        proxy.setSortField(QStringLiteral("size"));
        proxy.setSortDescending(true);
        QCOMPARE(proxy.getRow(0).value(QStringLiteral("name")).toString(), QStringLiteral("Ubuntu 24.04 Desktop"));
    }

    void testParseCapabilitiesXml()
    {
        const QString xml = QStringLiteral(
            "<capabilities>\n"
            "  <piratebay>\n"
            "    <name>The Pirate Bay</name>\n"
            "    <url>https://thepiratebay.org</url>\n"
            "    <categories>games movies music software</categories>\n"
            "  </piratebay>\n"
            "  <torrentscsv>\n"
            "    <name>torrents-csv</name>\n"
            "    <url>https://torrents-csv.com</url>\n"
            "    <categories />\n"
            "  </torrentscsv>\n"
            "</capabilities>");

        const QVector<SearchEngineInfo> engines = TorrentSearchBackend::parseCapabilitiesXml(xml);
        QCOMPARE(engines.size(), 2);
        QCOMPARE(engines[0].id, QStringLiteral("piratebay"));
        QCOMPARE(engines[0].name, QStringLiteral("The Pirate Bay"));
        QCOMPARE(engines[0].categories.size(), 4);
        QCOMPARE(engines[1].id, QStringLiteral("torrentscsv"));
        QVERIFY(engines[1].categories.isEmpty());
    }

    void testPluginVersionParsing()
    {
        QCOMPARE(TorrentSearchBackend::versionFromHeader(QByteArrayLiteral("# VERSION: 4.15\n# AUTHORS: x\n")), QStringLiteral("4.15"));
        QCOMPARE(TorrentSearchBackend::versionFromHeader(QByteArrayLiteral("#VERSION:1.3.2\r\nimport re")), QStringLiteral("1.3.2"));
        QVERIFY(TorrentSearchBackend::versionFromHeader(QByteArrayLiteral("<html>404</html>\n")).isEmpty());
        QVERIFY(TorrentSearchBackend::versionFromHeader(QByteArray()).isEmpty());
    }

    void testVersionComparison()
    {
        const auto cmp = [](const char16_t *x, const char16_t *y) {
            return TorrentSearchBackend::compareVersions(QString(x), QString(y));
        };
        QVERIFY(cmp(u"1.10", u"1.9") > 0); // numeric, not lexicographic
        QVERIFY(cmp(u"1.3", u"1.4") < 0);
        QCOMPARE(cmp(u"2.0", u"2"), 0);
        QVERIFY(TorrentSearchBackend::compareVersions(QStringLiteral("1.0"), QString()) > 0);
    }

    void testUpstreamPluginUrl()
    {
        QVERIFY(TorrentSearchBackend::upstreamPluginUrl(QStringLiteral("piratebay")).toString()
                    .contains(QStringLiteral("qbittorrent/search-plugins/master/nova3/engines/piratebay.py")));
        QVERIFY(TorrentSearchBackend::upstreamPluginUrl(QStringLiteral("therarbg")).toString()
                    .contains(QStringLiteral("BurningMop")));
    }

    void testBackendStandaloneRuntime()
    {
        TorrentSearchBackend backend;
        QVERIFY(!backend.novaRuntimePath().isEmpty());

        // El runtime del usuario puede tener motores eliminados a
        // propósito; el conteo de motores por defecto se verifica
        // sobre una copia temporal prístina.
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString tempNovaDir = tempDir.path() + QStringLiteral("/nova3");
        const QString settingsPath = tempDir.path() + QStringLiteral("/settings.ini");
        QSettings tempSettings(settingsPath, QSettings::IniFormat);

        TorrentEngineManager manager;
        manager.ensureNovaRuntime(tempNovaDir);
        manager.loadEnginesCapabilities(tempNovaDir, tempSettings);
        QVERIFY(manager.enginesList().size() >= 10);
    }

    void testRemoveAndRestoreEngine()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString tempNovaDir = tempDir.path() + QStringLiteral("/nova3");
        const QString settingsPath = tempDir.path() + QStringLiteral("/settings.ini");
        QSettings tempSettings(settingsPath, QSettings::IniFormat);

        TorrentEngineManager manager;
        manager.ensureNovaRuntime(tempNovaDir);
        const QString piratebayPy = tempNovaDir + QStringLiteral("/engines/piratebay.py");
        QVERIFY(QFile::exists(piratebayPy));

        manager.loadEnginesCapabilities(tempNovaDir, tempSettings);
        QVERIFY(manager.removeEngine(QStringLiteral("piratebay"), tempNovaDir, tempSettings));
        QVERIFY(!QFile::exists(piratebayPy));
        QVERIFY(manager.hasRemovedEngines(tempSettings));
        const QStringList removed = tempSettings.value(QStringLiteral("removedEngines")).toStringList();
        QVERIFY(removed.contains(QStringLiteral("piratebay")));

        manager.ensureNovaRuntime(tempNovaDir, removed);
        QVERIFY(!QFile::exists(piratebayPy));

        manager.restoreDefaultEngines(tempNovaDir, tempSettings);
        QVERIFY(QFile::exists(piratebayPy));
        QVERIFY(!manager.hasRemovedEngines(tempSettings));
        QVERIFY(tempSettings.value(QStringLiteral("removedEngines")).toStringList().isEmpty());
    }

    void testEngineSettingsStagingAndCommit()
    {
        TorrentSearchBackend backend;
        auto backendEnabled = [&backend](const QString &id, bool *found = nullptr) {
            for (const QVariant &v : backend.engines()) {
                const QVariantMap m = v.toMap();
                if (m.value(QStringLiteral("id")).toString() == id) {
                    if (found) {
                        *found = true;
                    }
                    return m.value(QStringLiteral("enabled")).toBool();
                }
            }
            if (found) {
                *found = false;
            }
            return false;
        };

        // Motor cualquiera presente en el runtime del usuario (puede
        // haber eliminado algunos desde el propio diálogo).
        QString id;
        for (const QVariant &v : backend.engines()) {
            const QString candidate = v.toMap().value(QStringLiteral("id")).toString();
            if (candidate != QStringLiteral("jackett") && !candidate.isEmpty()) {
                id = candidate;
                break;
            }
        }
        QVERIFY(!id.isEmpty());
        bool found = false;
        const bool orig = backendEnabled(id, &found);
        QVERIFY(found);

        // Preparar un cambio y descartarlo (equivale a Cancelar):
        // el backend no debe enterarse.
        {
            EngineSettingsDialog dlg(&backend);
            QVERIFY(dlg.hasEngine(id));
            QVERIFY(dlg.stagedEngineEnabled(id) == orig);
            QVERIFY(dlg.setEngineStagedEnabled(id, !orig));
            QVERIFY(dlg.hasPendingChanges());
            QCOMPARE(backendEnabled(id), orig);
        }
        QCOMPARE(backendEnabled(id), orig);

        // Preparar el mismo cambio y aplicarlo (Aplicar/Aceptar):
        {
            EngineSettingsDialog dlg(&backend);
            QVERIFY(dlg.setEngineStagedEnabled(id, !orig));
            dlg.commitChanges();
            QVERIFY(!dlg.hasPendingChanges());
            QVERIFY(dlg.stagedEngineEnabled(id) == !orig);
        }
        QCOMPARE(backendEnabled(id), !orig);

        // Restaurar el estado previo del usuario.
        backend.setEngineEnabled(id, orig);
        QCOMPARE(backendEnabled(id), orig);
    }

    void testEngineSettingsStagedRemoval()
    {
        TorrentSearchBackend backend;
        QString id;
        for (const QVariant &v : backend.engines()) {
            const QString candidate = v.toMap().value(QStringLiteral("id")).toString();
            if (candidate != QStringLiteral("jackett") && !candidate.isEmpty()) {
                id = candidate;
                break;
            }
        }
        QVERIFY(!id.isEmpty());

        auto backendHasEngine = [&backend](const QString &engineId) {
            for (const QVariant &v : backend.engines()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == engineId) {
                    return true;
                }
            }
            return false;
        };

        const bool hadRemovedEngines = backend.hasRemovedEngines();
        QVERIFY(backendHasEngine(id));
        {
            EngineSettingsDialog dlg(&backend);
            QVERIFY(dlg.stageRemoveEngine(id));
            QVERIFY(!dlg.hasEngine(id));
            QVERIFY(dlg.hasPendingChanges());
            // Sin aplicar, el motor sigue existiendo en el backend.
            QVERIFY(backendHasEngine(id));
        }
        // Al descartar el diálogo (Cancelar) no se ha borrado nada.
        QVERIFY(backendHasEngine(id));
        QCOMPARE(backend.hasRemovedEngines(), hadRemovedEngines);
    }

    void testSidebarToggle()
    {
        TorrentSearchBackend backend;
        MainWindow window(&backend);

        QWidget *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
        QVERIFY(sidebar != nullptr);

        window.setSidebarVisible(false);
        QVERIFY(!window.isSidebarVisible());
        QVERIFY(sidebar->isHidden());

        window.setSidebarVisible(true);
        QVERIFY(window.isSidebarVisible());
        QVERIFY(!sidebar->isHidden());

        // La misma acción de toolbar/menú mantiene su estado sincronizado.
        QAction *toggle = window.findChild<QAction *>(QStringLiteral("sidebarAction"));
        QVERIFY(toggle != nullptr);
        QCOMPARE(toggle->isChecked(), window.isSidebarVisible());
    }

    void testMatchesSearchQuery()
    {
        using M = TorrentListModel;

        // Ejemplo: «Blade Runner 2049 s01» encuentra la película (sin
        // ningún s01 en el título) pero no resultados parciales.
        QVERIFY(M::matchesSearchQuery(QStringLiteral("Blade Runner 2049 s01"),
                                      QStringLiteral("Blade Runner 2049 2017 1080p BluRay")));
        QVERIFY(M::matchesSearchQuery(QStringLiteral("Blade Runner 2049 s01"),
                                      QStringLiteral("Blade.Runner.2049.2017.2160p.WEB-DL")));
        QVERIFY(!M::matchesSearchQuery(QStringLiteral("Blade Runner 2049 s01"),
                                       QStringLiteral("Blade Runner (1982) 1080p")));
        QVERIFY(!M::matchesSearchQuery(QStringLiteral("Blade Runner 2049 s01"),
                                       QStringLiteral("Runner Runner 2013")));
        QVERIFY(!M::matchesSearchQuery(QStringLiteral("Blade Runner 2049 s01"),
                                       QStringLiteral("Blade S01E01 720p")));

        // Temporada/episodio: si el título lo especifica, debe coincidir.
        QVERIFY(M::matchesSearchQuery(QStringLiteral("the last of us s01e02"),
                                      QStringLiteral("The Last of Us S01E02 2160p WEB")));
        QVERIFY(M::matchesSearchQuery(QStringLiteral("the last of us s01e02"),
                                      QStringLiteral("The Last of Us S1E2")));
        QVERIFY(!M::matchesSearchQuery(QStringLiteral("the last of us s01e02"),
                                       QStringLiteral("The Last of Us S02E02")));
        QVERIFY(!M::matchesSearchQuery(QStringLiteral("the last of us s01e02"),
                                       QStringLiteral("The Last of Us S01E03")));
        QVERIFY(M::matchesSearchQuery(QStringLiteral("the last of us s01e02"),
                                      QStringLiteral("The Last of Us Season 1")));
        QVERIFY(M::matchesSearchQuery(QStringLiteral("breaking bad 1x02"),
                                      QStringLiteral("Breaking.Bad.S01E02.HDTV")));

        // Acentos, separadores y títulos sin espacios.
        QVERIFY(M::matchesSearchQuery(QStringLiteral("Amélie"), QStringLiteral("Amelie 2001 1080p")));
        QVERIFY(M::matchesSearchQuery(QStringLiteral("blade-runner_2049"), QStringLiteral("Blade Runner 2049")));
        QVERIFY(M::matchesSearchQuery(QStringLiteral("spider man"), QStringLiteral("SpiderMan.2023.1080p")));

        // Sin búsqueda no se filtra; una palabra debe estar completa.
        QVERIFY(M::matchesSearchQuery(QString(), QStringLiteral("Cualquier cosa")));
        QVERIFY(M::matchesSearchQuery(QStringLiteral("ubuntu"), QStringLiteral("ubuntu-24.04-desktop-amd64.iso")));
        QVERIFY(!M::matchesSearchQuery(QStringLiteral("ubuntu"), QStringLiteral("Debian 12 netinst")));

        // Palabras núcleo que se envían a los motores.
        QCOMPARE(M::coreSearchTokens(QStringLiteral("Blade Runner 2049 s01")),
                 QStringList({QStringLiteral("blade"), QStringLiteral("runner"), QStringLiteral("2049")}));
        QCOMPARE(M::coreSearchTokens(QStringLiteral("the last of us s01e02")),
                 QStringList({QStringLiteral("the"), QStringLiteral("last"), QStringLiteral("of"), QStringLiteral("us")}));
        QCOMPARE(M::coreSearchTokens(QStringLiteral("Breaking Bad 1x02")),
                 QStringList({QStringLiteral("breaking"), QStringLiteral("bad")}));
        QCOMPARE(M::coreSearchTokens(QStringLiteral("Amélie season 1")),
                 QStringList({QStringLiteral("amelie")}));
    }

    void testFilterExactResultsToggle()
    {
        TorrentSearchBackend backend;
        const bool orig = backend.filterExactResults();

        backend.setFilterExactResults(!orig);
        QCOMPARE(backend.filterExactResults(), !orig);

        const QSettings settings(QStringLiteral("Cesar"), QStringLiteral("ktorrentsearch-qt"));
        QCOMPARE(settings.value(QStringLiteral("filterExactResults")).toBool(), !orig);

        backend.setFilterExactResults(orig);
        QCOMPARE(backend.filterExactResults(), orig);
    }

    void testResultsContextMenu()
    {
        TorrentSearchBackend backend;
        MainWindow window(&backend);

        auto *table = window.findChild<QTableWidget *>(QStringLiteral("resultsTable"));
        QVERIFY(table != nullptr);
        QVERIFY(table->contextMenuPolicy() == Qt::CustomContextMenu);
        QVERIFY(table->selectionMode() == QAbstractItemView::ExtendedSelection);

        const QString link1 = QStringLiteral(
            "magnet:?xt=urn:btih:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
        const QString link2 = QStringLiteral(
            "magnet:?xt=urn:btih:BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB");
        const auto addResult = [&backend](const QString &line) {
            auto item = TorrentListModel::parseNovaLine(line, QStringLiteral("piratebay"),
                                                        QStringLiteral("The Pirate Bay"));
            QVERIFY(item.has_value());
            backend.sourceModel()->addOrMergeItem(*item);
        };
        addResult(link1 + QStringLiteral("|Ubuntu%2024.04%20Desktop|4000000000|10|2|https://example.org"
                                         "|https://example.org/desc/1|1700000100"));
        addResult(link2 + QStringLiteral("|CachyOS%20Desktop|3000000000|150|20|https://example.org"
                                         "||1700000500"));
        QCOMPARE(table->rowCount(), 2);

        const auto rowForName = [&table](const QString &name) {
            for (int row = 0; row < table->rowCount(); ++row) {
                if (table->item(row, 0) && table->item(row, 0)->text() == name) {
                    return row;
                }
            }
            return -1;
        };
        const int ubuntuRow = rowForName(QStringLiteral("Ubuntu 24.04 Desktop"));
        const int cachyRow = rowForName(QStringLiteral("CachyOS Desktop"));
        QVERIFY(ubuntuRow >= 0);
        QVERIFY(cachyRow >= 0);

        const auto actionOf = [](QMenu *menu, const QString &objectName) {
            return menu->findChild<QAction *>(objectName);
        };

        // Una fila seleccionada, con página de descripción.
        table->clearSelection();
        table->selectRow(ubuntuRow);
        {
            QMenu *menu = window.createResultsContextMenu();
            QVERIFY(menu != nullptr);
            QAction *download = actionOf(menu, QStringLiteral("resultDownloadAction"));
            QAction *openDesc = actionOf(menu, QStringLiteral("resultOpenDescriptionAction"));
            QAction *copyName = actionOf(menu, QStringLiteral("resultCopyNameAction"));
            QAction *copyLink = actionOf(menu, QStringLiteral("resultCopyLinkAction"));
            QAction *copyDesc = actionOf(menu, QStringLiteral("resultCopyDescLinkAction"));
            QVERIFY(download != nullptr && download->isEnabled());
            QVERIFY(openDesc != nullptr && openDesc->isEnabled());
            QVERIFY(copyName != nullptr && copyName->isEnabled());
            QVERIFY(copyLink != nullptr && copyLink->isEnabled());
            QVERIFY(copyDesc != nullptr && copyDesc->isEnabled());

            // No se dispara «Descargar» (lanzaría Transmission Qt) ni
            // «Abrir página» (abriría el navegador) en la prueba: solo
            // las copias, que son seguras con la plataforma offscreen.
            copyName->trigger();
            QCOMPARE(QGuiApplication::clipboard()->text(),
                     QStringLiteral("Ubuntu 24.04 Desktop"));
            copyLink->trigger();
            QCOMPARE(QGuiApplication::clipboard()->text(), link1);
            copyDesc->trigger();
            QCOMPARE(QGuiApplication::clipboard()->text(),
                     QStringLiteral("https://example.org/desc/1"));
            delete menu;
        }

        // Una fila seleccionada sin página de descripción.
        table->clearSelection();
        table->selectRow(cachyRow);
        {
            QMenu *menu = window.createResultsContextMenu();
            QAction *download = actionOf(menu, QStringLiteral("resultDownloadAction"));
            QAction *openDesc = actionOf(menu, QStringLiteral("resultOpenDescriptionAction"));
            QAction *copyDesc = actionOf(menu, QStringLiteral("resultCopyDescLinkAction"));
            QVERIFY(download != nullptr && download->isEnabled());
            QVERIFY(openDesc != nullptr && !openDesc->isEnabled());
            QVERIFY(copyDesc != nullptr && !copyDesc->isEnabled());
            delete menu;
        }

        // Selección múltiple: copiar junta los valores con saltos de línea.
        table->clearSelection();
        table->selectRow(table->rowCount() > 0 ? 0 : -1);
        table->selectionModel()->select(
            table->model()->index(1, 0),
            QItemSelectionModel::Select | QItemSelectionModel::Rows);
        QCOMPARE(table->selectionModel()->selectedRows().size(), 2);
        {
            QMenu *menu = window.createResultsContextMenu();
            QAction *copyName = actionOf(menu, QStringLiteral("resultCopyNameAction"));
            QVERIFY(copyName != nullptr && copyName->isEnabled());
            copyName->trigger();
            const QStringList copied =
                QGuiApplication::clipboard()->text().split(QLatin1Char('\n'));
            QCOMPARE(copied.size(), 2);
            QVERIFY(copied.contains(QStringLiteral("Ubuntu 24.04 Desktop")));
            QVERIFY(copied.contains(QStringLiteral("CachyOS Desktop")));
            delete menu;
        }

        // Sin selección: ninguna acción de resultado está habilitada.
        table->clearSelection();
        {
            QMenu *menu = window.createResultsContextMenu();
            for (const QString &objectName : {QStringLiteral("resultDownloadAction"),
                                              QStringLiteral("resultOpenDescriptionAction"),
                                              QStringLiteral("resultCopyNameAction"),
                                              QStringLiteral("resultCopyLinkAction"),
                                              QStringLiteral("resultCopyDescLinkAction")}) {
                QAction *action = actionOf(menu, objectName);
                QVERIFY(action != nullptr);
                QVERIFY(!action->isEnabled());
            }
            delete menu;
        }
    }

    void testRecentSearchesCapAndLimit()
    {
        using B = TorrentSearchBackend;

        // Acotación automática: al superar el límite caen las antiguas.
        QStringList recents;
        recents = B::cappedRecentSearches(recents, QStringLiteral("uno"), 3);
        recents = B::cappedRecentSearches(recents, QStringLiteral("dos"), 3);
        recents = B::cappedRecentSearches(recents, QStringLiteral("tres"), 3);
        recents = B::cappedRecentSearches(recents, QStringLiteral("cuatro"), 3);
        QCOMPARE(recents, QStringList({QStringLiteral("cuatro"), QStringLiteral("tres"), QStringLiteral("dos")}));

        // Repetir una búsqueda la sube al frente sin duplicarla.
        recents = B::cappedRecentSearches(recents, QStringLiteral("dos"), 3);
        QCOMPARE(recents, QStringList({QStringLiteral("dos"), QStringLiteral("cuatro"), QStringLiteral("tres")}));

        // Límite 0 = sin historial; consulta vacía no añade nada.
        QVERIFY(B::cappedRecentSearches(recents, QStringLiteral("nueva"), 0).isEmpty());
        QCOMPARE(B::cappedRecentSearches(recents, QStringLiteral("  "), 3), recents);
    }
};

QTEST_MAIN(TestTorrentSearch)
#include "test_torrentsearch.moc"
