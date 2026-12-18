#pragma once

#include <QString>

namespace compositor::logging {

void install(QString directory = {});
void trace(const QString& message);
QString logPath();

}
