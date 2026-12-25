#pragma once

#include <QObject>

#include "AppSettings.h"
#include "NotificationCenter.h"
#include "Optimization.h"
#include "OptimizationModel.h"
#include "System/WindowEffects.h"

// VYTRIX CORE: núcleo único que liga todas as funcionalidades.
// Fase 01: otimizações, notificações, definições, registo de erros.
// Fases seguintes: permissões/serviço admin, restauros, base de dados, operações concorrentes.
class VytrixCore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString iconFont READ iconFont CONSTANT)
    Q_PROPERTY(bool quitting READ quitting NOTIFY quittingChanged)
    Q_PROPERTY(bool isAdmin READ isAdmin CONSTANT)
    Q_PROPERTY(bool startHidden READ startHidden CONSTANT)

public:
    explicit VytrixCore(QObject *parent = nullptr);

    QString version() const;
    QString iconFont() const;
    bool quitting() const { return m_quitting; }
    bool startHidden() const { return m_startHidden; }
    void setStartHidden(bool v) { m_startHidden = v; }  // arrancou com --tray (iniciar com o Windows, minimizado)

    // Fecha o VYTRIX por completo (ignora o "minimizar para a bandeja").
    Q_INVOKABLE void quit();

    // Administrador só quando necessário (tweaks do sistema).
    bool isAdmin() const;
    Q_INVOKABLE void restartAsAdmin();

    // O Core fica dono da otimização.
    void registerOptimization(Optimization *opt);

    AppSettings *settings() { return &m_settings; }
    NotificationCenter *notifications() { return &m_notifications; }
    OptimizationModel *optimizations() { return &m_optimizations; }
    WindowEffects *windowEffects() { return &m_windowEffects; }

signals:
    void quittingChanged();

private:
    bool m_quitting = false;
    bool m_startHidden = false;
    AppSettings m_settings;
    NotificationCenter m_notifications;
    OptimizationModel m_optimizations;
    WindowEffects m_windowEffects;
};
