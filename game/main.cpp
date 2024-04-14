#include <sol.hpp>
#include "raylib.h"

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

int main(int argc, char* argv[])
{
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    lua.script("print('we LUA')");
    lua.script("print(1+1)");
    
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 800*2;
    const int screenHeight = 450*2;

    InitWindow(screenWidth, screenHeight, "random-test");

    // Define the camera to look into our 3d world
    Camera camera = { 0 };
    camera.position = { 1.0f, 1.0f, 1.0f }; // Camera position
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

        EndDrawing();
        //----------------------------------------------------------------------------------
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    UnloadTexture(texture);     // Unload texture
    UnloadModel(model);         // Unload model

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
