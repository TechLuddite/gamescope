// Symbols defined in main.cpp. The reshade test links the compositor without that file.
#include "main.hpp"
#include "rendervulkan.hpp"

#include <cfloat>

EStreamColorspace g_ForcedNV12ColorSpace = k_EStreamColorspace_Unknown;
const char *gamescope_optstring = nullptr;
const char *g_pOriginalDisplay = nullptr;
bool g_bAllowDeferredBackend = false;
int g_nCursorScaleHeight = -1;
const struct option *gamescope_options = nullptr;

std::atomic<bool> g_bRun{ true };
int g_nNestedWidth = 0;
int g_nNestedHeight = 0;
int g_nNestedRefresh = 0;
int g_nNestedUnfocusedRefresh = 0;
int g_nNestedDisplayIndex = 0;
uint32_t g_nOutputWidth = 0;
uint32_t g_nOutputHeight = 0;
int g_nOutputRefresh = 0;
bool g_bOutputHDREnabled = false;
bool g_bFullscreen = false;
bool g_bForceRelativeMouse = false;
bool g_bGrabbed = false;
float g_mouseSensitivity = 1.0f;
GamescopeUpscaleFilter g_wantedUpscaleFilter = GamescopeUpscaleFilter::LINEAR;
GamescopeUpscaleScaler g_wantedUpscaleScaler = GamescopeUpscaleScaler::AUTO;
int g_upscaleFilterSharpness = 2;
gamescope::GamescopeModeGeneration g_eGamescopeModeGeneration = gamescope::GAMESCOPE_MODE_GENERATE_CVT;
bool g_bBorderlessOutputWindow = false;
int g_nXWaylandCount = 1;
bool g_bNoTouchPointerEmulation = true;
float g_flMaxWindowScale = FLT_MAX;
uint32_t g_preferVendorID = 0;
uint32_t g_preferDeviceID = 0;
bool g_bForceCompositionRotation = false;
uint32_t g_uOutputRotation = 0;
GamescopePanelOrientation g_DesiredInternalOrientation = GAMESCOPE_PANEL_ORIENTATION_AUTO;
bool g_bForceDisableColorMgmt = false;
bool steamMode = false;
bool g_bLaunchMangoapp = false;
int g_nPreferredOutputWidth = 0;
int g_nPreferredOutputHeight = 0;
const char *g_sOutputName = nullptr;

void ShutdownGamescope()
{
	g_bRun = false;
}
