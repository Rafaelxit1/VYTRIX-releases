#include "TrayController.h"

#include <QAction>
#include <QMenu>
#include <QSystemTrayIcon>

TrayController::TrayController(const QIcon &icon, QObject *parent)
    : QObject(parent)
{
    m_tray = new QSystemTrayIcon(icon, this);
    m_tray->setToolTip(QStringLiteral("VYTRIX"));

    m_menu = new QMenu();
    QAction *open = m_menu->addAction(QStringLiteral("Abrir VYTRIX"));
    m_menu->addSeparator();
    QAction *quit = m_menu->addAction(QStringLiteral("Sair"));
    connect(open, &QAction::triggered, this, &TrayController::showRequested);
    connect(quit, &QAction::triggered, this, &TrayController::quitRequested);
    m_tray->setContextMenu(m_menu);

    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
            emit showRequested();
    });

    m_tray->show();
}

TrayController::~TrayController()
{
    if (m_tray)
        m_tray->hide();
    delete m_menu;
}

void TrayController::notifyHidden()
{
    if (m_notified || !m_tray || !m_tray->isVisible())
        return;
    m_notified = true;
    m_tray->showMessage(QStringLiteral("VYTRIX"),
                        QStringLiteral("O VYTRIX continua em execução nos ícones ocultos. Clica no ícone para abrir."),
                        QSystemTrayIcon::Information, 4000);
}
