#pragma once

#include <QObject>

// Integração com o DWM do Windows 11: Acrylic, cantos redondos, barra escura.
class WindowEffects : public QObject
{
    Q_OBJECT
public:
    explicit WindowEffects(QObject *parent = nullptr) : QObject(parent) {}

    // Devolve true se o Acrylic ficou realmente ativo (Windows 11 22H2+).
    Q_INVOKABLE bool apply(QObject *window, bool acrylic, bool dark);
};
