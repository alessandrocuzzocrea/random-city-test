local floor_types = {
    "Empty",
    "Office",
    "Restaurant",
    "Shop",
    "Service",
}

local floors = {}

for level = 1, 10 do
    floors[level] = {
        level = level,
        type = "Empty",
        allowed_types = floor_types,
    }
end

return {
    display_name = "Commercial Building",
    footprint = {
      width = 10,
      depth = 10
    },
    construction_cost = 600,
    total_no_occupancy = 0,
    required_employees = 1,
    empty_upkeep = 20,
    inputs = {
      electricity = 25,
      water = 15,
    },
    outputs = {
      sewage = 10,
      garbage = 8,
    },
    noise_pollution = 2,
    air_pollution = 1.5,
    happiness = 4,
    health = 1,
    education = 2,
    entertainment = 4,
    safety = 2,
    attractiveness = 6,
    fire_risk = 3,
    maintenance_level = 4,
    floors = floors,
    floor_types = floor_types,
}
