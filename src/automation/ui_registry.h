#pragma once

#include <string>
#include <vector>

struct UiItemRecord {
    std::string label;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    bool checked = false;
    bool enabled = true;
};

class UiAutomationRegistry {
public:
    void clear();
    void record(
        const std::string& label,
        float min_x,
        float min_y,
        float max_x,
        float max_y,
        bool checked,
        bool enabled
    );
    const UiItemRecord* find(const std::string& label) const;

private:
    std::vector<UiItemRecord> items;
};
