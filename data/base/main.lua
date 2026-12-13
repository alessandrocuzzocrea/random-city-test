print("==base/main.lua==")
print("hello from LUA!!")

-- asd
game.createResource("currency", 100)
game.createResource("gold", 10)
game.createResource("diamond", 1)

game.setTerrainSize(1024)

game.placeBuilding("house_1", 8, 8)
game.placeBuilding("house_2", 20, 20)

-- -- stress test
-- game.setTerrainSize(2048)
-- for x = 0, 31 do
--     for z = 0, 31 do
--         game.placeBuilding("house_1", x * 10, z * 10)
--     end
-- end
