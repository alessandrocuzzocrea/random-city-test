print("==base/main.lua==")
print("hello from LUA!!")

-- asd
game.createResource("currency", 100)
game.createResource("gold", 10)
game.createResource("diamond", 1)

game.setTerrainSize(1024)

game.placeBuilding("house_1", 507, 507)
game.placeBuilding("house_2", 519, 519)

-- one family of four living in house_1
local house_one_id = game.buildings()[1].id
local family_id = game.createGroup(house_one_id)

for i = 0, 3 do
    game.spawnAgent("person", 509 + i * 2, 503, family_id)
end

-- -- stress test
-- game.setTerrainSize(2048)
-- for x = 0, 31 do
--     for z = 0, 31 do
--         game.placeBuilding("house_1", x * 10, z * 10)
--     end
-- end
