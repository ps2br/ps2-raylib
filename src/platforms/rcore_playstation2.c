/**********************************************************************************************
*
*   rcore_playstation2 - Functions to manage window, graphics device and inputs
*
*   PLATFORM: PLAYSTATION 2
*       - PlayStation 2 Emotion Engine (PS2SDK)
*
*   LIMITATIONS:
*       - Video mode is chosen by gsKit (NTSC 640x448 or PAL 640x512), the size requested
*         to InitWindow() is ignored
*       - No keyboard, mouse or touch, only gamepads (DualShock 2 through libpad)
*       - Window related functions are no-ops
*
*   DEPENDENCIES:
*       - ps2gl (ps2br): OpenGL 1.1 subset over gsKit
*       - gsKit, dmaKit
*       - libpad + rom0:SIO2MAN / rom0:PADMAN IOP modules
*
*   LICENSE: zlib/libpng
*
*   Copyright (c) 2026 ps2br
*
*   This software is provided "as-is", without any express or implied warranty. In no event
*   will the authors be held liable for any damages arising from the use of this software.
*
*   Permission is granted to anyone to use this software for any purpose, including commercial
*   applications, and to alter it and redistribute it freely, subject to the following restrictions:
*
*     1. The origin of this software must not be misrepresented; you must not claim that you
*     wrote the original software. If you use this software in a product, an acknowledgment
*     in the product documentation would be appreciated but is not required.
*
*     2. Altered source versions must be plainly marked as such, and must not be misrepresented
*     as being the original software.
*
*     3. This notice may not be removed or altered from any source distribution.
*
**********************************************************************************************/

#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <libpad.h>

#include <ps2gl/context.h>
#include <ps2gl/render.h>

//----------------------------------------------------------------------------------
// Defines and Macros
//----------------------------------------------------------------------------------
#define PS2_MAX_PADS        2           // Two controller ports, multitap not supported
#define PS2_AXIS_DEADZONE   0.1f        // Analog sticks rest around 0x80, ignore small noise

//----------------------------------------------------------------------------------
// Types and Structures Definition
//----------------------------------------------------------------------------------
typedef struct {
    PS2GL_Renderer *renderer;           // ps2gl renderer (gsKit)
    bool padsReady;                     // IOP pad modules loaded and libpad initialized
    bool analogRequested[PS2_MAX_PADS]; // DualShock mode already requested for the port
} PlatformData;

//----------------------------------------------------------------------------------
// Global Variables Definition
//----------------------------------------------------------------------------------
extern CoreData CORE;                   // Global CORE state context

static PlatformData platform = { 0 };   // Platform specific data

// libpad requires a 64 bytes aligned buffer of 256 bytes per port
static char padBuffers[PS2_MAX_PADS][256] __attribute__((aligned(64)));

//----------------------------------------------------------------------------------
// Module Internal Functions Declaration
//----------------------------------------------------------------------------------
int InitPlatform(void);                 // Initialize platform (graphics, inputs and more)
void ClosePlatform(void);               // Close platform

static void InitGamepads(void);         // Load IOP modules and open the pad ports
static void PollGamepads(void);         // Read the pads state into CORE.Input.Gamepad

//----------------------------------------------------------------------------------
// Module Functions Definition: Window and Graphics Device
//----------------------------------------------------------------------------------

// Check if application should close
// NOTE: There is no window to close on a console, only CORE.Window.shouldClose is checked
bool WindowShouldClose(void)
{
    if (CORE.Window.ready) return CORE.Window.shouldClose;
    else return true;
}

// Toggle fullscreen mode
void ToggleFullscreen(void)
{
    TRACELOG(LOG_WARNING, "ToggleFullscreen() not available on target platform");
}

// Toggle borderless windowed mode
void ToggleBorderlessWindowed(void)
{
    TRACELOG(LOG_WARNING, "ToggleBorderlessWindowed() not available on target platform");
}

// Set window state: maximized, if resizable
void MaximizeWindow(void)
{
    TRACELOG(LOG_WARNING, "MaximizeWindow() not available on target platform");
}

// Set window state: minimized
void MinimizeWindow(void)
{
    TRACELOG(LOG_WARNING, "MinimizeWindow() not available on target platform");
}

// Restore window from being minimized/maximized
void RestoreWindow(void)
{
    TRACELOG(LOG_WARNING, "RestoreWindow() not available on target platform");
}

// Set window configuration state using flags
void SetWindowState(unsigned int flags)
{
    TRACELOG(LOG_WARNING, "SetWindowState() not available on target platform");
}

// Clear window configuration state flags
void ClearWindowState(unsigned int flags)
{
    TRACELOG(LOG_WARNING, "ClearWindowState() not available on target platform");
}

// Set icon for window
void SetWindowIcon(Image image)
{
    TRACELOG(LOG_WARNING, "SetWindowIcon() not available on target platform");
}

// Set icon for window
void SetWindowIcons(Image *images, int count)
{
    TRACELOG(LOG_WARNING, "SetWindowIcons() not available on target platform");
}

// Set title for window
void SetWindowTitle(const char *title)
{
    CORE.Window.title = title;
}

// Set window position on screen (windowed mode)
void SetWindowPosition(int x, int y)
{
    TRACELOG(LOG_WARNING, "SetWindowPosition() not available on target platform");
}

// Set monitor for the current window
void SetWindowMonitor(int monitor)
{
    TRACELOG(LOG_WARNING, "SetWindowMonitor() not available on target platform");
}

// Set window minimum dimensions (FLAG_WINDOW_RESIZABLE)
void SetWindowMinSize(int width, int height)
{
    CORE.Window.screenMin.width = width;
    CORE.Window.screenMin.height = height;
}

// Set window maximum dimensions (FLAG_WINDOW_RESIZABLE)
void SetWindowMaxSize(int width, int height)
{
    CORE.Window.screenMax.width = width;
    CORE.Window.screenMax.height = height;
}

// Set window dimensions
void SetWindowSize(int width, int height)
{
    TRACELOG(LOG_WARNING, "SetWindowSize() not available on target platform");
}

// Set window opacity, value opacity is between 0.0 and 1.0
void SetWindowOpacity(float opacity)
{
    TRACELOG(LOG_WARNING, "SetWindowOpacity() not available on target platform");
}

// Set window focused
void SetWindowFocused(void)
{
    TRACELOG(LOG_WARNING, "SetWindowFocused() not available on target platform");
}

// Get native window handle
void *GetWindowHandle(void)
{
    return platform.renderer;
}

// Get number of monitors
int GetMonitorCount(void)
{
    return 1;
}

// Get current monitor where window is placed
int GetCurrentMonitor(void)
{
    return 0;
}

// Get selected monitor position
Vector2 GetMonitorPosition(int monitor)
{
    return (Vector2){ 0, 0 };
}

// Get selected monitor width (currently used by monitor)
int GetMonitorWidth(int monitor)
{
    return CORE.Window.display.width;
}

// Get selected monitor height (currently used by monitor)
int GetMonitorHeight(int monitor)
{
    return CORE.Window.display.height;
}

// Get selected monitor physical width in millimetres
int GetMonitorPhysicalWidth(int monitor)
{
    return 0;
}

// Get selected monitor physical height in millimetres
int GetMonitorPhysicalHeight(int monitor)
{
    return 0;
}

// Get selected monitor refresh rate
int GetMonitorRefreshRate(int monitor)
{
    // PAL video modes are 50 Hz, NTSC (and everything else gsKit sets by default) 60 Hz
    return (CORE.Window.display.height == 512)? 50 : 60;
}

// Get the human-readable, UTF-8 encoded name of the selected monitor
const char *GetMonitorName(int monitor)
{
    return "PlayStation 2";
}

// Get window position XY on monitor
Vector2 GetWindowPosition(void)
{
    return (Vector2){ 0, 0 };
}

// Get window scale DPI factor for current monitor
Vector2 GetWindowScaleDPI(void)
{
    return (Vector2){ 1.0f, 1.0f };
}

// Set clipboard text content
void SetClipboardText(const char *text)
{
    TRACELOG(LOG_WARNING, "SetClipboardText() not available on target platform");
}

// Get clipboard text content
// NOTE: returned string is allocated and freed by GLFW
const char *GetClipboardText(void)
{
    TRACELOG(LOG_WARNING, "GetClipboardText() not available on target platform");
    return NULL;
}

// Get clipboard image
Image GetClipboardImage(void)
{
    Image image = { 0 };

    TRACELOG(LOG_WARNING, "GetClipboardImage() not available on target platform");

    return image;
}

// Show mouse cursor
void ShowCursor(void)
{
    CORE.Input.Mouse.cursorHidden = false;
}

// Hides mouse cursor
void HideCursor(void)
{
    CORE.Input.Mouse.cursorHidden = true;
}

// Enables cursor (unlock cursor)
void EnableCursor(void)
{
    CORE.Input.Mouse.cursorLocked = false;
}

// Disables cursor (lock cursor)
void DisableCursor(void)
{
    CORE.Input.Mouse.cursorLocked = true;
}

// Swap back buffer with front buffer (screen drawing)
// NOTE: The flip waits for vertical sync, frame rate is capped by the video mode
void SwapScreenBuffer(void)
{
    platform.renderer->SwapBuffers(platform.renderer);
}

//----------------------------------------------------------------------------------
// Module Functions Definition: Misc
//----------------------------------------------------------------------------------

// Get elapsed time measure in seconds since InitTimer()
double GetTime(void)
{
    struct timespec ts = { 0 };
    clock_gettime(CLOCK_MONOTONIC, &ts);
    unsigned long long nanoSeconds = (unsigned long long)ts.tv_sec*1000000000LLU + (unsigned long long)ts.tv_nsec;

    return (double)(nanoSeconds - CORE.Time.base)*1e-9; // Elapsed time since InitTimer()
}

// Open URL with default system browser (if available)
void OpenURL(const char *url)
{
    TRACELOG(LOG_WARNING, "OpenURL() not available on target platform");
}

//----------------------------------------------------------------------------------
// Module Functions Definition: Inputs
//----------------------------------------------------------------------------------

// Set internal gamepad mappings
int SetGamepadMappings(const char *mappings)
{
    TRACELOG(LOG_WARNING, "SetGamepadMappings() not available on target platform");
    return 0;
}

// Set gamepad vibration
void SetGamepadVibration(int gamepad, float leftMotor, float rightMotor, float duration)
{
    // TODO: padSetActAlign()/padSetActDirect() on DualShock controllers
    TRACELOG(LOG_WARNING, "SetGamepadVibration() not implemented on target platform");
}

// Set mouse position XY
void SetMousePosition(int x, int y)
{
    CORE.Input.Mouse.currentPosition = (Vector2){ (float)x, (float)y };
    CORE.Input.Mouse.previousPosition = CORE.Input.Mouse.currentPosition;
}

// Set mouse cursor
void SetMouseCursor(int cursor)
{
    TRACELOG(LOG_WARNING, "SetMouseCursor() not available on target platform");
}

// Get physical key name
const char *GetKeyName(int key)
{
    return "";
}

// Register all input events
void PollInputEvents(void)
{
#if SUPPORT_GESTURES_SYSTEM
    // NOTE: Gestures update must be called every frame to reset gestures correctly
    // because ProcessGestureEvent() is called on an event, not every frame
    UpdateGestures();
#endif

    // Reset keys/chars pressed registered
    CORE.Input.Keyboard.keyPressedQueueCount = 0;
    CORE.Input.Keyboard.charPressedQueueCount = 0;

    // Reset last gamepad button registered state
    CORE.Input.Gamepad.lastButtonPressed = GAMEPAD_BUTTON_UNKNOWN;

    // Register previous mouse/touch states
    CORE.Input.Mouse.previousPosition = CORE.Input.Mouse.currentPosition;
    for (int i = 0; i < MAX_TOUCH_POINTS; i++) CORE.Input.Touch.previousTouchState[i] = CORE.Input.Touch.currentTouchState[i];

    // Register previous gamepad states
    for (int i = 0; i < MAX_GAMEPADS; i++)
    {
        for (int k = 0; k < MAX_GAMEPAD_BUTTONS; k++) CORE.Input.Gamepad.previousButtonState[i][k] = CORE.Input.Gamepad.currentButtonState[i][k];
    }

    PollGamepads();
}

//----------------------------------------------------------------------------------
// Module Internal Functions Definition
//----------------------------------------------------------------------------------

// Initialize platform: graphics, inputs and more
int InitPlatform(void)
{
    // Initialize graphics device: gsKit + ps2gl
    //----------------------------------------------------------------------------
    platform.renderer = PS2GL_InitGSKitRenderer();

    if (platform.renderer == NULL)
    {
        TRACELOG(LOG_FATAL, "PLATFORM: Failed to initialize graphics device");
        return -1;
    }

    PS2GL_Init(platform.renderer);

    // The video mode is set by gsKit, the requested size can't be honoured
    int width = platform.renderer->GetWidth(platform.renderer);
    int height = platform.renderer->GetHeight(platform.renderer);

    if ((CORE.Window.screen.width != width) || (CORE.Window.screen.height != height))
    {
        TRACELOG(LOG_WARNING, "DISPLAY: Requested size %ix%i not available, using video mode size %ix%i",
            CORE.Window.screen.width, CORE.Window.screen.height, width, height);
    }

    CORE.Window.display.width = width;
    CORE.Window.display.height = height;
    CORE.Window.screen.width = width;
    CORE.Window.screen.height = height;
    CORE.Window.render.width = width;
    CORE.Window.render.height = height;
    CORE.Window.currentFbo.width = width;
    CORE.Window.currentFbo.height = height;
    CORE.Window.flags |= FLAG_FULLSCREEN_MODE;

    TRACELOG(LOG_INFO, "DISPLAY: Device initialized successfully");
    TRACELOG(LOG_INFO, "    > Display size: %i x %i", CORE.Window.display.width, CORE.Window.display.height);
    TRACELOG(LOG_INFO, "    > Screen size:  %i x %i", CORE.Window.screen.width, CORE.Window.screen.height);
    TRACELOG(LOG_INFO, "    > Render size:  %i x %i", CORE.Window.render.width, CORE.Window.render.height);

    CORE.Window.ready = true;
    //----------------------------------------------------------------------------

    // Initialize input events system
    //----------------------------------------------------------------------------
    InitGamepads();
    //----------------------------------------------------------------------------

    // Initialize timing system
    //----------------------------------------------------------------------------
    InitTimer();
    //----------------------------------------------------------------------------

    // Initialize storage system
    //----------------------------------------------------------------------------
    CORE.Storage.basePath = GetWorkingDirectory();
    //----------------------------------------------------------------------------

    TRACELOG(LOG_INFO, "PLATFORM: PLAYSTATION 2: Initialized successfully");

    return 0;
}

// Close platform
void ClosePlatform(void)
{
    if (platform.padsReady)
    {
        for (int port = 0; port < PS2_MAX_PADS; port++) padPortClose(port, 0);
        padEnd();
        platform.padsReady = false;
    }

    // Releases ps2gl textures and the gsKit renderer
    PS2GL_Shutdown();
    platform.renderer = NULL;
}

// Load the IOP modules required by libpad and open both controller ports
static void InitGamepads(void)
{
    SifInitRpc(0);

    if (SifLoadModule("rom0:SIO2MAN", 0, NULL) < 0)
    {
        TRACELOG(LOG_WARNING, "GAMEPAD: Failed to load rom0:SIO2MAN, gamepads disabled");
        return;
    }

    if (SifLoadModule("rom0:PADMAN", 0, NULL) < 0)
    {
        TRACELOG(LOG_WARNING, "GAMEPAD: Failed to load rom0:PADMAN, gamepads disabled");
        return;
    }

    if (padInit(0) != 1)
    {
        TRACELOG(LOG_WARNING, "GAMEPAD: Failed to initialize libpad, gamepads disabled");
        return;
    }

    for (int port = 0; port < PS2_MAX_PADS; port++)
    {
        if (padPortOpen(port, 0, padBuffers[port]) == 0) TRACELOG(LOG_WARNING, "GAMEPAD: [PORT %i] Failed to open", port);
    }

    platform.padsReady = true;
    TRACELOG(LOG_INFO, "GAMEPAD: libpad initialized successfully");
}

// Analog sticks report 0..255 with 0x80 at rest
static float PadAxis(unsigned char value)
{
    float axis = ((float)value - 128.0f)/127.0f;

    if (axis > 1.0f) axis = 1.0f;
    if (axis < -1.0f) axis = -1.0f;
    if ((axis > -PS2_AXIS_DEADZONE) && (axis < PS2_AXIS_DEADZONE)) axis = 0.0f;

    return axis;
}

// Read the pads state into CORE.Input.Gamepad
static void PollGamepads(void)
{
    if (!platform.padsReady) return;

    // libpad button bits mapped to raylib buttons
    static const struct { unsigned short mask; int button; } buttonMap[] = {
        { PAD_UP, GAMEPAD_BUTTON_LEFT_FACE_UP },
        { PAD_RIGHT, GAMEPAD_BUTTON_LEFT_FACE_RIGHT },
        { PAD_DOWN, GAMEPAD_BUTTON_LEFT_FACE_DOWN },
        { PAD_LEFT, GAMEPAD_BUTTON_LEFT_FACE_LEFT },
        { PAD_TRIANGLE, GAMEPAD_BUTTON_RIGHT_FACE_UP },
        { PAD_CIRCLE, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT },
        { PAD_CROSS, GAMEPAD_BUTTON_RIGHT_FACE_DOWN },
        { PAD_SQUARE, GAMEPAD_BUTTON_RIGHT_FACE_LEFT },
        { PAD_L1, GAMEPAD_BUTTON_LEFT_TRIGGER_1 },
        { PAD_L2, GAMEPAD_BUTTON_LEFT_TRIGGER_2 },
        { PAD_R1, GAMEPAD_BUTTON_RIGHT_TRIGGER_1 },
        { PAD_R2, GAMEPAD_BUTTON_RIGHT_TRIGGER_2 },
        { PAD_SELECT, GAMEPAD_BUTTON_MIDDLE_LEFT },
        { PAD_START, GAMEPAD_BUTTON_MIDDLE_RIGHT },
        { PAD_L3, GAMEPAD_BUTTON_LEFT_THUMB },
        { PAD_R3, GAMEPAD_BUTTON_RIGHT_THUMB },
    };

    for (int port = 0; (port < PS2_MAX_PADS) && (port < MAX_GAMEPADS); port++)
    {
        int state = padGetState(port, 0);

        if (state == PAD_STATE_DISCONN)
        {
            if (CORE.Input.Gamepad.ready[port]) TRACELOG(LOG_INFO, "GAMEPAD: [PORT %i] Disconnected", port);

            CORE.Input.Gamepad.ready[port] = false;
            platform.analogRequested[port] = false;
            memset(CORE.Input.Gamepad.currentButtonState[port], 0, MAX_GAMEPAD_BUTTONS);
            for (int a = 0; a < MAX_GAMEPAD_AXES; a++) CORE.Input.Gamepad.axisState[port][a] = 0.0f;
            continue;
        }

        // Still negotiating with the controller or executing a command (i.e. the mode change below):
        // keep the previous state, the request must not be sent again or the pad keeps reconfiguring
        if ((state != PAD_STATE_STABLE) && (state != PAD_STATE_FINDCTP1)) continue;

        if (!CORE.Input.Gamepad.ready[port])
        {
            CORE.Input.Gamepad.ready[port] = true;
            CORE.Input.Gamepad.axisCount[port] = 6;
            snprintf(CORE.Input.Gamepad.name[port], MAX_GAMEPAD_NAME_LENGTH, "PS2 Controller %i", port + 1);
            TRACELOG(LOG_INFO, "GAMEPAD: [PORT %i] Connected", port);
        }

        // Switch DualShock controllers to analog mode once, so the sticks report values
        if (!platform.analogRequested[port] && (state == PAD_STATE_STABLE))
        {
            // Only controllers that list modes support switching (DualShock), and only if not already analog
            bool hasModes = padInfoMode(port, 0, PAD_MODETABLE, -1) > 0;
            bool isAnalog = padInfoMode(port, 0, PAD_MODECURID, 0) == PAD_TYPE_DUALSHOCK;

            if (hasModes && !isAnalog) padSetMainMode(port, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
            platform.analogRequested[port] = true;
        }

        struct padButtonStatus status = { 0 };
        if (padRead(port, 0, &status) == 0) continue;

        // Buttons are active low
        unsigned short pressed = 0xffff ^ status.btns;

        for (int i = 0; i < (int)(sizeof(buttonMap)/sizeof(buttonMap[0])); i++)
        {
            int button = buttonMap[i].button;
            bool down = (pressed & buttonMap[i].mask) != 0;

            if (down && !CORE.Input.Gamepad.currentButtonState[port][button]) CORE.Input.Gamepad.lastButtonPressed = button;
            CORE.Input.Gamepad.currentButtonState[port][button] = down;
        }

        // Sticks only report values in analog (DualShock) mode: mode 0x7X
        if ((status.mode >> 4) == PAD_TYPE_DUALSHOCK)
        {
            CORE.Input.Gamepad.axisState[port][GAMEPAD_AXIS_LEFT_X] = PadAxis(status.ljoy_h);
            CORE.Input.Gamepad.axisState[port][GAMEPAD_AXIS_LEFT_Y] = PadAxis(status.ljoy_v);
            CORE.Input.Gamepad.axisState[port][GAMEPAD_AXIS_RIGHT_X] = PadAxis(status.rjoy_h);
            CORE.Input.Gamepad.axisState[port][GAMEPAD_AXIS_RIGHT_Y] = PadAxis(status.rjoy_v);
        }
        else
        {
            for (int a = GAMEPAD_AXIS_LEFT_X; a <= GAMEPAD_AXIS_RIGHT_Y; a++) CORE.Input.Gamepad.axisState[port][a] = 0.0f;
        }

        // Digital triggers reported as axes: -1 released, 1 pressed
        CORE.Input.Gamepad.axisState[port][GAMEPAD_AXIS_LEFT_TRIGGER] = (pressed & PAD_L2)? 1.0f : -1.0f;
        CORE.Input.Gamepad.axisState[port][GAMEPAD_AXIS_RIGHT_TRIGGER] = (pressed & PAD_R2)? 1.0f : -1.0f;
    }
}

// EOF
