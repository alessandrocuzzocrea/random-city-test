#include <vector>

#include <sol.hpp>

#include "raylib.h"
#include "raymath.h"

#define RAYGUI_IMPLEMENTATION

#include "raygui.h"

#define GLSL_VERSION 330
#define MAX_LIGHTS  4         // Max dynamic lights supported by shader

#define GRID_SIZE 10
#define TILE_SIZE 1

#define DRAW_WIREFRAME 1

// Light data
typedef struct {
    int type;
    bool enabled;
    Vector3 position;
    Vector3 target;
    Color color;
    float attenuation;

    // Shader locations
    int enabledLoc;
    int typeLoc;
    int positionLoc;
    int targetLoc;
    int colorLoc;
    int attenuationLoc;
} Light;

// Light type
typedef enum {
    LIGHT_DIRECTIONAL = 0,
    LIGHT_POINT
} LightType;

Light CreateLight(int type, Vector3 position, Vector3 target, Color color, Shader shader);
void UpdateLightValues(Shader shader, Light light);

#define SOL_ALL_SAFETIES_ON 1

static Vector2 window_position = { 10, 10 };
static Vector2 window_size = { 200, 400 };
static bool minimized = false;
static bool moving = false;
static bool resizing = false;
static Vector2 scroll;

static Vector2 window2_position = { 250, 10 };
static Vector2 window2_size = { 200, 400 };
static bool minimized2 = false;
static bool moving2 = false;
static bool resizing2 = false;
static Vector2 scroll2;

static std::vector<int> heightmap;
static std::vector<int> ramps;

#define RAYGUI_WINDOWBOX_STATUSBAR_HEIGHT 24
#define RAYGUI_WINDOW_CLOSEBUTTON_SIZE 18

enum RampType { NoRamp, EdgeRamp, CornerRamp, ThreeWayRamp, FourWayRamp };
enum RampDirection { None, North, South, East, West, Northeast, Northwest, Southeast, Southwest };

struct RampInfo {
    RampType type;
    RampDirection direction;
};

RampInfo determineRamp(int size, const std::vector<int>& heights, int x, int y) {
    std::vector<std::pair<int, int>> directions = {
        {-1, 0}, {1, 0}, {0, 1}, {0, -1}, // N, S, E, W
        {-1, -1}, {-1, 1}, {1, -1}, {1, 1} // NW, NE, SW, SE
    };

    int currentHeight = heights[y * size + x];
    int maxDiff = 0;
    RampDirection bestDirection = None;

    // Examine all directions for the steepest ramp
    for (auto& dir : directions) {
        int nx = x + dir.first;
        int ny = y + dir.second;
        if (nx >= 0 && nx < size && ny >= 0 && ny < size) {
            int neighborHeight = heights[ny * size + nx];
            int diff = abs(neighborHeight - currentHeight);
            if (diff > maxDiff) {
                maxDiff = diff;
                bestDirection = static_cast<RampDirection>(&dir - &directions[0] + 1);
            }
        }
    }

    RampType type = NoRamp;
    if (maxDiff > 0) {
        if (bestDirection <= West) {
            type = EdgeRamp;
        }
        else {
            type = CornerRamp;
        }
    }

    return { type, bestDirection };
}

void setupTerrainRamps(int size, const std::vector<int>& heights, std::vector<RampInfo>& ramps) {
    ramps.resize(heights.size());
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            ramps[y * size + x] = determineRamp(size, heights, x, y);
        }
    }
}

static void GuiWindowFloating(Vector2* position, Vector2* size, bool* minimized, bool* moving, bool* resizing, void (*draw_content)(Vector2, Vector2), Vector2 content_size, Vector2* scroll, const char* title) {

    int close_title_size_delta_half = (RAYGUI_WINDOWBOX_STATUSBAR_HEIGHT - RAYGUI_WINDOW_CLOSEBUTTON_SIZE) / 2;

    // window movement and resize input and collision check
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && !*moving && !*resizing) {
        Vector2 mouse_position = GetMousePosition();

        Rectangle title_collision_rect = { position->x, position->y, size->x - (RAYGUI_WINDOW_CLOSEBUTTON_SIZE + close_title_size_delta_half), RAYGUI_WINDOWBOX_STATUSBAR_HEIGHT };
        Rectangle resize_collision_rect = { position->x + size->x - 20, position->y + size->y - 20, 20, 20 };

        if (CheckCollisionPointRec(mouse_position, title_collision_rect)) {
            *moving = true;
        }
        else if (!*minimized && CheckCollisionPointRec(mouse_position, resize_collision_rect)) {
            *resizing = true;
        }
    }

    // window movement and resize update
    if (*moving) {
        Vector2 mouse_delta = GetMouseDelta();
        position->x += mouse_delta.x;
        position->y += mouse_delta.y;

        if (IsMouseButtonReleased(MOUSE_LEFT_BUTTON)) {
            *moving = false;

            // clamp window position keep it inside the application area
            if (position->x < 0) position->x = 0;
            else if (position->x > GetScreenWidth() - size->x) position->x = GetScreenWidth() - size->x;
            if (position->y < 0) position->y = 0;
            else if (position->y > GetScreenHeight()) position->y = GetScreenHeight() - RAYGUI_WINDOWBOX_STATUSBAR_HEIGHT;
        }

    }
    else if (*resizing) {
        Vector2 mouse = GetMousePosition();
        if (mouse.x > position->x)
            size->x = mouse.x - position->x;
        if (mouse.y > position->y)
            size->y = mouse.y - position->y;

        // clamp window size to an arbitrary minimum value and the window size as the maximum
        if (size->x < 100) size->x = 100;
        else if (size->x > GetScreenWidth()) size->x = GetScreenWidth();
        if (size->y < 100) size->y = 100;
        else if (size->y > GetScreenHeight()) size->y = GetScreenHeight();

        if (IsMouseButtonReleased(MOUSE_LEFT_BUTTON)) {
            *resizing = false;
        }
    }

    // window and content drawing with scissor and scroll area
    if (*minimized) {
        Rectangle statusBarRect = {
         position->x,
         position->y,
         size->x,
         RAYGUI_WINDOWBOX_STATUSBAR_HEIGHT
            };
            GuiStatusBar(statusBarRect, title);

            // Calculate positions and dimensions for the close button.
            float closeButtonX = position->x + size->x - RAYGUI_WINDOW_CLOSEBUTTON_SIZE - close_title_size_delta_half;
            float closeButtonY = position->y + close_title_size_delta_half;
            Rectangle closeButtonRect = {
                closeButtonX,
                closeButtonY,
                RAYGUI_WINDOW_CLOSEBUTTON_SIZE,
                RAYGUI_WINDOW_CLOSEBUTTON_SIZE
            };

            if (GuiButton(closeButtonRect, "#120#")) {
                *minimized = false;
            }

    }
    else {
        // Assuming Rectangle is a structure that takes x, y, width, and height.
        *minimized = GuiWindowBox({ position->x, position->y, size->x, size->y }, title);

        // Scissor and draw content within a scroll panel
        if (draw_content != nullptr) {
            Rectangle panelRect = {
                position->x,
                position->y + RAYGUI_WINDOWBOX_STATUSBAR_HEIGHT,
                size->x,
                size->y - RAYGUI_WINDOWBOX_STATUSBAR_HEIGHT
            };
            Rectangle contentRect = {
                position->x,
                position->y,
                content_size.x,
                content_size.y
            };
            Rectangle scissor = { 0 }; // Initialize to zero

            GuiScrollPanel(panelRect, nullptr, contentRect, scroll, &scissor);

            bool requireScissor = size->x < content_size.x || size->y < content_size.y;

            if (requireScissor) {
                BeginScissorMode(scissor.x, scissor.y, scissor.width, scissor.height);
            }

            draw_content(*position, *scroll);

            if (requireScissor) {
                EndScissorMode();
            }
        }

        // Draw the resize button/icon
        GuiDrawIcon(71, position->x + size->x - 20, position->y + size->y - 20, 1, WHITE);

    }
}

static void DrawContent(const Vector2 position, const Vector2 scroll) {
    GuiButton({ position.x + 20 + scroll.x, position.y + 50 + scroll.y, 100, 25 }, "Button 1");
    GuiButton({ position.x + 20 + scroll.x, position.y + 100 + scroll.y, 100, 25 }, "Button 2");
    GuiButton({ position.x + 20 + scroll.x, position.y + 150 + scroll.y, 100, 25 }, "Button 3");
    GuiLabel({ position.x + 20 + scroll.x, position.y + 200 + scroll.y, 250, 25 }, "A Label");
    GuiLabel({ position.x + 20 + scroll.x, position.y + 250 + scroll.y, 250, 25 }, "Another Label");
    GuiLabel({ position.x + 20 + scroll.x, position.y + 300 + scroll.y, 250, 25 }, "Yet Another Label");
}

//void GenerateGridMesh2(int size) 
//{
//    heightmap.reserve(size * size);
//    ramps.reserve(size * size);
//
//    for (int i = 0; i < size * size; ++i) {
//        heightmap.push_back(0);
//        ramps.push_back(0);
//    }
//
//}

//void RecalcRamps(int size)
//{
//    int MinX = 0;
//    int MaxX = size - 1;
//    int MinY = 0;
//    int MaxY = size - 1;
//
//    for (auto it = heightmap.begin(); it != heightmap.end(); ++it) {
//        int index = std::distance(heightmap.begin(), it);
//        int element = heightmap[index];
//
//        if (element == 0)
//        {
//            continue;
//        }
//
//        int CurrX = index % size;
//        int CurrY = index / size;
//
//        // Check all four direct neighbors (right, left, down, up)
//        std::vector<std::pair<int, int>> neighbors = {
//            {CurrX + 1, CurrY}, // right
//            {CurrX - 1, CurrY}, // left
//            {CurrX, CurrY + 1}, // down
//            {CurrX, CurrY - 1}  // up
//        };
//
//        // Process each neighbor
//        for (auto& neighbor : neighbors) {
//            int NeighbourX = neighbor.first;
//            int NeighbourY = neighbor.second;
//
//            // Check if the neighbor is within the bounds of the heightmap
//            if (NeighbourX >= MinX && NeighbourX <= MaxX && NeighbourY >= MinY && NeighbourY <= MaxY) {
//                // Check if there is a height difference that requires a ramp
//                int neighborIndex = NeighbourY * size + NeighbourX;
//                int neighborElement = heightmap[neighborIndex];
//
//                if (neighborElement != element) {
//                    ramps[neighborIndex] = 1;
//                }
//            }
//        }
//    }
//}

//void RecalcRampsStep1(int size)
//{
//    int MinX = 0;
//    int MaxX = size - 1;
//    int MinY = 0;
//    int MaxY = size - 1;
//
//    for (auto it = heightmap.begin(); it != heightmap.end(); ++it) {
//        int index = std::distance(heightmap.begin(), it);
//        int element = heightmap[index];
//
//        if (element == 0)
//        {
//            continue;
//        }
//
//        int CurrX = index % size;
//        int CurrY = index / size;
//
//        // Check all four direct neighbors (right, left, down, up)
//        std::vector<std::pair<int, int>> neighbors = {
//            {CurrX + 1, CurrY}, // right
//            {CurrX - 1, CurrY}, // left
//            {CurrX, CurrY + 1}, // down
//            {CurrX, CurrY - 1}  // up
//        };
//
//        // Process each neighbor
//        for (auto& neighbor : neighbors) {
//            int NeighbourX = neighbor.first;
//            int NeighbourY = neighbor.second;
//
//            // Check if the neighbor is within the bounds of the heightmap
//            if (NeighbourX >= MinX && NeighbourX <= MaxX && NeighbourY >= MinY && NeighbourY <= MaxY) {
//                // Check if there is a height difference that requires a ramp
//                int neighborIndex = NeighbourY * size + NeighbourX;
//                int neighborElement = heightmap[neighborIndex];
//
//                if (neighborElement != element) {
//                    ramps[neighborIndex] = 1;
//                }
//            }
//        }
//    }
//}


//Mesh GenerateGridMesh(int size, float tileSize) {
//    Mesh mesh = { 0 };
//    mesh.vertexCount = size * size;
//    mesh.triangleCount = (size - 1) * (size - 1) * 2;
//
//    // Dynamic allocation of vertices, texture coordinates, indices, and normals
//    mesh.vertices = (float*)malloc(mesh.vertexCount * 3 * sizeof(float)); // 3 floats per vertex (x, y, z)
//    mesh.texcoords = (float*)malloc(mesh.vertexCount * 2 * sizeof(float)); // 2 floats per vertex (u, v)
//    mesh.indices = (unsigned short*)malloc(mesh.triangleCount * 3 * sizeof(unsigned short)); // 3 indices per triangle
//    mesh.normals = (float*)malloc(mesh.vertexCount * 3 * sizeof(float)); // 3 floats per normal (x, y, z)
//
//    for (int z = 0; z < size; z++) {
//        for (int x = 0; x < size; x++) {
//            int index = z * size + x;
//            mesh.vertices[index * 3] = x * tileSize;
//            mesh.vertices[index * 3 + 1] = 0.0f; // Initial height is zero
//            mesh.vertices[index * 3 + 2] = z * tileSize;
//
//            mesh.texcoords[index * 2] = (float)x / (size - 1);
//            mesh.texcoords[index * 2 + 1] = (float)z / (size - 1);
//
//            // Initialize normals pointing up
//            mesh.normals[index * 3] = 0.0f;
//            mesh.normals[index * 3 + 1] = 1.0f;
//            mesh.normals[index * 3 + 2] = 0.0f;
//        }
//    }
//
//    int tri = 0;
//    for (int z = 0; z < size - 1; z++) {
//        for (int x = 0; x < size - 1; x++) {
//            mesh.indices[tri * 3] = z * size + x;
//            mesh.indices[tri * 3 + 1] = (z + 1) * size + x;
//            mesh.indices[tri * 3 + 2] = z * size + (x + 1);
//            tri++;
//
//            mesh.indices[tri * 3] = z * size + (x + 1);
//            mesh.indices[tri * 3 + 1] = (z + 1) * size + x;
//            mesh.indices[tri * 3 + 2] = (z + 1) * size + (x + 1);
//            tri++;
//        }
//    }
//
//    // Upload mesh to GPU (static mesh)
//    UploadMesh(&mesh, false);
//
//    return mesh;
//}

static void CalculateNormals(Mesh* mesh, int gridSize) {
    // Reset all normals to zero
    for (int i = 0; i < mesh->vertexCount * 3; i++) {
        mesh->normals[i] = 0.0f;
    }

    // Calculate normals for each vertex
    for (int z = 0; z < gridSize; z++) {
        for (int x = 0; x < gridSize; x++) {
            int index = z * gridSize + x;

            Vector3 sum = { 0.0f, 0.0f, 0.0f };
            Vector3 center = { mesh->vertices[index * 3], mesh->vertices[index * 3 + 1], mesh->vertices[index * 3 + 2] };

            if (x > 0 && z > 0) {
                Vector3 left = { mesh->vertices[(index - 1) * 3], mesh->vertices[(index - 1) * 3 + 1], mesh->vertices[(index - 1) * 3 + 2] };
                Vector3 up = { mesh->vertices[(index - gridSize) * 3], mesh->vertices[(index - gridSize) * 3 + 1], mesh->vertices[(index - gridSize) * 3 + 2] };
                Vector3 normal = Vector3CrossProduct(Vector3Subtract(up, center), Vector3Subtract(left, center));
                sum = Vector3Add(sum, normal);
            }

            if (x < gridSize - 1 && z > 0) {
                Vector3 right = { mesh->vertices[(index + 1) * 3], mesh->vertices[(index + 1) * 3 + 1], mesh->vertices[(index + 1) * 3 + 2] };
                Vector3 up = { mesh->vertices[(index - gridSize) * 3], mesh->vertices[(index - gridSize) * 3 + 1], mesh->vertices[(index - gridSize) * 3 + 2] };
                Vector3 normal = Vector3CrossProduct(Vector3Subtract(right, center), Vector3Subtract(up, center));
                sum = Vector3Add(sum, normal);
            }

            if (x < gridSize - 1 && z < gridSize - 1) {
                Vector3 right = { mesh->vertices[(index + 1) * 3], mesh->vertices[(index + 1) * 3 + 1], mesh->vertices[(index + 1) * 3 + 2] };
                Vector3 down = { mesh->vertices[(index + gridSize) * 3], mesh->vertices[(index + gridSize) * 3 + 1], mesh->vertices[(index + gridSize) * 3 + 2] };
                Vector3 normal = Vector3CrossProduct(Vector3Subtract(down, center), Vector3Subtract(right, center));
                sum = Vector3Add(sum, normal);
                }

                    if (x > 0 && z < gridSize - 1) {
                        Vector3 left = { mesh->vertices[(index - 1) * 3], mesh->vertices[(index - 1) * 3 + 1], mesh->vertices[(index - 1) * 3 + 2] };
                        Vector3 down = { mesh->vertices[(index + gridSize) * 3], mesh->vertices[(index + gridSize) * 3 + 1], mesh->vertices[(index + gridSize) * 3 + 2] };
                        Vector3 normal = Vector3CrossProduct(Vector3Subtract(left, center), Vector3Subtract(down, center));
                        sum = Vector3Add(sum, normal);
                    }

                sum = Vector3Normalize(sum);
                mesh->normals[index * 3] = sum.x;
                mesh->normals[index * 3 + 1] = sum.y;
                mesh->normals[index * 3 + 2] = sum.z;
            }
        }
    }

static void ModifyTerrainHeight2(int x, int y, int newHeight, int width) {
    int index = y * width + x;
    heightmap[index] = newHeight;
}

static void ModifyTerrainHeight(Mesh* mesh, int x, int z, float heightChange, int gridSize) {
    if (x < 0 || x >= gridSize - 1 || z < 0 || z >= gridSize - 1) {
        return; // Out of bounds check for the grid size
    }

    // Each tile is a square from (x, z) to (x+1, z+1)
    // We need to adjust the heights of the vertices at:
    // (x, z), (x+1, z), (x, z+1), and (x+1, z+1)

    int vertexIndex1 = z * gridSize + x; // Top left vertex of the square
    int vertexIndex2 = z * gridSize + (x + 1); // Top right vertex
    int vertexIndex3 = (z + 1) * gridSize + x; // Bottom left vertex
    int vertexIndex4 = (z + 1) * gridSize + (x + 1); // Bottom right vertex

    // Accessing and modifying y-coordinate, which is index 1 of each vertex's (x, y, z)
    mesh->vertices[vertexIndex1 * 3 + 1] += heightChange;
    mesh->vertices[vertexIndex2 * 3 + 1] += heightChange;
    mesh->vertices[vertexIndex3 * 3 + 1] += heightChange;
    mesh->vertices[vertexIndex4 * 3 + 1] += heightChange;

    // Recalculate normals for the whole mesh
    CalculateNormals(mesh, gridSize);

    // Update the mesh on the GPU if it is dynamic
    UpdateMeshBuffer(*mesh, 0, mesh->vertices, mesh->vertexCount * 3 * sizeof(float), 0);
    UpdateMeshBuffer(*mesh, 2, mesh->normals, mesh->vertexCount * 3 * sizeof(float), 0);
}


static int lightsCount = 0;    // Current amount of created lights

static Light CreateLight(int type, Vector3 position, Vector3 target, Color color, Shader shader)
{
    Light light = { 0 };

    if (lightsCount < MAX_LIGHTS)
    {
        light.enabled = true;
        light.type = type;
        light.position = position;
        light.target = target;
        light.color = color;

        // NOTE: Lighting shader naming must be the provided ones
        light.enabledLoc = GetShaderLocation(shader, TextFormat("lights[%i].enabled", lightsCount));
        light.typeLoc = GetShaderLocation(shader, TextFormat("lights[%i].type", lightsCount));
        light.positionLoc = GetShaderLocation(shader, TextFormat("lights[%i].position", lightsCount));
        light.targetLoc = GetShaderLocation(shader, TextFormat("lights[%i].target", lightsCount));
        light.colorLoc = GetShaderLocation(shader, TextFormat("lights[%i].color", lightsCount));

        UpdateLightValues(shader, light);

        lightsCount++;
    }

    return light;
}

// Send light properties to shader
// NOTE: Light shader locations should be available 
static void UpdateLightValues(Shader shader, Light light)
{
    // Send to shader light enabled state and type
    SetShaderValue(shader, light.enabledLoc, &light.enabled, SHADER_UNIFORM_INT);
    SetShaderValue(shader, light.typeLoc, &light.type, SHADER_UNIFORM_INT);

    // Send to shader light position values
    float position[3] = { light.position.x, light.position.y, light.position.z };
    SetShaderValue(shader, light.positionLoc, position, SHADER_UNIFORM_VEC3);

    // Send to shader light target position values
    float target[3] = { light.target.x, light.target.y, light.target.z };
    SetShaderValue(shader, light.targetLoc, target, SHADER_UNIFORM_VEC3);

    // Send to shader light color values
    float color[4] = { (float)light.color.r / (float)255, (float)light.color.g / (float)255,
                       (float)light.color.b / (float)255, (float)light.color.a / (float)255 };
    SetShaderValue(shader, light.colorLoc, color, SHADER_UNIFORM_VEC4);
}

static Mesh GenerateGridMesh(int size, float tileSize) {
    Mesh mesh = GenMeshPlane(tileSize * (size - 1), tileSize * (size - 1), size - 1, size - 1);
    return mesh;
}

void RaiseSquare(Mesh* mesh, int x, int z, float heightChange, int gridSize) {
    // Ensure the square index is within bounds
    if (x < 0 || x >= gridSize - 1 || z < 0 || z >= gridSize - 1) {
        return; // Square index out of bounds
    }

    // Calculate vertex indices for the four corners of the square
    int topLeftIndex = (z * gridSize + x) * 3 + 1; // +1 to access the y component
    int topRightIndex = (z * gridSize + (x + 1)) * 3 + 1;
    int bottomLeftIndex = ((z + 1) * gridSize + x) * 3 + 1;
    int bottomRightIndex = ((z + 1) * gridSize + (x + 1)) * 3 + 1;

    // Adjust the heights
    mesh->vertices[topLeftIndex] += heightChange;
    mesh->vertices[topRightIndex] += heightChange;
    mesh->vertices[bottomLeftIndex] += heightChange;
    mesh->vertices[bottomRightIndex] += heightChange;

    // Update the mesh to reflect changes
    UploadMesh(mesh, true); // Assuming you are managing the mesh manually
}

int main(int argc, char* argv[])
{
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    lua.script("print('we LUA')");
    lua.script("print(1+1)");
    
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 1280;
    const int screenHeight = 720;

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_WINDOW_HIGHDPI);
    InitWindow(screenWidth, screenHeight, "random-test");

    // Define the camera to look into our 3d world
    Camera camera = { 0 };
    camera.position = { 2.0f, 2.0f, 2.0f }; // Camera position
    camera.target = { 0.0f, 0.0f, 0.0f };     // Camera looking at point
    camera.up = { 0.0f, 1.0f, 0.0f };          // Camera up vector (rotation towards target)
    camera.fovy = 45.0f;                       // Camera field-of-view Y
    camera.projection = CAMERA_PERSPECTIVE;    // Camera mode type

    Model model = LoadModel("resources/suzanne.obj");                   // Load model
    Texture2D texture = LoadTexture("resources/suzanne.png");           // Load model texture
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;    // Set map diffuse texture

    Model ArrowModel = LoadModel("resources/arrow.obj");
    Model CubeModel = LoadModel("resources/cube.obj");
    Model Ramp1Model = LoadModel("resources/ramp1.obj");

    Vector3 position = { 0.0f, 0.0f, 0.0f };                    // Set model position

    // Load basic lighting shader
    Shader shader = LoadShader(TextFormat("resources/lighting.vs", GLSL_VERSION),
        TextFormat("resources/lighting.fs", GLSL_VERSION));
    // Get some required shader locations
    shader.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(shader, "viewPos");
    // NOTE: "matModel" location name is automatically assigned on shader loading, 
    // no need to get the location again if using that uniform name
    //shader.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(shader, "matModel");

    // Ambient light level (some basic lighting)
    int ambientLoc = GetShaderLocation(shader, "ambient");
    float ambientValues[] = { 0.1f, 0.1f, 0.1f, 1.0f };
    SetShaderValue(shader, ambientLoc, ambientValues, SHADER_UNIFORM_VEC4);

    // Assign out lighting shader to model
    model.materials[0].shader = shader;

    // Create lights
    Light lights[MAX_LIGHTS] = {};  // Initialize all elements to zero

    Vector3 pos0 = { 2, 1, 0 };
    Vector3 pos1 = { 2, 1, 2 };
    Vector3 pos2 = { -2, 1, 2 };
    Vector3 pos3 = { 2, 1, -2 };
    Vector3 zeroVec = { 0.0f, 0.0f, 0.0f };  // Manually creating a zero vector

    //lights[0] = CreateLight(LIGHT_DIRECTIONAL, pos1, zeroVec, YELLOW, shader);
    //lights[1] = CreateLight(LIGHT_POINT, pos2, zeroVec, RED, shader);
    //lights[2] = CreateLight(LIGHT_POINT, pos3, zeroVec, GREEN, shader);
    //lights[3] = CreateLight(LIGHT_POINT, pos4, zeroVec, BLUE, shader);
   
    Color lightColor0 = Color{ 255, 255, 255 };
    Color lightColor1 = Color{ 100, 100, 100 };

    lights[0] = CreateLight(LIGHT_DIRECTIONAL, pos0, zeroVec, lightColor0, shader);
    //lights[1] = CreateLight(LIGHT_POINT, pos1, zeroVec, lightColor1, shader);

    BoundingBox bounds = GetMeshBoundingBox(model.meshes[0]);   // Set model bounds

    // NOTE: bounds are calculated from the original size of the model,
    // if model is scaled on drawing, bounds must be also scaled

    bool selected = false;          // Selected object flag

    //Mesh terrainMesh = GenerateGridMesh(GRID_SIZE, TILE_SIZE);
    //GenerateGridMesh2(GRID_SIZE);
    //GenMeshTangents(&terrainMesh);
    //Model terrainModel = LoadModelFromMesh(terrainMesh);


    //ModifyTerrainHeight2(3, 2, 1.0f, GRID_SIZE);
    //ModifyTerrainHeight2(3, 3, 1.0f, GRID_SIZE);
    //ModifyTerrainHeight2(4, 4, 1.0f, GRID_SIZE);
    //RecalcRamps(GRID_SIZE);

    int gridSize = 10;

    Mesh terrainMesh = GenMeshPlane(10.0f, 10.0f, gridSize - 1, gridSize - 1);
    Model terrainModel = LoadModelFromMesh(terrainMesh);

    RaiseSquare(&terrainMesh, 3, 3, 10.0f, gridSize);


    
    
    
    //std::vector<RampInfo> rampsInfos;
    //setupTerrainRamps(GRID_SIZE, heightmap, rampsInfos);

    //terrainModel.materials[0].shader = shader;

    DisableCursor();                // Limit cursor to relative movement inside the window

    SetTargetFPS(60);               // Set our game to run at 60 frames-per-second
    //--------------------------------------------------------------------------------------

    // Main game loop
    while (!WindowShouldClose())    // Detect window close button or ESC key
    {
        // Update
        //----------------------------------------------------------------------------------
        UpdateCamera(&camera, CAMERA_FIRST_PERSON);

        float cameraPos[3] = { camera.position.x, camera.position.y, camera.position.z };
        SetShaderValue(shader, shader.locs[SHADER_LOC_VECTOR_VIEW], cameraPos, SHADER_UNIFORM_VEC3);

        // Select model on mouse click
        //if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        //{
        //    // Check collision between ray and box
        //    if (GetRayCollisionBox(GetScreenToWorldRay(GetMousePosition(), camera), bounds).hit) selected = !selected;
        //    else selected = false;
        //}
        //----------------------------------------------------------------------------------
        for (int i = 0; i < MAX_LIGHTS; i++) UpdateLightValues(shader, lights[i]);

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

        ClearBackground(BLACK);

        BeginMode3D(camera);

        //int width = GRID_SIZE;

//        for (auto it = heightmap.begin(); it != heightmap.end(); ++it) {
//            int index = std::distance(heightmap.begin(), it);
//            int element = heightmap[index];
//
//            int y = index / width;
//            int x = index % width;
//
//            if (ramps[index] != 0)
//            {
//                DrawModel(Ramp1Model, { (float)x, (float)element, (float)y }, 1.0f, RAYWHITE);
//#ifdef DRAW_WIREFRAME
//                DrawModelWires(Ramp1Model, { (float)x, (float)element, (float)y }, 1.0f, MAGENTA);
//#endif // DRAW_WIREFRAME
//
//            }
//            else
//            {
//                DrawModel(CubeModel, { (float)x, (float)element, (float)y }, 1.0f, RAYWHITE);
//#ifdef DRAW_WIREFRAME
//                DrawModelWires(CubeModel, { (float)x, (float)element, (float)y }, 1.0f, MAGENTA);
//#endif // DRAW_WIREFRAME
//
//            }
//
//            
//        }

        DrawModel(terrainModel, { 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
        DrawModelWires(terrainModel, { 0.0f, 0.0f, 0.0f }, 1.0f, MAGENTA);


        DrawModelEx(ArrowModel, { 0.0f,0.0f,0.0f }, { 1.0f,0.0f,0.0f }, 90.f, { 1.0f,1.0f,1.0f }, BLUE);
        DrawModelEx(ArrowModel, { 0.0f,0.0f,0.0f }, { 0.0f,0.0f,0.0f }, 0.f, { 1.0f,1.0f,1.0f }, GREEN);
        DrawModelEx(ArrowModel, { 0.0f,0.0f,0.0f }, { 0.0f,0.0f,-1.0f }, 90.f, { 1.0f,1.0f,1.0f }, RED);
        //DrawModelEx(ArrowModel, Vector3 position, Vector3 rotationAxis, float rotationAngle, Vector3 scale, Color tint)
#ifdef DRAW_WIREFRAME
        DrawModelWires(CubeModel, { 1.0f, 0.0f, 0.0f }, 1.0f, RED);
        DrawModelWires(CubeModel, { 0.0f, 1.0f, 0.0f }, 1.0f, GREEN);
        DrawModelWires(CubeModel, { 0.0f, 0.0f, 1.0f }, 1.0f, BLUE);
        DrawSphere({ 0.0f, 0.0f, 0.0f }, 0.25f, YELLOW);
#endif // DRAW_WIREFRAME


        //DrawModel(terrainModel, position, 1.0f, RAYWHITE);
        //DrawModelWires(terrainModel, position, 1.0f, MAGENTA);

        //DrawModel(model, position, 1.0f, RAYWHITE);        // Draw 3d model with texture

        // Draw spheres to show where the lights are
        for (int i = 0; i < MAX_LIGHTS; i++)
        {
            if (lights[i].enabled) DrawSphereEx(lights[i].position, 0.2f, 8, 8, lights[i].color);
            else DrawSphereWires(lights[i].position, 0.2f, 8, 8, ColorAlpha(lights[i].color, 0.3f));
        }

        //DrawGrid(10000, 1.f);         // Draw a grid

        //if (selected) DrawBoundingBox(bounds, GREEN);   // Draw selection box
        //for (int i = 0; i < terrainMesh.vertexCount; i++) {
        //    Vector3 start = { terrainMesh.vertices[i * 3], terrainMesh.vertices[i * 3 + 1], terrainMesh.vertices[i * 3 + 2] };
        //    Vector3 end = { start.x + terrainMesh.normals[i * 3] * 0.1f, start.y + terrainMesh.normals[i * 3 + 1] * 0.1f, start.z + terrainMesh.normals[i * 3 + 2] * 0.1f };
        //    //DrawLine3D(start, end, RED);
        //}


        EndMode3D();

        DrawFPS(10, 10);

        /*GuiWindowFloating(&window_position, &window_size, &minimized, &moving, &resizing,
            &DrawContent, { 140, 320 }, &scroll, "Movable & Scalable Window");*/

        /*GuiWindowFloating(&window2_position, &window2_size, &minimized2, &moving2, &resizing2,
            &DrawContent, { 140, 320 }, &scroll2, "Another window");*/

        Rectangle closeButtonRect = {
                0,
                30,
                100,
                20
        };

        if (GuiButton(closeButtonRect, "LOL!")) {
            break;
        };

        Rectangle rect2 = {
                0,
                60,
                100,
                20
        };

        GuiLabel(rect2, "THIS IS A TEST!");

        EndDrawing();
        //----------------------------------------------------------------------------------
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    UnloadTexture(texture);     // Unload texture
    UnloadModel(model);         // Unload model
    UnloadModel(terrainModel);         // Unload model
    UnloadShader(shader);

    CloseWindow();              // Close window and OpenGL context
    //--------------------------------------------------------------------------------------

    return 0;
}

