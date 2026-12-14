print("==base/main.lua==")
print("hello from LUA!!")

-- asd
game.createResource("currency", 100)
game.createResource("gold", 10)
game.createResource("diamond", 1)

game.setTerrainSize(1024)

game.placeBuilding("house_1", 8, 8)
game.placeBuilding("house_2", 20, 20)

-- a few people wandering in front of house_1
for i = 0, 5 do
    game.spawnAgent("person", 10 + i * 2, 4)
end

-- -- stress test
-- game.setTerrainSize(2048)
-- for x = 0, 31 do
--     for z = 0, 31 do
--         game.placeBuilding("house_1", x * 10, z * 10)
--     end
-- end
