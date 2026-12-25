#include "NotificationCenter.h"

void NotificationCenter::post(const QString &type, const QString &title, const QString &message)
{
    emit posted(type, title, message);
}
