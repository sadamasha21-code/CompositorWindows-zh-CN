#pragma once
#include "core/Document.h"
#include <QStringList>

namespace compositor::imaging {
// Save a copy. Does not change the open project, including on cancel or error.
// Throws on failure. Non-fatal fidelity warnings are reported after commit.
QStringList writeLayeredPsd(const Document& doc, const QString& path,
                           const std::function<bool()>& cancelled = {});
}
