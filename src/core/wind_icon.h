#pragma once

#include <QString>

namespace aiomon::core {

// Atlas columns: grades 0..17, then unavailable. Rows: N clockwise through
// NNW, calm (none), variable (vrb), then unavailable. Every cell is ring-centred.
inline constexpr int WindIconCellSize = 96;
inline constexpr int WindIconColumns = 19;
inline constexpr int WindIconRows = 19;
inline constexpr int WindIconUnknown = 18;

struct WindIconCell {
    int column = WindIconUnknown;
    int row = WindIconUnknown;
};

// Ranges use the upper grade; invalid/out-of-range values are never clamped.
WindIconCell windIconCell(const QString &compass, const QString &power);

} // namespace aiomon::core
