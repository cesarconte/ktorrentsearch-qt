/*
 * SPDX-FileCopyrightText: 2026 Cesar <yugurta@gmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <QMainWindow>
#include <QPushButton>

class TorrentSearchBackend;
class QAction;
class QCloseEvent;
class QTableWidget;
class QLineEdit;
class QLabel;
class QProgressBar;
class QSplitter;
class QListWidget;
class QComboBox;
class QDockWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(TorrentSearchBackend *backend, QWidget *parent = nullptr);

    // Barra lateral (categorías / filtro por motor / recientes). Patrón KDE:
    // acción alternable en toolbar y menú Ver, atajo Ctrl+B, estado persistido.
    bool isSidebarVisible() const;
    void setSidebarVisible(bool visible);

protected:
    void closeEvent(QCloseEvent *event) override;

private Q_SLOTS:
    void onSearch();
    void onStop();
    void onClear();
    void onResultsChanged();
    void onStatusChanged();
    void onEnginesChanged();
    void onCurrentCategoryChanged();
    void onHeaderClicked(int section);
    void onFilterTextChanged(const QString &text);
    void onMinSeedsChanged(int index);
    void onCellDoubleClicked(int row, int column);
    void onDownloadRow(int row);
    void showEngineSettings();
    void showToast(const QString &message, bool isError);

private:
    void buildUi();
    void buildActions();
    void buildSidebar();
    void restoreUiState();
    void saveUiState() const;
    void refreshCategories();
    void refreshEngines();
    void refreshResults();
    void updateProgress();

    TorrentSearchBackend *m_backend = nullptr;

    QSplitter *m_splitter = nullptr;
    QWidget *m_sidebar = nullptr;
    QAction *m_sidebarAction = nullptr;
    QAction *m_configureEnginesAction = nullptr;
    QList<int> m_savedSplitterSizes;
    QListWidget *m_categoryList = nullptr;
    QListWidget *m_engineList = nullptr;

    QLineEdit *m_searchEdit = nullptr;
    QPushButton *m_searchBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QComboBox *m_minSeedsCombo = nullptr;
    QComboBox *m_sortCombo = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_statusLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_toast = nullptr;

    enum Col { NameCol = 0, SizeCol, SeedsCol, LeechCol, EngineCol, DateCol, ColCount };
};
