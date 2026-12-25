#pragma once

#include <QString>

// Registo de mensagens em ficheiro (%LOCALAPPDATA%/VYTRIX/VYTRIX/logs).
namespace Logger {

void init();
QString logFilePath();

} // namespace Logger
