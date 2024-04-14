#include <sol.hpp>
#include "raylib.h"
#define RAYGUI_IMPLEMENTATION

#include "raygui.h"

#define GLSL_VERSION 330
#define MAX_LIGHTS  4         // Max dynamic lights supported by shader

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

#define RAYGUI_WINDOWBOX_STATUSBAR_HEIGHT 24
#define RAYGUI_WINDOW_CLOSEBUTTON_SIZE 18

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

    Vector3 pos0 = { -2, 1, -2 };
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

    lights[0] = CreateLight(LIGHT_POINT, pos0, zeroVec, lightColor0, shader);
    lights[1] = CreateLight(LIGHT_POINT, pos1, zeroVec, lightColor1, shader);

    BoundingBox bounds = GetMeshBoundingBox(model.meshes[0]);   // Set model bounds

    // NOTE: bounds are calculated from the original size of the model,
    // if model is scaled on drawing, bounds must be also scaled

    bool selected = false;          // Selected object flag

    //DisableCursor();                // Limit cursor to relative movement inside the window

    SetTargetFPS(60);               // Set our game to run at 60 frames-per-second
    //--------------------------------------------------------------------------------------

    // Main game loop
    while (!WindowShouldClose())    // Detect window close button or ESC key
    {
        // Update
        //----------------------------------------------------------------------------------
        UpdateCamera(&camera, CAMERA_ORBITAL);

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

        DrawModel(model, position, 1.0f, RAYWHITE);        // Draw 3d model with texture

        // Draw spheres to show where the lights are
        for (int i = 0; i < MAX_LIGHTS; i++)
        {
            if (lights[i].enabled) DrawSphereEx(lights[i].position, 0.2f, 8, 8, lights[i].color);
            else DrawSphereWires(lights[i].position, 0.2f, 8, 8, ColorAlpha(lights[i].color, 0.3f));
        }

        //DrawGrid(20, 10.0f);         // Draw a grid

        //if (selected) DrawBoundingBox(bounds, GREEN);   // Draw selection box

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
    UnloadShader(shader);

    CloseWindow();              // Close window and OpenGL context
    //--------------------------------------------------------------------------------------

    return 0;
}

static int lightsCount = 0;    // Current amount of created lights

Light CreateLight(int type, Vector3 position, Vector3 target, Color color, Shader shader)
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
void UpdateLightValues(Shader shader, Light light)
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
