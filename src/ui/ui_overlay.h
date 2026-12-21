#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "ui/ui_state.h"

class BuildingDefinitions;
class GameState;
struct Agent;

void draw_hover_label(
    const HoverCell& cell,
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    const Agent* hovered_agent
);

void draw_axis_labels(
    const glm::mat4& view_projection,
    const glm::vec3& x_position,
    const glm::vec3& y_position,
    const glm::vec3& z_position
);

void draw_building_status_labels(
    const glm::mat4& view_projection,
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    std::uint32_t terrain_cells
);

void draw_name_labels(
    const glm::mat4& view_projection,
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    std::uint32_t terrain_cells
);

void draw_street_preview(
    const glm::mat4& view_projection,
    const StreetPreview* preview,
    std::uint32_t terrain_cells
);
