print("==base/main.lua==")
print("hello from LUA!!")

-- asd
game.createResource("currency", 20000)
game.createResource("uranium", 88)
game.createResource("coal", 500)

-- flow resources
game.createResource("electricity", 100, true)
game.createResource("water", 100, true)

game.setTerrainSize(256)

game.placeBuilding("house_1", 5, 5)
game.placeBuilding("house_2", 16, 7)
game.placeBuilding("power_plan_1", -10, 5)
game.placeBuilding("coal_mine", -30, -10)

-- one family of four living in house_1
local house_one_id = game.buildings()[1].id
local family_id = game.createGroup(house_one_id)

for i = 0, 3 do
    game.spawnAgent("person", -3 + i * 2, -9, family_id)
end

-- -- stress test
-- game.setTerrainSize(2048)
-- for x = 0, 31 do
--     for z = 0, 31 do
--         game.placeBuilding("house_1", x * 10, z * 10)
--     end
-- end
