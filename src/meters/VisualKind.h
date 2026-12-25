#pragma once
#include <string_view>

namespace argos {
enum class VisualKind { None, Card, Graph, Arc };

inline VisualKind SelectVisual(std::string_view type) {
    if (type == "Arc" || type == "Radial" || type == "Ring") return VisualKind::Arc;
    if (type == "Graph" || type == "Sparkline") return VisualKind::Graph;
    if (type == "RoundRect") return VisualKind::Card;
    return VisualKind::None;
}
}
