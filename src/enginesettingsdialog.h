/*
 * SPDX-FileCopyrightText: 2026 Cesar <yugurta@gmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <QDialog>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

class TorrentSearchBackend;
class QDialogButtonBox;
class QLabel;
class QPushButton;
class QTableWidget;

/**
 * Diálogo de configuración de motores de búsqueda, siguiendo el patrón
 * habitual de las aplicaciones KDE (KConfigDialog): los cambios se
 * preparan en una lista de pendientes y solo se hacen efectivos al
 * pulsar Aplicar o Aceptar. Cancelar descarta todo sin tocar el backend.
 *
 * La barra lateral de la ventana principal solo sirve para *filtrar*
 * resultados por motor; la gestión (añadir, habilitar/deshabilitar
 * y eliminar) vive aquí.
 */
class EngineSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit EngineSettingsDialog(TorrentSearchBackend *backend, QWidget *parent = nullptr);

    bool hasPendingChanges() const;
    void commitChanges();

    // API de preparación de cambios (sin confirmaciones: la UI confirma
    // antes de llamar a stageRemoveEngine()).
    bool setEngineStagedEnabled(const QString &engineId, bool enabled);
    bool stageRemoveEngine(const QString &engineId);
    bool stagedEngineEnabled(const QString &engineId, bool *found = nullptr) const;
    bool hasEngine(const QString &engineId) const;

private Q_SLOTS:
    void onAddEngine();
    void onRemoveCurrentEngine();
    void onEnableAll();
    void onDisableAll();
    void onRestoreDefaults();
    void onUpdateEngines();

private:
    void buildUi();
    void reloadTable();
    void appendEngineRow(const QVariantMap &engine, bool isNewEngine);
    void applyRowEnabledStyle(int row, bool enabled);
    int rowForEngine(const QString &engineId) const;
    QString engineIdAtRow(int row) const;
    void rebuildPending();
    void updatePendingState();
    void clearPendingChanges();
    void setAllRowsEnabled(bool enabled);

    TorrentSearchBackend *m_backend = nullptr;
    QTableWidget *m_table = nullptr;
    QPushButton *m_removeBtn = nullptr;
    QPushButton *m_updateBtn = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QDialogButtonBox *m_buttonBox = nullptr;

    // Estado tal como estaba al abrir el diálogo (id -> mapa del motor).
    QHash<QString, QVariantMap> m_snapshot;
    // Cambios preparados, aún no aplicados al backend.
    QHash<QString, bool> m_pendingEnabled;
    QHash<QString, bool> m_pendingNewEnabled;
    QSet<QString> m_pendingRemovals;
    QStringList m_pendingInstalls; // rutas de archivo, en orden
    QStringList m_pendingInstallIds; // en paralelo a m_pendingInstalls

    bool m_rebuilding = false;
};
