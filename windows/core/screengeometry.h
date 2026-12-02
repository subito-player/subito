#pragma once

#include <QList>
#include <QPointF>
#include <QRectF>
#include <optional>

namespace ScreenGeometry {

// Far edges are exclusive: x == left + width already belongs to the screen on the right.
std::optional<QPointF> nearestPoint(const QPointF &point, const QList<QRectF> &rects);

} // namespace ScreenGeometry
