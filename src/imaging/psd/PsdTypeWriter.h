#pragma once
#include "core/Document.h"
#include <QByteArray>

namespace compositor::imaging {
// PSD TySh payload, including internal alignment but without the tagged-block header.
// Supply the source layer (prior to baking transforms), its PSD pixel extents,
// and the zero-based index among the text layers in record order.
QByteArray photoshopTypeData(const Layer& layer, double dpi, int left, int top, int right, int bottom, int textIndex=0);
}
