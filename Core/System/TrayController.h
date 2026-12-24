#pragma once

#include <QIcon>
#include <QObject>

class QMenu;
class QSystemTrayIcon;

// Ícone na bandeja do sistema ("ícones ocultos" do Windows).
// Clicar no ícone abre o VYTRIX; o menu tem "Abrir" e "Sair".
class TrayController : public QObject
{
    Q_OBJECT
public:
    explicit TrayController(const QIcon &icon, QObject *parent = nullptr);
    ~TrayController() override;

    // Mostra um aviso (só na primeira vez em cada sessão) a dizer onde o VYTRIX ficou.
    Q_INVOKABLE void notifyHidden();

signals:
    void showRequested();
    void quitRequested();

private:
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_menu = nullptr;
    bool m_notified = false;
};
