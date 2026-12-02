#pragma once

#include <QString>
#include <optional>

// Editor times: "m:ss", "m:ss.f" or plain seconds; a comma works as the decimal mark too.
namespace Clock {

// Swift's number parsing, except hexadecimal ("0x10"), which is refused here.
std::optional<double> seconds(const QString &text);
// Milliseconds survive, so a field shown and committed unchanged never moves a marker.
QString text(double seconds);

} // namespace Clock
