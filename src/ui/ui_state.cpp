#include "ui/ui_state.h"

#include <cmath>

#include <glm/glm.hpp>

#include "game/building_definitions.h"
#include "gfx/camera.h"
#include "ui/ui_context.h"

float kAgentPickRadius = 0.22f;
float kAgentPickHeight = 1.8f;

bool ray_hits_box(
    const glm::vec3& origin,
    const glm::vec3& direction,
    const glm::vec3& minimum,
    const glm::vec3& maximum,
    float& distance
)
{
    float t_min = 0.0f;
    float t_max = 1.0e30f;

    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(direction[axis]) < 0.000001f) {
            if (origin[axis] < minimum[axis] ||
                origin[axis] > maximum[axis])
            {
                return false;
            }
            continue;
        }

        float t1 = (minimum[axis] - origin[axis]) / direction[axis];
        float t2 = (maximum[axis] - origin[axis]) / direction[axis];

        if (t1 > t2) {
            const float swap = t1;
            t1 = t2;
            t2 = swap;
        }

        if (t1 > t_min) {
            t_min = t1;
        }
        if (t2 < t_max) {
            t_max = t2;
        }
        if (t_min > t_max) {
            return false;
        }
    }

    distance = t_min;
    return true;
}

void apply_camera_movement(Camera& camera, const MoveInput& move, float dt)
{
    const float move_speed = 3.0f;

    camera.moveForward(move.forward * move_speed * dt);
    camera.moveRight(move.right * move_speed * dt);
    camera.moveUp(move.up * move_speed * dt);
}

std::optional<HoverCell> compute_hover(
    const UiContext& ctx,
    const ScreenInput& input
)
{
    if (input.mouse_over_ui) {
        return std::nullopt;
    }

    glm::vec3 ground;
    const bool hit = ctx.camera.intersectGroundPlane(
        input.mouse_x,
        input.mouse_y,
        input.display_w,
        input.display_h,
        ground
    );

    if (!hit) {
        return std::nullopt;
    }

    HoverCell cell;
    cell.x = static_cast<std::int64_t>(
        std::floor(ground.x / ctx.cell_size));
    cell.z = static_cast<std::int64_t>(
        std::floor(ground.z / ctx.cell_size));

    return cell;
}

const Agent* find_hovered_agent(
    const std::vector<Agent>& agents,
    const HoverCell& cell,
    const Camera& camera,
    const ScreenInput& input
)
{
    glm::vec3 origin;
    glm::vec3 direction;

    if (camera.screenRay(
            input.mouse_x,
            input.mouse_y,
            input.display_w,
            input.display_h,
            origin,
            direction))
    {
        const Agent* best = nullptr;
        float best_distance = 0.0f;

        for (const Agent& agent : agents) {
            const glm::vec3 minimum(
                agent.cell_x - kAgentPickRadius,
                0.0f,
                agent.cell_z - kAgentPickRadius
            );
            const glm::vec3 maximum(
                agent.cell_x + kAgentPickRadius,
                kAgentPickHeight,
                agent.cell_z + kAgentPickRadius
            );

            float distance = 0.0f;
            if (!ray_hits_box(origin, direction, minimum, maximum, distance)) {
                continue;
            }

            if (best == nullptr || distance < best_distance) {
                best = &agent;
                best_distance = distance;
            }
        }

        if (best != nullptr) {
            return best;
        }
    }

    const float cell_min_x = static_cast<float>(cell.x);
    const float cell_min_z = static_cast<float>(cell.z);

    for (const Agent& agent : agents) {
        if (cell_min_x < agent.cell_x + kAgentPickRadius &&
            cell_min_x + 1.0f > agent.cell_x - kAgentPickRadius &&
            cell_min_z < agent.cell_z + kAgentPickRadius &&
            cell_min_z + 1.0f > agent.cell_z - kAgentPickRadius)
        {
            return &agent;
        }
    }

    return nullptr;
}

std::optional<std::size_t> find_building_at(
    const std::vector<BuildingPlacement>& placements,
    const BuildingDefinitions& definitions,
    const HoverCell& cell
)
{
    for (std::size_t i = 0; i < placements.size(); ++i) {
        const BuildingPlacement& placement = placements[i];
        const BuildingDefinition* definition =
            definitions.find(placement.name);

        if (!definition) {
            continue;
        }

        const std::int64_t building_x =
            static_cast<std::int64_t>(placement.cell_x);
        const std::int64_t building_z =
            static_cast<std::int64_t>(placement.cell_z);

        if (cell.x >= building_x &&
            cell.x < building_x + definition->width_m &&
            cell.z >= building_z &&
            cell.z < building_z + definition->depth_m)
        {
            return i;
        }
    }

    return std::nullopt;
}

Selection pick_selection(
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    const Camera& camera,
    const ScreenInput& input,
    const HoverCell& hover
)
{
    const Agent* agent = find_hovered_agent(
        game_state.agents(), hover, camera, input);

    if (agent != nullptr) {
        const std::size_t index = static_cast<std::size_t>(
            agent - game_state.agents().data());
        return Selection{ SelectionKind::Agent, index, 0, 0 };
    }

    const std::optional<std::size_t> building = find_building_at(
        game_state.buildingPlacements(), definitions, hover);

    if (building.has_value()) {
        return Selection{ SelectionKind::Building, *building, 0, 0 };
    }

    return Selection{ SelectionKind::Terrain, 0, hover.x, hover.z };
}

void GroundState::on_update(float dt, const ScreenInput& input)
{
    apply_camera_movement(ctx.camera, input.move, dt);
}
