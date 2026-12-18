#pragma once
#include <QString>
class QApplication;
class QWidget;

namespace compositor::zh {
void initialize(QApplication&);
void localize(QWidget&);
QString text(const QString&);
void writeAudit(const QString& directory);
}
