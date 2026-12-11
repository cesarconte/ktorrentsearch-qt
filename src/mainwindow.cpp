/*
 * SPDX-FileCopyrightText: 2026 Cesar <yugurta@gmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "mainwindow.h"
#include "enginesettingsdialog.h"
#include "torrentsearchbackend.h"
#include "torrentmodel.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QGuiApplication>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QFont>
#include <QListWidget>
#include <QMenu>
#include <QPalette>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

MainWindow::MainWindow(TorrentSearchBackend *backend, QWidget *parent)
    : QMainWindow(parent), m_backend(backend)
{
    setWindowTitle(QStringLiteral("KTorrentSearch"));
    resize(1180, 760);

    buildUi();
    restoreUiState();

    connect(m_backend, &TorrentSearchBackend::totalResultsCountChanged, this, &MainWindow::onResultsChanged);
    connect(m_backend, &TorrentSearchBackend::filteredResultsCountChanged, this, &MainWindow::onResultsChanged);
    connect(m_backend, &TorrentSearchBackend::searchStateChanged, this, &MainWindow::onStatusChanged);
    connect(m_backend, &TorrentSearchBackend::statusMessageChanged, this, &MainWindow::onStatusChanged);
    connect(m_backend, &TorrentSearchBackend::enginesChanged, this, &MainWindow::onEnginesChanged);
    connect(m_backend, &TorrentSearchBackend::recentSearchesChanged, this, [this]() { refreshEngines(); });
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

    auto *exactCheck = new QCheckBox(QStringLiteral("Coincidencias exactas"), central);
    exactCheck->setChecked(m_backend->filterExactResults());
    exactCheck->setToolTip(QStringLiteral(
        "Solo mostrar resultados cuyo título contiene todas las palabras de la búsqueda.\n"
        "Si indicas temporada/episodio (s01e02), el título debe coincidir cuando lo especifica;\n"
        "las películas sin temporada en el título se aceptan.\n"
        "Desactivar: mostrar todo lo que devuelvan los motores."));
    connect(exactCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_backend->setFilterExactResults(on);
    });
    connect(m_backend, &TorrentSearchBackend::filterExactResultsChanged, this, [this, exactCheck]() {
        exactCheck->setChecked(m_backend->filterExactResults());
    });
    filterRow->addWidget(exactCheck);

    QPushButton *clearBtn = new QPushButton(QStringLiteral("Limpiar"), central);
    connect(clearBtn, &QPushButton::clicked, this, &MainWindow::onClear);
    filterRow->addWidget(clearBtn);

    centralLayout->addLayout(filterRow);

    // Results table
    m_table = new QTableWidget(central);
    m_table->setObjectName(QStringLiteral("resultsTable"));
    m_table->setColumnCount(ColCount);
    QStringList headers;
    headers << QStringLiteral("Nombre") << QStringLiteral("Tamaño") << QStringLiteral("Semillas")
            << QStringLiteral("Leechers") << QStringLiteral("Motor") << QStringLiteral("Fecha");
    m_table->setHorizontalHeaderLabels(headers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    // Selección múltiple, como en qBittorrent: el menú contextual
    // actúa sobre todas las filas seleccionadas.
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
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
    connect(m_table, &QWidget::customContextMenuRequested, this, &MainWindow::onResultsContextMenu);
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

    m_splitter->setHandleWidth(6);
    connect(m_splitter, &QSplitter::splitterMoved, this, [this](int, int) {
        if (isSidebarVisible()) {
            m_savedSplitterSizes = m_splitter->sizes();
        }
    });

    setCentralWidget(m_splitter);
    buildActions();

    // Toast overlay (floating label). Sin colores propios: la hoja de
    // estilo se construye en showToast() desde la paleta del tema (Breeze).
    m_toast = new QLabel(this);
    m_toast->hide();
}

void MainWindow::buildActions()
{
    // Acciones estándar KDE: una sola QAction por botón de la toolbar
    // (sin menús duplicados: la toolbar es el único acceso).

    m_sidebarAction = new QAction(QStringLiteral("Barra lateral"), this);
    m_sidebarAction->setObjectName(QStringLiteral("sidebarAction"));
    m_sidebarAction->setCheckable(true);
    m_sidebarAction->setChecked(true);
    m_sidebarAction->setShortcut(QStringLiteral("Ctrl+B"));
    m_sidebarAction->setToolTip(QStringLiteral("Mostrar u ocultar la barra lateral (Ctrl+B)"));
    connect(m_sidebarAction, &QAction::triggered, this, [this](bool checked) {
        setSidebarVisible(checked);
    });

    m_configureEnginesAction = new QAction(
        QIcon::fromTheme(QStringLiteral("configure"),
                         QIcon::fromTheme(QStringLiteral("preferences-system"))),
        QStringLiteral("Configurar motores de búsqueda…"), this);
    m_configureEnginesAction->setShortcut(QStringLiteral("Ctrl+,"));
    m_configureEnginesAction->setToolTip(
        QStringLiteral("Añadir, habilitar, deshabilitar o eliminar motores de búsqueda (Ctrl+,)"));
    connect(m_configureEnginesAction, &QAction::triggered, this, [this]() {
        showEngineSettings();
    });

    QToolBar *toolBar = addToolBar(QStringLiteral("Barra principal"));
    toolBar->setMovable(false);
    toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolBar->addAction(m_sidebarAction);
    toolBar->addSeparator();
    toolBar->addAction(m_configureEnginesAction);
}

bool MainWindow::isSidebarVisible() const
{
    // !isHidden(): estado propio del panel, independiente de que la
    // ventana principal esté aún visible en pantalla.
    return m_sidebar && !m_sidebar->isHidden();
}

void MainWindow::setSidebarVisible(bool visible)
{
    if (!m_sidebar || !m_splitter) {
        return;
    }

    if (visible) {
        m_sidebar->show();
        QList<int> sizes = m_savedSplitterSizes;
        if (sizes.size() != 2 || sizes.at(0) < 80) {
            sizes = {230, qMax(0, m_splitter->width() - 230)};
        }
        m_splitter->setSizes(sizes);
    } else {
        if (isSidebarVisible() && m_splitter->sizes().value(0, 0) >= 80) {
            m_savedSplitterSizes = m_splitter->sizes();
        }
        m_sidebar->hide();
    }

    if (m_sidebarAction) {
        m_sidebarAction->setChecked(visible);
        m_sidebarAction->setIcon(QIcon::fromTheme(visible ? QStringLiteral("sidebar-collapse-left")
                                                          : QStringLiteral("sidebar-expand-left"),
                                                   QIcon::fromTheme(QStringLiteral("sidebar-show"))));
        m_sidebarAction->setToolTip(visible ? QStringLiteral("Ocultar la barra lateral (Ctrl+B)")
                                            : QStringLiteral("Mostrar la barra lateral (Ctrl+B)"));
    }
}

void MainWindow::restoreUiState()
{
    const QSettings settings(QStringLiteral("Cesar"), QStringLiteral("ktorrentsearch-qt"));
    const QVariantList saved = settings.value(QStringLiteral("ui/splitterSizes")).toList();
    if (saved.size() == 2) {
        m_savedSplitterSizes = {saved.at(0).toInt(), saved.at(1).toInt()};
    }
    setSidebarVisible(settings.value(QStringLiteral("ui/sidebarVisible"), true).toBool());
}

void MainWindow::saveUiState() const
{
    QSettings settings(QStringLiteral("Cesar"), QStringLiteral("ktorrentsearch-qt"));
    settings.setValue(QStringLiteral("ui/sidebarVisible"), isSidebarVisible());

    const QList<int> sizes = (isSidebarVisible() && m_splitter) ? m_splitter->sizes() : m_savedSplitterSizes;
    if (sizes.size() == 2) {
        QVariantList saved;
        saved.reserve(sizes.size());
        for (int size : sizes) {
            saved.append(size);
        }
        settings.setValue(QStringLiteral("ui/splitterSizes"), saved);
    }
    settings.sync();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveUiState();
    QMainWindow::closeEvent(event);
}

void MainWindow::buildSidebar()
{
    m_sidebar = new QWidget(this);
    m_sidebar->setObjectName(QStringLiteral("sidebar"));
    QVBoxLayout *sidebarLayout = new QVBoxLayout(m_sidebar);
    sidebarLayout->setContentsMargins(8, 8, 8, 8);
    sidebarLayout->setSpacing(6);

    QLabel *catLabel = new QLabel(QStringLiteral("Categorías"), m_sidebar);
    {
        QFont sectionFont = catLabel->font();
        sectionFont.setBold(true);
        catLabel->setFont(sectionFont);
    }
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

    QLabel *engLabel = new QLabel(QStringLiteral("Filtrar por motor"), m_sidebar);
    {
        QFont sectionFont = engLabel->font();
        sectionFont.setBold(true);
        engLabel->setFont(sectionFont);
    }
    sidebarLayout->addWidget(engLabel);

    // All engines item
    QListWidgetItem *allItem = new QListWidgetItem(QStringLiteral("Todos los motores"), m_engineList);
    allItem->setData(Qt::UserRole, QStringLiteral("all"));
    // engine list below: solo filtra resultados (la gestión está en el
    // botón «Configurar motores de búsqueda…» de la barra de herramientas)
    m_engineList = new QListWidget(m_sidebar);
    m_engineList->setToolTip(QStringLiteral("Clic: filtrar los resultados por motor\n"
                                            "La gestión de motores está en el botón "
                                            "«Configurar motores de búsqueda…» (Ctrl+,)"));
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
    {
        QFont sectionFont = recentLabel->font();
        sectionFont.setBold(true);
        recentLabel->setFont(sectionFont);
    }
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

    // Historial: límite configurable + botón de limpieza. Sin procesos
    // en segundo plano: el límite se aplica al añadir cada búsqueda y
    // al cambiarlo aquí; la lista vive acotada en memoria (máx. 100).
    QHBoxLayout *recentBtnRow = new QHBoxLayout();
    auto *limitLabel = new QLabel(QStringLiteral("Máx."), m_sidebar);
    limitLabel->setToolTip(QStringLiteral("Número máximo de búsquedas recientes guardadas "
                                          "(0 = sin historial). Al superarlo se borran "
                                          "automáticamente las más antiguas."));
    recentBtnRow->addWidget(limitLabel);

    auto *limitSpin = new QSpinBox(m_sidebar);
    limitSpin->setObjectName(QStringLiteral("recentLimitSpin"));
    limitSpin->setRange(0, 100);
    limitSpin->setValue(m_backend->recentSearchesLimit());
    limitSpin->setToolTip(limitLabel->toolTip());
    limitSpin->setMaximumWidth(64);
    connect(limitSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        m_backend->setRecentSearchesLimit(value);
    });
    connect(m_backend, &TorrentSearchBackend::recentSearchesLimitChanged, this, [this, limitSpin]() {
        limitSpin->setValue(m_backend->recentSearchesLimit());
    });
    recentBtnRow->addWidget(limitSpin);

    auto *clearRecentBtn = new QPushButton(
        QIcon::fromTheme(QStringLiteral("edit-delete"), QIcon::fromTheme(QStringLiteral("delete"))),
        QStringLiteral("Limpiar"), m_sidebar);
    clearRecentBtn->setObjectName(QStringLiteral("clearRecentButton"));
    clearRecentBtn->setToolTip(QStringLiteral("Borrar el historial de búsquedas recientes"));
    connect(clearRecentBtn, &QPushButton::clicked, this, [this]() {
        m_backend->clearRecentSearches();
    });
    recentBtnRow->addWidget(clearRecentBtn);
    recentBtnRow->addStretch(1);
    sidebarLayout->addLayout(recentBtnRow);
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
    // Colores siempre de la paleta del tema (Breeze claro/oscuro), nunca
    // valores RGB fijos: el resaltado usa Highlight/HighlightedText y el
    // motor deshabilitado, el color de texto del grupo Disabled.
    const QPalette palette = m_engineList->palette();
    const QColor highlight = palette.color(QPalette::Highlight);
    const QColor highlightedText = palette.color(QPalette::HighlightedText);
    const QColor disabledText = palette.color(QPalette::Disabled, QPalette::Text);

    m_engineList->clear();
    QListWidgetItem *allItem = new QListWidgetItem(QStringLiteral("Todos los motores"), m_engineList);
    allItem->setData(Qt::UserRole, QStringLiteral("all"));
    if (m_backend->resultsModel()->engineFilter() == QStringLiteral("all")) {
        allItem->setBackground(highlight);
        allItem->setForeground(highlightedText);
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
        if (!enabled) {
            it->setForeground(disabledText);
        }
        if (m_backend->resultsModel()->engineFilter() == id) {
            it->setBackground(highlight);
            it->setForeground(highlightedText);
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

QList<int> MainWindow::selectedResultRows() const
{
    QList<int> rows;
    if (m_table && m_table->selectionModel()) {
        for (const QModelIndex &index : m_table->selectionModel()->selectedRows()) {
            rows.append(index.row());
        }
    }
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    return rows;
}

QMenu *MainWindow::createResultsContextMenu()
{
    // Mismo menú que el contextual de resultados de qBittorrent
    // (SearchJobWidget::contextMenuEvent), adaptado a este destino:
    // aquí no hay «ventana de descarga» propia —todo va a
    // Transmission Qt—, así que descargar es una única acción.
    auto *menu = new QMenu(m_table);
    menu->setObjectName(QStringLiteral("resultsContextMenu"));

    const QList<int> rows = selectedResultRows();
    auto *proxy = m_backend->resultsModel();

    const auto fieldValues = [proxy, rows](const QString &key) {
        QStringList values;
        for (int row : rows) {
            const QString value = proxy->getRow(row).value(key).toString().trimmed();
            if (!value.isEmpty()) {
                values.append(value);
            }
        }
        return values;
    };

    const QStringList names = fieldValues(QStringLiteral("name"));
    const QStringList links = fieldValues(QStringLiteral("link"));
    const QStringList descLinks = fieldValues(QStringLiteral("descLink"));
    // Solo se abre en el navegador una URL web; un enlace local
    // («file:…») procedente de un motor no se abre, igual que en
    // qBittorrent. Sí se puede copiar tal cual.
    QStringList openableDescLinks;
    for (const QString &url : descLinks) {
        if (url.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
            || url.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
            openableDescLinks.append(url);
        }
    }

    const auto copyTexts = [this](const QStringList &texts, const QString &toast) {
        if (texts.isEmpty()) {
            return;
        }
        if (QClipboard *clipboard = QGuiApplication::clipboard()) {
            clipboard->setText(texts.join(QLatin1Char('\n')));
        }
        showToast(toast, false);
    };

    QAction *downloadAction = menu->addAction(
        QIcon::fromTheme(QStringLiteral("download"),
                         QIcon::fromTheme(QStringLiteral("downloading"))),
        QStringLiteral("Descargar en Transmission Qt"), this,
        [this, rows]() {
            for (int row : rows) {
                onDownloadRow(row);
            }
        });
    downloadAction->setObjectName(QStringLiteral("resultDownloadAction"));
    downloadAction->setEnabled(!links.isEmpty());

    menu->addSeparator();

    QAction *openDescriptionAction = menu->addAction(
        QIcon::fromTheme(QStringLiteral("application-url"),
                         QIcon::fromTheme(QStringLiteral("document-open"))),
        QStringLiteral("Abrir página de descripción"), this,
        [this, openableDescLinks]() {
            for (const QString &url : openableDescLinks) {
                m_backend->openDescriptionPage(url);
            }
        });
    openDescriptionAction->setObjectName(QStringLiteral("resultOpenDescriptionAction"));
    openDescriptionAction->setEnabled(!openableDescLinks.isEmpty());

    QMenu *copyMenu = menu->addMenu(
        QIcon::fromTheme(QStringLiteral("edit-copy"),
                         QIcon::fromTheme(QStringLiteral("insert-link"))),
        QStringLiteral("Copiar"));
    copyMenu->setObjectName(QStringLiteral("resultCopyMenu"));

    QAction *copyNameAction = copyMenu->addAction(
        QStringLiteral("Nombre"), this,
        [copyTexts, names]() {
            copyTexts(names, QStringLiteral("Nombre copiado al portapapeles"));
        });
    copyNameAction->setObjectName(QStringLiteral("resultCopyNameAction"));
    copyNameAction->setEnabled(!names.isEmpty());

    QAction *copyLinkAction = copyMenu->addAction(
        QStringLiteral("Enlace de descarga"), this,
        [this, links]() {
            if (!links.isEmpty()) {
                m_backend->copyMagnetOrLink(links.join(QLatin1Char('\n')));
            }
        });
    copyLinkAction->setObjectName(QStringLiteral("resultCopyLinkAction"));
    copyLinkAction->setEnabled(!links.isEmpty());

    QAction *copyDescLinkAction = copyMenu->addAction(
        QStringLiteral("URL de la página de descripción"), this,
        [copyTexts, descLinks]() {
            copyTexts(descLinks, QStringLiteral("URL de la descripción copiada al portapapeles"));
        });
    copyDescLinkAction->setObjectName(QStringLiteral("resultCopyDescLinkAction"));
    copyDescLinkAction->setEnabled(!descLinks.isEmpty());

    return menu;
}

void MainWindow::onResultsContextMenu(const QPoint &pos)
{
    if (!m_table) {
        return;
    }

    // Clic derecho sobre una fila no seleccionada: seleccionarla
    // primero (comportamiento estándar), para que el menú actúe
    // sobre ella. Sobre otra ya seleccionada se respeta la selección
    // múltiple.
    const QModelIndex index = m_table->indexAt(pos);
    if (index.isValid() && m_table->selectionModel()
        && !m_table->selectionModel()->isRowSelected(index.row(), QModelIndex())) {
        m_table->clearSelection();
        m_table->selectRow(index.row());
    }

    QMenu *menu = createResultsContextMenu();
    menu->exec(m_table->viewport()->mapToGlobal(pos));
    delete menu;
}

void MainWindow::showEngineSettings()
{
    EngineSettingsDialog dlg(m_backend, this);
    dlg.exec();
    refreshEngines();
}

void MainWindow::showToast(const QString &message, bool isError)
{
    if (message.trimmed().isEmpty()) return;
    m_toast->setText(message);

    // Fondo/texto derivados de la paleta del tema (Breeze), con la misma
    // transparencia de antes; el error usa Highlight/HighlightedText.
    const QPalette palette = m_toast->palette();
    const QColor bg = isError ? palette.color(QPalette::Highlight) : palette.color(QPalette::Window);
    const QColor fg = isError ? palette.color(QPalette::HighlightedText) : palette.color(QPalette::WindowText);
    const QColor border = palette.color(QPalette::Mid);
    const auto rgba = [](const QColor &c, int alpha) {
        return QStringLiteral("rgba(%1, %2, %3, %4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(alpha);
    };
    m_toast->setStyleSheet(
        QStringLiteral("background: %1; color: %2; border: 1px solid %3; padding: 8px 14px; border-radius: 8px;")
            .arg(rgba(bg, 235), fg.name(), rgba(border, 255)));
    m_toast->adjustSize();
    const int x = width() - m_toast->width() - 24;
    const int y = height() - m_toast->height() - 40;
    m_toast->move(x, y);
    m_toast->show();
    m_toast->raise();
    QTimer::singleShot(3500, m_toast, &QWidget::hide);
}
