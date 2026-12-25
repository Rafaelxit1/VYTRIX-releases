#pragma once

#include <QLocalServer>
#include <QObject>

// Garante uma única instância. Se o VYTRIX já estiver a correr (por exemplo escondido
// na bandeja), a segunda execução pede à primeira para mostrar a janela e termina.
class SingleInstance : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstance(QObject *parent = nullptr) : QObject(parent) {}

    // true se já existia outra instância (e foi avisada).
    bool activateExisting();
    // Passa a ser a instância principal.
    void listen();
    bool requestQuitExisting();
    bool otherInstanceRunning();

signals:
    void showRequested();
    void quitRequested();

private:
    QLocalServer m_server;
};
