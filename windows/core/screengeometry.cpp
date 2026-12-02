#include "screengeometry.h"

#include <algorithm>

namespace ScreenGeometry {

// Swift's min and max, which keep the first argument on a tie.
static double clamp(double value, double low, double high)
{
    const double raised = low >= value ? low : value;
    return high < raised ? high : raised;
}

std::optional<QPointF> nearestPoint(const QPointF &point, const QList<QRectF> &rects)
{
    std::optional<QPointF> best;
    double bestDistance = 0;
    for (const QRectF &rect : rects) {
        if (!(rect.width() >= 1 && rect.height() >= 1))
            continue;
        const QPointF candidate(clamp(point.x(), rect.x(), rect.x() + rect.width() - 1),
                                clamp(point.y(), rect.y(), rect.y() + rect.height() - 1));
        const double dx = candidate.x() - point.x();
        const double dy = candidate.y() - point.y();
        const double distance = dx * dx + dy * dy;
        if (!best || distance < bestDistance) {
            best = candidate;
            bestDistance = distance;
        }
    }
    return best;
}

} // namespace ScreenGeometry
