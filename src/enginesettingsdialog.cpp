/*
 * SPDX-FileCopyrightText: 2026 Cesar <yugurta@gmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "enginesettingsdialog.h"

#include "torrentsearchbackend.h"

#include <KGuiItem>
#include <KMessageBox>
#include <KStandardGuiItem>

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

namespace {
constexpr int ColEnabled = 0;
constexpr int ColName = 1;
constexpr int ColUrl = 2;
constexpr int ColCategories = 3;
constexpr int ColResults = 4;
constexpr int ColCount = 5;
// Jackett necesita un servidor local (127.0.0.1:9117); como hace
// TorrentEngineManager::setAllEnginesEnabled(), «Habilitar todos» lo respeta.
constexpr const char *JackettId = "jackett";
} // namespace

EngineSettingsDialog::EngineSettingsDialog(TorrentSearchBackend *backend, QWidget *parent)
    : QDialog(parent), m_backend(backend)
{
    setWindowTitle(QStringLiteral("Configurar motores de búsqueda"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("configure"),
                                   QIcon::fromTheme(QStringLiteral("preferences-system"))));
    setModal(true);
    resize(700, 480);

    buildUi();
    reloadTable();
    updatePendingState();

    connect(m_backend, &TorrentSearchBackend::updatingEnginesChanged, this, [this]() {
        const bool updating = m_backend->updatingEngines();
        m_updateBtn->setEnabled(!updating);
        m_updateBtn->setText(updating ? QStringLiteral("Actualizando…")
                                      : QStringLiteral("Actualizar motores"));
        if (!updating && !hasPendingChanges()) {
            reloadTable();
        }
    });
}

void EngineSettingsDialog::buildUi()
{
    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *intro = new QLabel(
        QStringLiteral("Los motores habilitados participan en las búsquedas. Puedes añadir "
                       "plugins nuevos, eliminarlos y actualizarlos. Los cambios se aplican "
                       "al pulsar «Aplicar» o «Aceptar»; «Cancelar» los descarta."),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(ColCount);
    m_table->setHorizontalHeaderLabels({QStringLiteral("Habilitado"),
                                        QStringLiteral("Nombre"),
                                        QStringLiteral("URL"),
                                        QStringLiteral("Categorías"),
                                        QStringLiteral("Resultados")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setSectionResizeMode(ColEnabled, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(ColName, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(ColUrl, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(ColCategories, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(ColResults, QHeaderView::ResizeToContents);
    layout->addWidget(m_table, 1);

    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_rebuilding || !item || item->column() != ColEnabled) {
            return;
        }
        applyRowEnabledStyle(item->row(), item->checkState() == Qt::Checked);
        rebuildPending();
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
        m_removeBtn->setEnabled(m_table->currentRow() >= 0);
    });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        QTableWidgetItem *cb = m_table->item(row, ColEnabled);
        if (cb) {
            cb->setCheckState(cb->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
        }
    });

    // Botonera principal, estilo KDE: iconos estándar con texto y tooltip.
    QHBoxLayout *btnRow = new QHBoxLayout();

    auto *addBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")), QStringLiteral("Añadir…"), this);
    addBtn->setToolTip(QStringLiteral("Instalar un motor desde un archivo Python (.py)\nSe añadirá al aplicar los cambios"));
    connect(addBtn, &QPushButton::clicked, this, &EngineSettingsDialog::onAddEngine);
    btnRow->addWidget(addBtn);

    m_removeBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("delete")), QStringLiteral("Eliminar"), this);
    m_removeBtn->setToolTip(QStringLiteral("Eliminar el motor seleccionado\nSe borrará al aplicar los cambios"));
    m_removeBtn->setEnabled(false);
    connect(m_removeBtn, &QPushButton::clicked, this, &EngineSettingsDialog::onRemoveCurrentEngine);
    btnRow->addWidget(m_removeBtn);

    btnRow->addSpacing(12);

    auto *enableAllBtn = new QPushButton(QStringLiteral("Habilitar todos"), this);
    enableAllBtn->setToolTip(QStringLiteral("Habilitar todos los motores (excepto Jackett, que requiere un servidor local)"));
    connect(enableAllBtn, &QPushButton::clicked, this, &EngineSettingsDialog::onEnableAll);
    btnRow->addWidget(enableAllBtn);

    auto *disableAllBtn = new QPushButton(QStringLiteral("Deshabilitar todos"), this);
    connect(disableAllBtn, &QPushButton::clicked, this, &EngineSettingsDialog::onDisableAll);
    btnRow->addWidget(disableAllBtn);

    btnRow->addStretch(1);

    auto *restoreBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("document-revert")),
                                        QStringLiteral("Restaurar predeterminados"), this);
    restoreBtn->setToolTip(QStringLiteral("Volver a los motores instalados con la aplicación,\ndescartando los cambios pendientes"));
    connect(restoreBtn, &QPushButton::clicked, this, &EngineSettingsDialog::onRestoreDefaults);
    btnRow->addWidget(restoreBtn);

    m_updateBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                  QStringLiteral("Actualizar motores"), this);
    m_updateBtn->setToolTip(QStringLiteral("Aplica los cambios pendientes y descarga\nlas últimas versiones de los plugins"));
    connect(m_updateBtn, &QPushButton::clicked, this, &EngineSettingsDialog::onUpdateEngines);
    btnRow->addWidget(m_updateBtn);

    layout->addLayout(btnRow);

    m_summaryLabel = new QLabel(this);
    layout->addWidget(m_summaryLabel);

    m_buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
    connect(m_buttonBox, &QDialogButtonBox::accepted, this, [this]() {
        commitChanges();
        accept();
    });
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_buttonBox, &QDialogButtonBox::clicked, this, [this](QAbstractButton *button) {
        if (m_buttonBox->buttonRole(button) == QDialogButtonBox::ApplyRole) {
            commitChanges();
        }
    });
    layout->addWidget(m_buttonBox);
}

void EngineSettingsDialog::reloadTable()
{
    m_snapshot.clear();
    m_rebuilding = true;
    m_table->setRowCount(0);

    QVariantList engines = m_backend->engines();
    std::sort(engines.begin(), engines.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("name")).toString()
            < b.toMap().value(QStringLiteral("name")).toString();
    });

    for (const QVariant &v : engines) {
        const QVariantMap engine = v.toMap();
        const QString id = engine.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) {
            continue;
        }
        m_snapshot.insert(id, engine);
        appendEngineRow(engine, false);
    }

    m_rebuilding = false;
    if (m_table->rowCount() > 0 && m_table->currentRow() < 0) {
        m_table->selectRow(0);
    }
    m_removeBtn->setEnabled(m_table->currentRow() >= 0);
}

void EngineSettingsDialog::appendEngineRow(const QVariantMap &engine, bool isNewEngine)
{
    const QString id = engine.value(QStringLiteral("id")).toString();
    const bool enabled = engine.value(QStringLiteral("enabled")).toBool();
    const int row = m_table->rowCount();
    m_table->insertRow(row);

    auto *checkItem = new QTableWidgetItem();
    checkItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
    checkItem->setCheckState(enabled ? Qt::Checked : Qt::Unchecked);
    checkItem->setTextAlignment(Qt::AlignCenter);
    checkItem->setData(Qt::UserRole, id);
    m_table->setItem(row, ColEnabled, checkItem);

    QString name = engine.value(QStringLiteral("name")).toString();
    if (name.isEmpty()) {
        name = id;
    }
    if (isNewEngine) {
        name += QStringLiteral(" (nuevo)");
    }
    auto *nameItem = new QTableWidgetItem(name);
    nameItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    nameItem->setData(Qt::UserRole, id);
    m_table->setItem(row, ColName, nameItem);

    auto *urlItem = new QTableWidgetItem(engine.value(QStringLiteral("url")).toString());
    urlItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    m_table->setItem(row, ColUrl, urlItem);

    auto *catItem = new QTableWidgetItem(
        engine.value(QStringLiteral("categories")).toStringList().join(QStringLiteral(", ")));
    catItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    m_table->setItem(row, ColCategories, catItem);

    auto *resultsItem = new QTableWidgetItem(QString::number(engine.value(QStringLiteral("resultCount")).toInt()));
    resultsItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    resultsItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_table->setItem(row, ColResults, resultsItem);

    applyRowEnabledStyle(row, enabled);
}

void EngineSettingsDialog::applyRowEnabledStyle(int row, bool enabled)
{
    if (row < 0) {
        return;
    }
    // Habilitado: color por defecto del tema. Deshabilitado: color de
    // texto del grupo Disabled de la paleta (nunca un gris fijo).
    const QColor disabledText = m_table->palette().color(QPalette::Disabled, QPalette::Text);
    for (int col = ColName; col < ColCount; ++col) {
        if (QTableWidgetItem *item = m_table->item(row, col)) {
            if (enabled) {
                item->setForeground(QBrush());
            } else {
                item->setForeground(disabledText);
            }
        }
    }
}

int EngineSettingsDialog::rowForEngine(const QString &engineId) const
{
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (engineIdAtRow(row) == engineId) {
            return row;
        }
    }
    return -1;
}

QString EngineSettingsDialog::engineIdAtRow(int row) const
{
    if (row < 0 || row >= m_table->rowCount()) {
        return {};
    }
    if (QTableWidgetItem *item = m_table->item(row, ColEnabled)) {
        return item->data(Qt::UserRole).toString();
    }
    return {};
}

bool EngineSettingsDialog::hasEngine(const QString &engineId) const
{
    return rowForEngine(engineId) >= 0;
}

bool EngineSettingsDialog::stagedEngineEnabled(const QString &engineId, bool *found) const
{
    const int row = rowForEngine(engineId);
    if (found) {
        *found = row >= 0;
    }
    if (row < 0) {
        return false;
    }
    const QTableWidgetItem *item = m_table->item(row, ColEnabled);
    return item && item->checkState() == Qt::Checked;
}

bool EngineSettingsDialog::setEngineStagedEnabled(const QString &engineId, bool enabled)
{
    const int row = rowForEngine(engineId);
    if (row < 0) {
        return false;
    }
    QTableWidgetItem *item = m_table->item(row, ColEnabled);
    if (!item) {
        return false;
    }
    item->setCheckState(enabled ? Qt::Checked : Qt::Unchecked); // itemChanged -> rebuildPending()
    return true;
}

bool EngineSettingsDialog::stageRemoveEngine(const QString &engineId)
{
    const int row = rowForEngine(engineId);
    if (row < 0) {
        return false;
    }

    const int installIdx = m_pendingInstallIds.indexOf(engineId);
    if (installIdx >= 0) {
        // Plugin aún no instalado: basta con cancelar su alta pendiente.
        m_pendingInstalls.removeAt(installIdx);
        m_pendingInstallIds.removeAt(installIdx);
    } else {
        if (!m_snapshot.contains(engineId)) {
            return false;
        }
        m_pendingRemovals.insert(engineId);
    }

    m_rebuilding = true;
    m_table->removeRow(row);
    m_rebuilding = false;
    rebuildPending();
    return true;
}

void EngineSettingsDialog::rebuildPending()
{
    m_pendingEnabled.clear();
    m_pendingNewEnabled.clear();

    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QString id = engineIdAtRow(row);
        if (id.isEmpty()) {
            continue;
        }
        bool found = false;
        const bool checked = stagedEngineEnabled(id, &found);
        if (m_snapshot.contains(id)) {
            if (checked != m_snapshot.value(id).value(QStringLiteral("enabled")).toBool()) {
                m_pendingEnabled.insert(id, checked);
            }
        } else if (m_pendingInstallIds.contains(id)) {
            m_pendingNewEnabled.insert(id, checked);
        }
    }
    updatePendingState();
}

bool EngineSettingsDialog::hasPendingChanges() const
{
    return !m_pendingEnabled.isEmpty() || !m_pendingRemovals.isEmpty() || !m_pendingInstalls.isEmpty();
}

void EngineSettingsDialog::updatePendingState()
{
    if (QAbstractButton *applyButton = m_buttonBox->button(QDialogButtonBox::Apply)) {
        applyButton->setEnabled(hasPendingChanges());
    }

    if (!hasPendingChanges()) {
        m_summaryLabel->setText(QStringLiteral("Sin cambios pendientes."));
        return;
    }
    QStringList parts;
    if (!m_pendingEnabled.isEmpty()) {
        parts << QStringLiteral("%1 de activación").arg(m_pendingEnabled.size());
    }
    if (!m_pendingRemovals.isEmpty()) {
        parts << QStringLiteral("%1 eliminaciones").arg(m_pendingRemovals.size());
    }
    if (!m_pendingInstalls.isEmpty()) {
        parts << QStringLiteral("%1 nuevos").arg(m_pendingInstalls.size());
    }
    m_summaryLabel->setText(QStringLiteral("Cambios pendientes: %1. Se aplicarán al pulsar «Aplicar» o «Aceptar».")
                                .arg(parts.join(QStringLiteral(", "))));
}

void EngineSettingsDialog::clearPendingChanges()
{
    m_pendingEnabled.clear();
    m_pendingNewEnabled.clear();
    m_pendingRemovals.clear();
    m_pendingInstalls.clear();
    m_pendingInstallIds.clear();
}

void EngineSettingsDialog::commitChanges()
{
    if (!hasPendingChanges()) {
        return;
    }

    QStringList failures;

    // 1. Altas: instala los plugins y recarga las capacidades.
    for (const QString &path : m_pendingInstalls) {
        if (!m_backend->installPluginFromFile(path)) {
            failures << QFileInfo(path).fileName();
        }
    }

    // 2. Bajas.
    for (const QString &id : m_pendingRemovals) {
        m_backend->removeEngine(id);
    }

    // 3. Cambios de activación en motores existentes.
    for (auto it = m_pendingEnabled.constBegin(); it != m_pendingEnabled.constEnd(); ++it) {
        m_backend->setEngineEnabled(it.key(), it.value());
    }

    // 4. Motores recién instalados que el usuario dejó desmarcados.
    for (auto it = m_pendingNewEnabled.constBegin(); it != m_pendingNewEnabled.constEnd(); ++it) {
        if (!it.value()) {
            m_backend->setEngineEnabled(it.key(), false);
        }
    }

    clearPendingChanges();
    reloadTable();
    updatePendingState();

    if (!failures.isEmpty()) {
        KMessageBox::error(this,
                           QStringLiteral("No se pudieron instalar estos motores: %1").arg(failures.join(QStringLiteral(", "))));
    }
}

void EngineSettingsDialog::setAllRowsEnabled(bool enabled)
{
    m_rebuilding = true;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QString id = engineIdAtRow(row);
        if (enabled && id == QLatin1String(JackettId)) {
            continue; // igual que setAllEnginesEnabled() en el backend
        }
        if (QTableWidgetItem *item = m_table->item(row, ColEnabled)) {
            item->setCheckState(enabled ? Qt::Checked : Qt::Unchecked);
            applyRowEnabledStyle(row, enabled);
        }
    }
    m_rebuilding = false;
    rebuildPending();
}

void EngineSettingsDialog::onAddEngine()
{
    const QString path = QFileDialog::getOpenFileName(this,
                                                      QStringLiteral("Añadir motor de búsqueda"),
                                                      QString(),
                                                      QStringLiteral("Plugins de Python (*.py)"));
    if (path.isEmpty()) {
        return;
    }

    const QFileInfo fi(path);
    if (!fi.exists() || fi.suffix().compare(QStringLiteral("py"), Qt::CaseInsensitive) != 0) {
        KMessageBox::error(this, QStringLiteral("Selecciona un archivo de plugin válido (.py)."));
        return;
    }

    const QString id = fi.baseName();

    if (hasEngine(id) || m_pendingInstallIds.contains(id)) {
        KMessageBox::information(this,
                                 QStringLiteral("Ya existe un motor llamado «%1» en la lista.").arg(id),
                                 QStringLiteral("Motor ya añadido"));
        return;
    }

    if (m_pendingRemovals.contains(id)) {
        // Lo había marcado para eliminar: se cancela la eliminación.
        m_pendingRemovals.remove(id);
        appendEngineRow(m_snapshot.value(id), false);
        rebuildPending();
        return;
    }

    QVariantMap engine;
    engine.insert(QStringLiteral("id"), id);
    engine.insert(QStringLiteral("name"), id);
    engine.insert(QStringLiteral("enabled"), true);
    engine.insert(QStringLiteral("resultCount"), 0);
    appendEngineRow(engine, true);

    m_pendingInstalls.append(fi.absoluteFilePath());
    m_pendingInstallIds.append(id);
    m_table->selectRow(m_table->rowCount() - 1);
    rebuildPending();
}

void EngineSettingsDialog::onRemoveCurrentEngine()
{
    const int row = m_table->currentRow();
    if (row < 0) {
        return;
    }
    const QString id = engineIdAtRow(row);
    if (id.isEmpty()) {
        return;
    }

    if (m_pendingInstallIds.contains(id)) {
        stageRemoveEngine(id); // alta pendiente: sin confirmación
        return;
    }

    const QString name = m_table->item(row, ColName) ? m_table->item(row, ColName)->text() : id;
    const int answer = KMessageBox::warningTwoActions(
        this,
        QStringLiteral("¿Eliminar el motor «%1»?\n\nSe borrará su archivo de plugin al aplicar "
                       "los cambios. Podrás recuperarlo con «Restaurar predeterminados».")
            .arg(name),
        QStringLiteral("Eliminar motor"),
        KStandardGuiItem::del(),
        KStandardGuiItem::cancel());
    if (answer == KMessageBox::PrimaryAction) {
        stageRemoveEngine(id);
    }
}

void EngineSettingsDialog::onEnableAll()
{
    setAllRowsEnabled(true);
}

void EngineSettingsDialog::onDisableAll()
{
    setAllRowsEnabled(false);
}

void EngineSettingsDialog::onRestoreDefaults()
{
    const QString text = hasPendingChanges()
        ? QStringLiteral("Se restaurarán los motores predeterminados instalados con la aplicación "
                         "y se descartarán los cambios pendientes del diálogo.\n\n¿Continuar?")
        : QStringLiteral("Se restaurarán los motores predeterminados instalados con la aplicación,\n"
                         "incluidos los que hayas eliminado. ¿Continuar?");
    const int answer = KMessageBox::warningTwoActions(
        this,
        text,
        QStringLiteral("Restaurar predeterminados"),
        KGuiItem(QStringLiteral("Restaurar predeterminados"),
                 QIcon::fromTheme(QStringLiteral("document-revert"))),
        KStandardGuiItem::cancel());
    if (answer != KMessageBox::PrimaryAction) {
        return;
    }
    clearPendingChanges();
    m_backend->restoreDefaultEngines();
    reloadTable();
    updatePendingState();
}

void EngineSettingsDialog::onUpdateEngines()
{
    commitChanges(); // primero lo pendiente, luego se actualiza
    m_backend->updateEngines();
}
