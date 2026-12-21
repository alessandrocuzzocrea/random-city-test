#include "automation/ui_registry.h"

void UiAutomationRegistry::clear()
{
    items.clear();
}

void UiAutomationRegistry::record(
    const std::string& label,
    float min_x,
    float min_y,
    float max_x,
    float max_y,
    bool checked,
    bool enabled
)
{
    UiItemRecord item;
    item.label = label;
    item.x = min_x;
    item.y = min_y;
    item.width = max_x - min_x;
    item.height = max_y - min_y;
    item.checked = checked;
    item.enabled = enabled;

    for (UiItemRecord& existing : items) {
        if (existing.label == label) {
            existing = item;
            return;
        }
    }

    items.push_back(item);
}

const UiItemRecord* UiAutomationRegistry::find(const std::string& label) const
{
    for (const UiItemRecord& item : items) {
        if (item.label == label && item.width > 0.0f && item.height > 0.0f) {
            return &item;
        }
    }

    return nullptr;
}
