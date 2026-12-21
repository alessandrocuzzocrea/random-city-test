#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "fsm/state_machine.h"
#include "game/game_state.h"
#include "ui/screen_input.h"

class BuildingDefinitions;
class Camera;
struct BuildingDefinition;
struct BuildingPlacement;
struct UiContext;

enum class StateKind { Explore, Placing, Console, StreetPlacing, Bulldozing };

struct HoverCell {
    std::int64_t x = 0;
    std::int64_t z = 0;
};

struct StreetPreview {
    std::vector<HoverCell> cells;
    bool valid = false;
};

enum class SelectionKind { None, Agent, Building, Terrain };

struct Selection {
    SelectionKind kind = SelectionKind::None;
    std::size_t index = 0;      // index into agents() or buildingPlacements()
    std::int64_t cell_x = 0;    // terrain selection
    std::int64_t cell_z = 0;
};

// First building placement whose footprint contains `cell`, if any.
std::optional<std::size_t> find_building_at(
    const std::vector<BuildingPlacement>& placements,
    const BuildingDefinitions& definitions,
    const HoverCell& cell
);

// Agent under the cursor, else building covering `hover`, else `hover` itself.
Selection pick_selection(
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    const Camera& camera,
    const ScreenInput& input,
    const HoverCell& hover,
    std::uint32_t terrain_cells
);

class UiState : public State {
public:
    explicit UiState(UiContext& context) : ctx(context) {}

    virtual StateKind kind() const = 0;
    virtual void on_update(float, const ScreenInput&) {}
    virtual void on_cancel() {}
    virtual std::optional<HoverCell> hover() const { return std::nullopt; }
    virtual const BuildingPlacement* preview() const { return nullptr; }
    virtual const StreetPreview* street_preview() const { return nullptr; }
    virtual const BuildingDefinition* placing() const { return nullptr; }

protected:
    UiContext& ctx;
};

std::optional<HoverCell> compute_hover(
    const UiContext& ctx,
    const ScreenInput& input
);

const Agent* find_hovered_agent(
    const std::vector<Agent>& agents,
    const HoverCell& cell,
    const Camera& camera,
    const ScreenInput& input,
    std::uint32_t terrain_cells
);
