#pragma once

#include <imgui.h>

#include "automation/ui_registry.h"

inline void record_menu_item(
    UiAutomationRegistry& registry,
    const char* label,
    bool checked,
    bool enabled
)
{
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    registry.record(label, min.x, min.y, max.x, max.y, checked, enabled);
}
