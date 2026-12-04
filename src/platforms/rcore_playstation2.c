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
#include <iopcontrol.h>
#include <sbv_patches.h>
#include <libpad.h>

#include <ps2_filesystem_driver.h>      // ps2_drivers (ps2sdk-ports): IOP modules for files
#include <ps2_memcard_driver.h>
#include <ps2_sio2man_driver.h>
#include <ps2_fileXio_driver.h>
#include <ps2_usb_driver.h>
#include <ps2_cdfs_driver.h>
#include <ps2_joystick_driver.h>        // ps2_drivers: sio2man + padman
#include <ps2_keyboard_driver.h>        // ps2_drivers: ps2kbd (USB keyboard)
#include <ps2_mouse_driver.h>           // ps2_drivers: ps2mouse (USB mouse)
#include <libkbd.h>
#include <libmouse.h>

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
    bool keyboardReady;                 // ps2kbd loaded (USB keyboard)
    bool mouseReady;                    // ps2mouse loaded (USB mouse)
    bool mouseWideAxes;                 // Mouse sending 16-bit axes (report protocol), see PollMouse()
    int mouseWideHits;                  // Reads that looked like 16-bit axes
    int mouseRawLogs;                   // Raw reads logged (first moves, for diagnosis)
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

static void InitIop(void);              // Reset the IOP and load the filesystem modules
static void InitGamepads(void);         // Load IOP modules and open the pad ports
static void PollGamepads(void);         // Read the pads state into CORE.Input.Gamepad
static void InitKeyboardMouse(void);    // Load the USB keyboard and mouse modules
static void PollKeyboard(void);         // Read the USB keyboard keys into CORE.Input.Keyboard
static void PollMouse(void);            // Read the USB mouse into CORE.Input.Mouse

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
    for (int i = 0; i < MAX_MOUSE_BUTTONS; i++) CORE.Input.Mouse.previousButtonState[i] = CORE.Input.Mouse.currentButtonState[i];
    CORE.Input.Mouse.previousWheelMove = CORE.Input.Mouse.currentWheelMove;
    CORE.Input.Mouse.currentWheelMove = (Vector2){ 0.0f, 0.0f };

    // Register previous keys states
    for (int i = 0; i < MAX_KEYBOARD_KEYS; i++)
    {
        CORE.Input.Keyboard.previousKeyState[i] = CORE.Input.Keyboard.currentKeyState[i];
        CORE.Input.Keyboard.keyRepeatInFrame[i] = 0;
    }

    // Register previous gamepad states
    for (int i = 0; i < MAX_GAMEPADS; i++)
    {
        for (int k = 0; k < MAX_GAMEPAD_BUTTONS; k++) CORE.Input.Gamepad.previousButtonState[i][k] = CORE.Input.Gamepad.currentButtonState[i][k];
    }

    PollGamepads();
    PollKeyboard();
    PollMouse();
}

//----------------------------------------------------------------------------------
// Module Internal Functions Definition
//----------------------------------------------------------------------------------

// Initialize platform: graphics, inputs and more
int InitPlatform(void)
{
    // Initialize IOP modules: files (mass:, cdrom0:, mc0:, host:, hdd0:)
    //----------------------------------------------------------------------------
    InitIop();
    //----------------------------------------------------------------------------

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
    InitKeyboardMouse();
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
        deinit_joystick_driver(false);
        platform.padsReady = false;
    }

    if (platform.keyboardReady) deinit_keyboard_driver(false);
    if (platform.mouseReady) deinit_mouse_driver(false);
    platform.keyboardReady = platform.mouseReady = false;

    deinit_cdfs_driver();
    deinit_usb_driver(true);
    deinit_memcard_driver(false);
    deinit_fileXio_driver();

    // Releases ps2gl textures and the gsKit renderer
    PS2GL_Shutdown();
    platform.renderer = NULL;
}

// Reset the IOP and load the filesystem modules with ps2_drivers
// NOTE: the reset drops the modules left by the loader (uLaunchELF, ps2link...),
// they could conflict with the ones loaded here. The IOP modules of every raylib
// subsystem (files, pads and audio) are loaded through ps2_drivers
static void InitIop(void)
{
    SifInitRpc(0);
    while (!SifIopReset("", 0)) { }
    while (!SifIopSync()) { }
    SifInitRpc(0);

    // Needed to load modules from EE memory (the embedded IRX) with the BIOS LOADFILE
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();

    // fileXio (used by every filesystem driver), memory cards and pads need sio2man
    // NOTE: the drivers are loaded one by one instead of init_ps2_filesystem_driver(),
    // which waits several seconds for USB/HDD devices that may not be connected
    if (init_sio2man_driver() < 0) TRACELOG(LOG_WARNING, "IOP: Failed to load sio2man");
    if (init_fileXio_driver() < 0) TRACELOG(LOG_WARNING, "IOP: Failed to load fileXio, files not available");
    if (init_memcard_driver(false) < 0) TRACELOG(LOG_WARNING, "IOP: Failed to load the memory card driver (mc0:, mc1:)");
    if (init_usb_driver(true) < 0) TRACELOG(LOG_WARNING, "IOP: Failed to load the USB mass storage driver (mass:)");
    if (init_cdfs_driver() < 0) TRACELOG(LOG_WARNING, "IOP: Failed to load the CD/DVD driver (cdrom0:)");

    // The working directory is the folder of the ELF (set by the ps2sdk crt0 from argv[0])
    char cwd[256] = { 0 };
    if (getcwd(cwd, sizeof(cwd)) != NULL)
    {
        // USB devices take a moment to be ready: when the ELF comes from a USB drive
        // its files are needed right away, so wait for it (up to 5 seconds)
        if (strncmp(cwd, "mass", 4) == 0)
        {
            for (int i = 0; (i < 50) && !DirectoryExists(cwd); i++) usleep(100000);
            if (!DirectoryExists(cwd)) TRACELOG(LOG_WARNING, "FILEIO: USB device not ready: %s", cwd);
        }

        TRACELOG(LOG_INFO, "FILEIO: Working directory: %s", cwd);
    }
}

// Load the IOP modules required by libpad and open both controller ports
static void InitGamepads(void)
{
    // sio2man.irx + padman.irx, it also initializes libpad
    if (init_joystick_driver(true) < 0)
    {
        TRACELOG(LOG_WARNING, "GAMEPAD: Failed to load the pad modules, gamepads disabled");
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

// USB keyboard and mouse (ps2kbd.irx/ps2mouse.irx on top of usbd.irx, loaded with the USB
// mass storage driver). Devices can be plugged in at any time
// IRX image of ps2mouse loaded by init_mouse_driver() (ps2_drivers, writable data)
extern unsigned char ps2mouse_irx[];
extern unsigned int size_ps2mouse_irx;

// The ps2mouse.irx of the PS2SDK, as loaded on hardware, has three problems fixed here by
// patching its code in the image (only when the code is the expected one):
// - After a USB transfer error its data callback prints "Data Recv set res" and returns
//   without queueing the next transfer: the mouse moves a little and then stops until it
//   is plugged in again. The error branch now jumps to the code queueing the next transfer
//   (the data of the failed transfer is dropped)
// - It reads the 4 bytes of the boot report (buttons, x, y, wheel) without asking for it:
//   mice in the default report protocol with 16-bit axes (buttons, x lo, x hi, y lo, y hi)
//   move only horizontally and the cursor goes up when moving left. Once the configuration
//   is set, SET_PROTOCOL(boot) is sent to the interface and its completion starts the
//   reading (the data callback, with the report buffer cleared)
// - A boot mouse sending 3 bytes ends the transfer with DATAUNDER, taken as an error:
//   short transfers are accepted (the 4th byte, the wheel, stays 0)
static void PatchMouseDriver(void)
{
    // .text 0x354-0x3dc: end of the configuration callback, start of the data callback
    static const unsigned int code[] = {
        0x10c00010, 0x00c01025, 0x27bdffe0, 0x3c030000, 0x246303a0, 0xafa60014,
        0xafa30010, 0x8cc60008, 0x8c440004, 0x00003825, 0xafbf001c, 0x0411036a,
        0x24450010, 0x8fbf001c, 0x00000000, 0x03e00008, 0x27bd0020, 0x03e00008,
        0x00000000, 0x27bdffb8, 0xafb20030, 0x2412fff7, 0x00929024, 0xafbf0044,
        0xafb60040, 0xafb5003c, 0xafb40038, 0xafb30034, 0xafb1002c, 0x12400010,
        0xafb00028, 0x8fbf0044, 0x8fb60040, 0x8fb5003c, 0x8fb40038
    };
    // Branches are relative and the two words with relocations (0x360, 0x364: address of
    // the data callback) are kept, so the module loader relocates the code as before
    static const unsigned int patch[] = {
        0x00c01025, 0x27bdffd8, 0xac400010, 0x3c030000, 0x246303a0, 0xafa60014,
        0xafa30010, 0x24060b21, 0xafa60018, 0xafa0001c, 0xafbf0020, 0x8c440000,
        0x00002825, 0x00003025, 0x04110367, 0x27a70018, 0x8fbf0020, 0x03e00008,
        0x27bd0028, 0x27bdffb8, 0xafb20030, 0x2412fff6, 0x00929024, 0xafbf0044,
        0xafb60040, 0xafb5003c, 0xafb40038, 0xafb30034, 0xafb1002c, 0x12400010,
        0xafb00028, 0x10c000a1, 0x00c08025, 0x10000096, 0x00000000
    };

    const int count = sizeof(code)/sizeof(code[0]);
    unsigned int *words = (unsigned int *)ps2mouse_irx;
    int found = -1;

    for (int i = 0; (i + count) <= (int)(size_ps2mouse_irx/4); i++)
    {
        if (memcmp(&words[i], code, sizeof(code)) == 0)
        {
            if (found >= 0) return;     // Not unique: unknown driver, left as it is
            found = i;
        }
    }

    if (found >= 0)
    {
        memcpy(&words[found], patch, sizeof(patch));
        FlushCache(0);
        TRACELOG(LOG_INFO, "MOUSE: Driver patched (boot protocol, USB errors)");
    }
    else TRACELOG(LOG_WARNING, "MOUSE: Unknown ps2mouse driver, not patched");
}

static void InitKeyboardMouse(void)
{
    if (init_keyboard_driver(false) >= 0)
    {
        // Raw mode: key down/up events with USB HID key codes
        PS2KbdSetReadmode(PS2KBD_READMODE_RAW);
        PS2KbdSetBlockingMode(PS2KBD_NONBLOCKING);
        platform.keyboardReady = true;
        TRACELOG(LOG_INFO, "KEYBOARD: USB keyboard driver initialized successfully");
    }
    else TRACELOG(LOG_WARNING, "KEYBOARD: Failed to load the USB keyboard driver");

    PatchMouseDriver();
    if (init_mouse_driver(false) >= 0)
    {
        PS2MouseSetReadMode(PS2MOUSE_READMODE_DIFF);
        platform.mouseReady = true;
        CORE.Input.Mouse.currentPosition = (Vector2){ CORE.Window.screen.width/2.0f, CORE.Window.screen.height/2.0f };
        CORE.Input.Mouse.previousPosition = CORE.Input.Mouse.currentPosition;
        TRACELOG(LOG_INFO, "MOUSE: USB mouse driver initialized successfully");
    }
    else TRACELOG(LOG_WARNING, "MOUSE: Failed to load the USB mouse driver");
}

// USB HID key code (usage page 0x07) to raylib key
static int HidToKey(unsigned char code)
{
    static const unsigned short keys[] = {
        [0x28] = KEY_ENTER, [0x29] = KEY_ESCAPE, [0x2A] = KEY_BACKSPACE, [0x2B] = KEY_TAB,
        [0x2C] = KEY_SPACE, [0x2D] = KEY_MINUS, [0x2E] = KEY_EQUAL, [0x2F] = KEY_LEFT_BRACKET,
        [0x30] = KEY_RIGHT_BRACKET, [0x31] = KEY_BACKSLASH, [0x32] = KEY_BACKSLASH, [0x33] = KEY_SEMICOLON,
        [0x34] = KEY_APOSTROPHE, [0x35] = KEY_GRAVE, [0x36] = KEY_COMMA, [0x37] = KEY_PERIOD,
        [0x38] = KEY_SLASH, [0x39] = KEY_CAPS_LOCK, [0x46] = KEY_PRINT_SCREEN, [0x47] = KEY_SCROLL_LOCK,
        [0x48] = KEY_PAUSE, [0x49] = KEY_INSERT, [0x4A] = KEY_HOME, [0x4B] = KEY_PAGE_UP,
        [0x4C] = KEY_DELETE, [0x4D] = KEY_END, [0x4E] = KEY_PAGE_DOWN, [0x4F] = KEY_RIGHT,
        [0x50] = KEY_LEFT, [0x51] = KEY_DOWN, [0x52] = KEY_UP, [0x53] = KEY_NUM_LOCK,
        [0x54] = KEY_KP_DIVIDE, [0x55] = KEY_KP_MULTIPLY, [0x56] = KEY_KP_SUBTRACT, [0x57] = KEY_KP_ADD,
        [0x58] = KEY_KP_ENTER, [0x62] = KEY_KP_0, [0x63] = KEY_KP_DECIMAL, [0x65] = KEY_KB_MENU,
        [0x67] = KEY_KP_EQUAL,
    };

    if ((code >= 0x04) && (code <= 0x1D)) return KEY_A + (code - 0x04);
    if ((code >= 0x1E) && (code <= 0x26)) return KEY_ONE + (code - 0x1E);
    if (code == 0x27) return KEY_ZERO;
    if ((code >= 0x3A) && (code <= 0x45)) return KEY_F1 + (code - 0x3A);
    if ((code >= 0x59) && (code <= 0x61)) return KEY_KP_1 + (code - 0x59);
    if ((code >= 0xE0) && (code <= 0xE7))
    {
        static const unsigned short modifiers[8] = {
            KEY_LEFT_CONTROL, KEY_LEFT_SHIFT, KEY_LEFT_ALT, KEY_LEFT_SUPER,
            KEY_RIGHT_CONTROL, KEY_RIGHT_SHIFT, KEY_RIGHT_ALT, KEY_RIGHT_SUPER };
        return modifiers[code - 0xE0];
    }
    if (code < (sizeof(keys)/sizeof(keys[0]))) return keys[code];

    return KEY_NULL;
}

// Character typed with a key (US layout), 0 for none
static int KeyToChar(int key)
{
    bool shift = CORE.Input.Keyboard.currentKeyState[KEY_LEFT_SHIFT] || CORE.Input.Keyboard.currentKeyState[KEY_RIGHT_SHIFT];
    bool ctrl = CORE.Input.Keyboard.currentKeyState[KEY_LEFT_CONTROL] || CORE.Input.Keyboard.currentKeyState[KEY_RIGHT_CONTROL];
    static bool capsLock = false;

    if (key == KEY_CAPS_LOCK) { capsLock = !capsLock; return 0; }
    if (ctrl) return 0;

    if ((key >= KEY_A) && (key <= KEY_Z)) return ((shift != capsLock)? 'A' : 'a') + (key - KEY_A);
    if ((key >= KEY_KP_0) && (key <= KEY_KP_9)) return '0' + (key - KEY_KP_0);

    static const char *plain = "0123456789", *shifted = ")!@#$%^&*(";
    if ((key >= KEY_ZERO) && (key <= KEY_NINE)) return shift? shifted[key - KEY_ZERO] : plain[key - KEY_ZERO];

    switch (key)
    {
        case KEY_SPACE: return ' ';
        case KEY_MINUS: return shift? '_' : '-';
        case KEY_EQUAL: return shift? '+' : '=';
        case KEY_LEFT_BRACKET: return shift? '{' : '[';
        case KEY_RIGHT_BRACKET: return shift? '}' : ']';
        case KEY_BACKSLASH: return shift? '|' : '\\';
        case KEY_SEMICOLON: return shift? ':' : ';';
        case KEY_APOSTROPHE: return shift? '"' : '\'';
        case KEY_GRAVE: return shift? '~' : '`';
        case KEY_COMMA: return shift? '<' : ',';
        case KEY_PERIOD: return shift? '>' : '.';
        case KEY_SLASH: return shift? '?' : '/';
        case KEY_KP_DIVIDE: return '/';
        case KEY_KP_MULTIPLY: return '*';
        case KEY_KP_SUBTRACT: return '-';
        case KEY_KP_ADD: return '+';
        case KEY_KP_DECIMAL: return '.';
        default: break;
    }

    return 0;
}

// Key down/up events since the last frame
static void PollKeyboard(void)
{
    if (!platform.keyboardReady) return;

    PS2KbdRawKey event;
    while (PS2KbdReadRaw(&event) > 0)
    {
        int key = HidToKey(event.key);
        if (key == KEY_NULL) continue;

        if (event.state == PS2KBD_RAWKEY_DOWN)
        {
            // Held keys are repeated by ps2kbd: a key already down is a repeat
            if (CORE.Input.Keyboard.currentKeyState[key]) CORE.Input.Keyboard.keyRepeatInFrame[key] = 1;
            CORE.Input.Keyboard.currentKeyState[key] = 1;

            if (CORE.Input.Keyboard.keyPressedQueueCount < MAX_KEY_PRESSED_QUEUE)
            {
                CORE.Input.Keyboard.keyPressedQueue[CORE.Input.Keyboard.keyPressedQueueCount++] = key;
            }

            int ch = KeyToChar(key);
            if ((ch != 0) && (CORE.Input.Keyboard.charPressedQueueCount < MAX_CHAR_PRESSED_QUEUE))
            {
                CORE.Input.Keyboard.charPressedQueue[CORE.Input.Keyboard.charPressedQueueCount++] = ch;
            }

            if (key == CORE.Input.Keyboard.exitKey) CORE.Window.shouldClose = true;
        }
        else if (event.state == PS2KBD_RAWKEY_UP) CORE.Input.Keyboard.currentKeyState[key] = 0;
    }
}

// Mouse movement, buttons and wheel since the last frame
static void PollMouse(void)
{
    if (!platform.mouseReady) return;

    PS2MouseData data = { 0 };
    if (PS2MouseRead(&data) <= 0) return;

    if (((data.x != 0) || (data.y != 0) || (data.wheel != 0)) && (platform.mouseRawLogs < 12))
    {
        platform.mouseRawLogs++;
        TRACELOG(LOG_INFO, "MOUSE: raw x %i y %i wheel %i", (int)data.x, (int)data.y, (int)data.wheel);
    }

    // A mouse left in the report protocol with 16-bit axes (buttons, x low, x high, y low,
    // y high) is read by ps2mouse as x = x low, y = x high, wheel = y low: the vertical
    // movement comes as big wheel values (a wheel gives 1 or 2 per frame) and moving left
    // gives y -1 per report. ps2mouse asks for the boot protocol (see PatchMouseDriver()),
    // mice ignoring it are detected here and read as x = x, y = wheel (no wheel)
    int dx = (int)data.x, dy = (int)data.y, wheel = (int)data.wheel;
    if (!platform.mouseWideAxes && ((wheel >= 6) || (wheel <= -6)))
    {
        if (++platform.mouseWideHits >= 2)
        {
            platform.mouseWideAxes = true;
            TRACELOG(LOG_INFO, "MOUSE: 16-bit axes detected (y read from the wheel byte)");
        }
    }
    if (platform.mouseWideAxes)
    {
        dy = wheel;
        wheel = 0;
    }

    if (!CORE.Input.Mouse.cursorLocked)
    {
        Vector2 *position = &CORE.Input.Mouse.currentPosition;
        position->x += (float)dx;
        position->y += (float)dy;
        if (position->x < 0.0f) position->x = 0.0f;
        if (position->y < 0.0f) position->y = 0.0f;
        if (position->x > (float)(CORE.Window.screen.width - 1)) position->x = (float)(CORE.Window.screen.width - 1);
        if (position->y > (float)(CORE.Window.screen.height - 1)) position->y = (float)(CORE.Window.screen.height - 1);
    }
    else
    {
        // Disabled cursor: the position keeps moving (relative mode, e.g. 3D cameras)
        CORE.Input.Mouse.currentPosition.x += (float)dx;
        CORE.Input.Mouse.currentPosition.y += (float)dy;
    }

    CORE.Input.Mouse.currentButtonState[MOUSE_BUTTON_LEFT] = (data.buttons & PS2MOUSE_BTN1)? 1 : 0;
    CORE.Input.Mouse.currentButtonState[MOUSE_BUTTON_RIGHT] = (data.buttons & PS2MOUSE_BTN2)? 1 : 0;
    CORE.Input.Mouse.currentButtonState[MOUSE_BUTTON_MIDDLE] = (data.buttons & PS2MOUSE_BTN3)? 1 : 0;
    CORE.Input.Mouse.currentWheelMove.y = (float)wheel;
}
