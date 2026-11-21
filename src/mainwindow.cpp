/*
 * SPDX-FileCopyrightText: 2026 Cesar <yugurta@gmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "mainwindow.h"
#include "torrentsearchbackend.h"
#include "torrentmodel.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(TorrentSearchBackend *backend, QWidget *parent)
    : QMainWindow(parent), m_backend(backend)
{
    setWindowTitle(QStringLiteral("KTorrentSearch Qt — Buscador de Torrents"));
    resize(1180, 760);

    buildUi();

    connect(m_backend, &TorrentSearchBackend::totalResultsCountChanged, this, &MainWindow::onResultsChanged);
    connect(m_backend, &TorrentSearchBackend::filteredResultsCountChanged, this, &MainWindow::onResultsChanged);
    connect(m_backend, &TorrentSearchBackend::searchStateChanged, this, &MainWindow::onStatusChanged);
    connect(m_backend, &TorrentSearchBackend::statusMessageChanged, this, &MainWindow::onStatusChanged);
    connect(m_backend, &TorrentSearchBackend::enginesChanged, this, &MainWindow::onEnginesChanged);
    connect(m_backend, &TorrentSearchBackend::currentCategoryChanged, this, &MainWindow::onCurrentCategoryChanged);
    connect(m_backend, &TorrentSearchBackend::toastNotification, this, &MainWindow::showToast);
    connect(m_backend->resultsModel(), &TorrentFilterProxyModel::countChanged, this, &MainWindow::onResultsChanged);
    connect(m_backend->resultsModel(), &TorrentFilterProxyModel::filterTextChanged, this, &MainWindow::onResultsChanged);

    refreshCategories();
    refreshEngines();
    refreshResults();
    onStatusChanged();
}

void MainWindow::buildUi()
{
    // Central layout
    QWidget *central = new QWidget(this);
    QVBoxLayout *centralLayout = new QVBoxLayout(central);
    centralLayout->setContentsMargins(12, 12, 12, 12);
    centralLayout->setSpacing(8);

    // Search bar row
    QHBoxLayout *searchRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(central);
    m_searchEdit->setPlaceholderText(QStringLiteral("Buscar torrents…"));
    m_searchEdit->setClearButtonEnabled(true);
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &MainWindow::onSearch);
    searchRow->addWidget(m_searchEdit, 1);

    m_searchBtn = new QPushButton(QStringLiteral("Buscar"), central);
    connect(m_searchBtn, &QPushButton::clicked, this, &MainWindow::onSearch);
    searchRow->addWidget(m_searchBtn);

    m_stopBtn = new QPushButton(QStringLiteral("Detener"), central);
    connect(m_stopBtn, &QPushButton::clicked, this, &MainWindow::onStop);
    searchRow->addWidget(m_stopBtn);

    centralLayout->addLayout(searchRow);

    // Filter row
    QHBoxLayout *filterRow = new QHBoxLayout();
    m_filterEdit = new QLineEdit(central);
    m_filterEdit->setPlaceholderText(QStringLiteral("Filtrar resultados…"));
    connect(m_filterEdit, &QLineEdit::textChanged, this, &MainWindow::onFilterTextChanged);
    filterRow->addWidget(m_filterEdit, 1);

    m_minSeedsCombo = new QComboBox(central);
    m_minSeedsCombo->addItem(QStringLiteral("Semillas: todas"), 0);
    m_minSeedsCombo->addItem(QStringLiteral("≥ 1"), 1);
    m_minSeedsCombo->addItem(QStringLiteral("≥ 5"), 5);
    m_minSeedsCombo->addItem(QStringLiteral("≥ 10"), 10);
    m_minSeedsCombo->addItem(QStringLiteral("≥ 50"), 50);
    connect(m_minSeedsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::onMinSeedsChanged);
    filterRow->addWidget(m_minSeedsCombo);

    m_sortCombo = new QComboBox(central);
    m_sortCombo->addItem(QStringLiteral("Orden: semillas"), QStringLiteral("seeds"));
    m_sortCombo->addItem(QStringLiteral("Orden: nombre"), QStringLiteral("name"));
    m_sortCombo->addItem(QStringLiteral("Orden: tamaño"), QStringLiteral("size"));
    m_sortCombo->addItem(QStringLiteral("Orden: fecha"), QStringLiteral("date"));
    m_sortCombo->addItem(QStringLiteral("Orden: leechers"), QStringLiteral("leechers"));
    connect(m_sortCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx){
        const QString field = m_sortCombo->itemData(idx).toString();
        m_backend->resultsModel()->setSortField(field);
    });
    filterRow->addWidget(m_sortCombo);

    QPushButton *enginesBtn = new QPushButton(QStringLiteral("Motores…"), central);
    connect(enginesBtn, &QPushButton::clicked, this, &MainWindow::showEnginesInspector);
    filterRow->addWidget(enginesBtn);

    QPushButton *clearBtn = new QPushButton(QStringLiteral("Limpiar"), central);
    connect(clearBtn, &QPushButton::clicked, this, &MainWindow::onClear);
    filterRow->addWidget(clearBtn);

    centralLayout->addLayout(filterRow);

    // Results table
    m_table = new QTableWidget(central);
    m_table->setColumnCount(ColCount);
    QStringList headers;
    headers << QStringLiteral("Nombre") << QStringLiteral("Tamaño") << QStringLiteral("Semillas")
            << QStringLiteral("Leechers") << QStringLiteral("Motor") << QStringLiteral("Fecha");
    m_table->setHorizontalHeaderLabels(headers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSortingEnabled(false);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(NameCol, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(SizeCol, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(SeedsCol, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(LeechCol, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(EngineCol, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(DateCol, QHeaderView::ResizeToContents);
    connect(m_table->horizontalHeader(), &QHeaderView::sectionClicked, this, &MainWindow::onHeaderClicked);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &MainWindow::onCellDoubleClicked);
    centralLayout->addWidget(m_table, 1);

    // Status row
    QHBoxLayout *statusRow = new QHBoxLayout();
    m_statusLabel = new QLabel(QStringLiteral("Listo"), central);
    statusRow->addWidget(m_statusLabel, 1);
    m_progress = new QProgressBar(central);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setFixedWidth(180);
    statusRow->addWidget(m_progress);
    centralLayout->addLayout(statusRow);

    // Sidebar
    buildSidebar();

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->addWidget(m_sidebar);
    m_splitter->addWidget(central);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({230, 950});

    setCentralWidget(m_splitter);

    // Toast overlay (floating label)
    m_toast = new QLabel(this);
    m_toast->setStyleSheet(QStringLiteral("background: rgba(40,40,40,220); color: white; padding: 8px 14px; border-radius: 8px;"));
    m_toast->hide();
}

void MainWindow::buildSidebar()
{
    m_sidebar = new QWidget(this);
    QVBoxLayout *sidebarLayout = new QVBoxLayout(m_sidebar);
    sidebarLayout->setContentsMargins(8, 8, 8, 8);
    sidebarLayout->setSpacing(6);

    QLabel *catLabel = new QLabel(QStringLiteral("Categorías"), m_sidebar);
    catLabel->setStyleSheet(QStringLiteral("font-weight: bold; color: gray;"));
    sidebarLayout->addWidget(catLabel);

    m_categoryList = new QListWidget(m_sidebar);
    m_categoryList->setMaximumHeight(260);
    connect(m_categoryList, &QListWidget::currentRowChanged, this, [this](int row){
        if (row < 0) return;
        const QString id = m_categoryList->item(row)->data(Qt::UserRole).toString();
        if (!id.isEmpty() && m_backend->currentCategory() != id) {
            m_backend->setCurrentCategory(id);
        }
    });
    sidebarLayout->addWidget(m_categoryList);

    QLabel *engLabel = new QLabel(QStringLiteral("Motores"), m_sidebar);
    engLabel->setStyleSheet(QStringLiteral("font-weight: bold; color: gray;"));
    sidebarLayout->addWidget(engLabel);

    // All engines item
    QListWidgetItem *allItem = new QListWidgetItem(QStringLiteral("Todos los motores"), m_engineList);
    allItem->setData(Qt::UserRole, QStringLiteral("all"));
    // engine list below
    m_engineList = new QListWidget(m_sidebar);
    connect(m_engineList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item){
        const QString id = item->data(Qt::UserRole).toString();
        if (id == QStringLiteral("all")) {
            m_backend->resultsModel()->setEngineFilter(QStringLiteral("all"));
        } else {
            if (m_backend->resultsModel()->engineFilter() == id) {
                m_backend->resultsModel()->setEngineFilter(QStringLiteral("all"));
            } else {
                m_backend->resultsModel()->setEngineFilter(id);
            }
        }
        refreshEngines();
    });
    sidebarLayout->addWidget(m_engineList, 1);

    // recent searches
    QLabel *recentLabel = new QLabel(QStringLiteral("Búsquedas recientes"), m_sidebar);
    recentLabel->setStyleSheet(QStringLiteral("font-weight: bold; color: gray;"));
    sidebarLayout->addWidget(recentLabel);
    QListWidget *recentList = new QListWidget(m_sidebar);
    recentList->setMaximumHeight(120);
    connect(recentList, &QListWidget::itemClicked, this, [this, recentList](QListWidgetItem *item){
        const QString q = item->text();
        m_searchEdit->setText(q);
        m_backend->search(q);
    });
    // store pointer via property
    recentList->setObjectName(QStringLiteral("recentList"));
    sidebarLayout->addWidget(recentList);
}

void MainWindow::refreshCategories()
{
    const struct { const char *id; const char *label; } cats[] = {
        {"all", "Todo"}, {"movies", "Películas"}, {"tv", "Series TV"}, {"music", "Música"},
        {"games", "Juegos"}, {"software", "Software"}, {"anime", "Anime"}, {"books", "Libros"}
    };
    m_categoryList->clear();
    for (const auto &c : cats) {
        QListWidgetItem *it = new QListWidgetItem(QString::fromUtf8(c.label), m_categoryList);
        it->setData(Qt::UserRole, QString::fromUtf8(c.id));
    }
    // select current
    for (int i = 0; i < m_categoryList->count(); ++i) {
        if (m_categoryList->item(i)->data(Qt::UserRole).toString() == m_backend->currentCategory()) {
            m_categoryList->setCurrentRow(i);
            break;
        }
    }
}

void MainWindow::refreshEngines()
{
    m_engineList->clear();
    QListWidgetItem *allItem = new QListWidgetItem(QStringLiteral("Todos los motores"), m_engineList);
    allItem->setData(Qt::UserRole, QStringLiteral("all"));
    if (m_backend->resultsModel()->engineFilter() == QStringLiteral("all")) {
        allItem->setBackground(QColor(220, 235, 255));
    }

    const QVariantList engines = m_backend->engines();
    for (const QVariant &v : engines) {
        const QVariantMap m = v.toMap();
        const QString name = m.value(QStringLiteral("name")).toString();
        const QString id = m.value(QStringLiteral("id")).toString();
        const bool enabled = m.value(QStringLiteral("enabled")).toBool();
        const bool running = m.value(QStringLiteral("running")).toBool();
        const int rc = m.value(QStringLiteral("resultCount")).toInt();
        QString label = name;
        if (running) label += QStringLiteral("  ◌");
        else if (enabled) label += QStringLiteral("  ●");
        else label += QStringLiteral("  ○");
        if (rc > 0) label += QStringLiteral("  (%1)").arg(rc);
        QListWidgetItem *it = new QListWidgetItem(label, m_engineList);
        it->setData(Qt::UserRole, id);
        if (!enabled) it->setForeground(Qt::gray);
        if (m_backend->resultsModel()->engineFilter() == id) {
            it->setBackground(QColor(220, 235, 255));
        }
    }

    // recent searches
    QListWidget *recentList = findChild<QListWidget*>(QStringLiteral("recentList"));
    if (recentList) {
        recentList->clear();
        for (const QString &q : m_backend->recentSearches()) {
            recentList->addItem(q);
        }
    }
}

void MainWindow::refreshResults()
{
    auto *proxy = m_backend->resultsModel();
    const int rows = proxy->rowCount();
    m_table->setRowCount(rows);
    for (int r = 0; r < rows; ++r) {
        const QVariantMap m = proxy->getRow(r);
        auto setCell = [this, r](int col, const QString &text) {
            if (!m_table->item(r, col)) {
                m_table->setItem(r, col, new QTableWidgetItem(text));
            } else {
                m_table->item(r, col)->setText(text);
            }
        };
        setCell(NameCol, m.value(QStringLiteral("name")).toString());
        setCell(SizeCol, m.value(QStringLiteral("formattedSize")).toString());
        setCell(SeedsCol, QString::number(m.value(QStringLiteral("seeds")).toInt()));
        setCell(LeechCol, QString::number(m.value(QStringLiteral("leechers")).toInt()));
        setCell(EngineCol, m.value(QStringLiteral("engineName")).toString());
        setCell(DateCol, m.value(QStringLiteral("formattedDate")).toString());

        QTableWidgetItem *nameItem = m_table->item(r, NameCol);
        nameItem->setData(Qt::UserRole, m.value(QStringLiteral("link")).toString());
        nameItem->setData(Qt::UserRole + 1, m.value(QStringLiteral("engineId")).toString());
        nameItem->setToolTip(m.value(QStringLiteral("name")).toString());
    }
}

void MainWindow::updateProgress()
{
    const double p = m_backend->searchProgress();
    m_progress->setValue(static_cast<int>(p * 100.0));
}

void MainWindow::onSearch()
{
    const QString q = m_searchEdit->text().trimmed();
    if (q.isEmpty()) {
        m_statusLabel->setText(QStringLiteral("Introduce un término de búsqueda."));
        return;
    }
    m_backend->search(q);
}

void MainWindow::onStop()
{
    m_backend->stopSearch();
}

void MainWindow::onClear()
{
    m_backend->clearResults();
    m_searchEdit->clear();
    m_filterEdit->clear();
}

void MainWindow::onResultsChanged()
{
    refreshResults();
    refreshEngines();
    updateProgress();
}

void MainWindow::onStatusChanged()
{
    m_statusLabel->setText(m_backend->statusMessage());
    updateProgress();
    const bool searching = m_backend->isSearching();
    m_searchBtn->setEnabled(!searching);
    m_stopBtn->setEnabled(searching);
    m_progress->setVisible(searching || m_backend->searchProgress() > 0);
}

void MainWindow::onEnginesChanged()
{
    refreshEngines();
}

void MainWindow::onCurrentCategoryChanged()
{
    refreshCategories();
    if (!m_backend->lastSearchQuery().trimmed().isEmpty()) {
        // re-search handled by backend
    }
}

void MainWindow::onHeaderClicked(int section)
{
    static const char *fields[] = {"name", "size", "seeds", "leechers", "engine", "date"};
    if (section < 0 || section >= ColCount) return;
    const QString field = QString::fromLatin1(fields[section]);
    auto *proxy = m_backend->resultsModel();
    if (proxy->sortField() == field) {
        proxy->setSortDescending(!proxy->sortDescending());
    } else {
        proxy->setSortField(field);
    }
    m_sortCombo->setCurrentIndex(m_sortCombo->findData(proxy->sortField()));
}

void MainWindow::onFilterTextChanged(const QString &text)
{
    m_backend->resultsModel()->setFilterText(text);
}

void MainWindow::onMinSeedsChanged(int index)
{
    const int v = m_minSeedsCombo->itemData(index).toInt();
    m_backend->resultsModel()->setMinSeeds(v);
}

void MainWindow::onCellDoubleClicked(int row, int column)
{
    Q_UNUSED(column);
    onDownloadRow(row);
}

void MainWindow::onDownloadRow(int row)
{
    if (row < 0 || row >= m_table->rowCount()) return;
    QTableWidgetItem *nameItem = m_table->item(row, NameCol);
    if (!nameItem) return;
    const QString link = nameItem->data(Qt::UserRole).toString();
    const QString engineId = nameItem->data(Qt::UserRole + 1).toString();
    const QString title = nameItem->text();
    m_backend->downloadByLink(link, engineId, title);
}

void MainWindow::showEnginesInspector()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Motores de búsqueda"));
    dlg.resize(640, 480);
    QVBoxLayout *layout = new QVBoxLayout(&dlg);

    QTableWidget *t = new QTableWidget(&dlg);
    t->setColumnCount(3);
    t->setHorizontalHeaderLabels({QStringLiteral("Nombre"), QStringLiteral("Habilitado"), QStringLiteral("Resultados")});
    t->horizontalHeader()->setStretchLastSection(true);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    layout->addWidget(t);

    auto populate = [&](){
        const QVariantList engines = m_backend->engines();
        t->setRowCount(engines.size());
        for (int i = 0; i < engines.size(); ++i) {
            const QVariantMap m = engines.at(i).toMap();
            t->setItem(i, 0, new QTableWidgetItem(m.value(QStringLiteral("name")).toString()));
            QTableWidgetItem *cb = new QTableWidgetItem();
            cb->setFlags(cb->flags() | Qt::ItemIsUserCheckable);
            cb->setCheckState(m.value(QStringLiteral("enabled")).toBool() ? Qt::Checked : Qt::Unchecked);
            cb->setData(Qt::UserRole, m.value(QStringLiteral("id")).toString());
            t->setItem(i, 1, cb);
            t->setItem(i, 2, new QTableWidgetItem(QString::number(m.value(QStringLiteral("resultCount")).toInt())));
        }
    };
    populate();

    QHBoxLayout *btnRow = new QHBoxLayout();
    QPushButton *enableAll = new QPushButton(QStringLiteral("Habilitar todos"), &dlg);
    QPushButton *disableAll = new QPushButton(QStringLiteral("Deshabilitar todos"), &dlg);
    QPushButton *removeBtn = new QPushButton(QStringLiteral("Eliminar"), &dlg);
    QPushButton *restoreBtn = new QPushButton(QStringLiteral("Restaurar"), &dlg);
    QPushButton *updateBtn = new QPushButton(QStringLiteral("Actualizar"), &dlg);
    QPushButton *refreshBtn = new QPushButton(QStringLiteral("Refrescar"), &dlg);
    QPushButton *installBtn = new QPushButton(QStringLiteral("Instalar plugin…"), &dlg);
    btnRow->addWidget(enableAll);
    btnRow->addWidget(disableAll);
    btnRow->addWidget(removeBtn);
    btnRow->addWidget(restoreBtn);
    btnRow->addWidget(updateBtn);
    btnRow->addWidget(refreshBtn);
    btnRow->addWidget(installBtn);
    layout->addLayout(btnRow);

    connect(enableAll, &QPushButton::clicked, this, [this, populate](){ m_backend->setAllEnginesEnabled(true); populate(); refreshEngines(); });
    connect(disableAll, &QPushButton::clicked, this, [this, populate](){ m_backend->setAllEnginesEnabled(false); populate(); refreshEngines(); });
    connect(removeBtn, &QPushButton::clicked, this, [this, t, populate](){
        const int row = t->currentRow();
        if (row < 0) return;
        const QString id = t->item(row, 1)->data(Qt::UserRole).toString();
        if (id.isEmpty()) return;
        if (QMessageBox::question(this, QStringLiteral("Eliminar motor"), QStringLiteral("¿Eliminar %1?").arg(id)) == QMessageBox::Yes) {
            m_backend->removeEngine(id);
            populate();
            refreshEngines();
        }
    });
    connect(restoreBtn, &QPushButton::clicked, this, [this, populate](){ m_backend->restoreDefaultEngines(); populate(); refreshEngines(); });
    connect(updateBtn, &QPushButton::clicked, this, [this](){ m_backend->updateEngines(); });
    connect(refreshBtn, &QPushButton::clicked, this, [this, populate](){ m_backend->refreshEngines(); populate(); refreshEngines(); });
    connect(installBtn, &QPushButton::clicked, this, [this, populate](){
        const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Instalar plugin"), QString(), QStringLiteral("Python (*.py)"));
        if (path.isEmpty()) return;
        if (m_backend->installPluginFromFile(path)) {
            populate();
            refreshEngines();
        }
    });
    // checkbox toggles
    connect(t, &QTableWidget::cellChanged, this, [this, t](int row, int col){
        if (col != 1) return;
        QTableWidgetItem *cb = t->item(row, col);
        if (!cb) return;
        const QString id = cb->data(Qt::UserRole).toString();
        if (id.isEmpty()) return;
        m_backend->setEngineEnabled(id, cb->checkState() == Qt::Checked);
    });

    QDialogButtonBox *box = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(box);

    dlg.exec();
    refreshEngines();
}

void MainWindow::showToast(const QString &message, bool isError)
{
    if (message.trimmed().isEmpty()) return;
    m_toast->setText(message);
    m_toast->setStyleSheet(isError
        ? QStringLiteral("background: rgba(220,60,60,230); color: white; padding: 8px 14px; border-radius: 8px;")
        : QStringLiteral("background: rgba(40,40,40,220); color: white; padding: 8px 14px; border-radius: 8px;"));
    m_toast->adjustSize();
    const int x = width() - m_toast->width() - 24;
    const int y = height() - m_toast->height() - 40;
    m_toast->move(x, y);
    m_toast->show();
    m_toast->raise();
    QTimer::singleShot(3500, m_toast, &QWidget::hide);
}
