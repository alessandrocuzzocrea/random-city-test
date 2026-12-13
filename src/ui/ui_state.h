#pragma once

#include <cstdint>
#include <optional>

#include "fsm/state_machine.h"
#include "ui/screen_input.h"

class Camera;
struct BuildingDefinition;
struct BuildingPlacement;
struct UiContext;

enum class StateKind { Explore, Looking, Placing, Console };

struct HoverCell {
    std::int64_t x = 0;
    std::int64_t z = 0;
};

class UiState : public State {
public:
    explicit UiState(UiContext& context) : ctx(context) {}

    virtual StateKind kind() const = 0;
    virtual void on_update(float, const ScreenInput&) {}
    virtual void on_cancel() {}
    virtual void on_space_pressed() {}
    virtual void on_mouse_look_begin() {}
    virtual void on_mouse_look_end() {}
    virtual void on_mouse_motion(float, float) {}
    virtual std::optional<HoverCell> hover() const { return std::nullopt; }
    virtual const BuildingPlacement* preview() const { return nullptr; }
    virtual const BuildingDefinition* placing() const { return nullptr; }

protected:
    UiContext& ctx;
};

class GroundState : public UiState {
public:
    using UiState::UiState;

    void on_update(float dt, const ScreenInput& input) override;
    void on_space_pressed() override;
};

void apply_camera_movement(Camera& camera, const MoveInput& move, float dt);
std::optional<HoverCell> compute_hover(
    const UiContext& ctx,
    const ScreenInput& input
);
