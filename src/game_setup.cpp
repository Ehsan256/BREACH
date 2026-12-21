#include "game.h"
#include "firstrun.h"
#include "screen_ao.h"
#include "basic_world.h"
#include <stdexcept>
#include "material_loader.h"
#include "vegetation.h"
#include "sky_environment.h"
#include "environment_probe.h"
#include "terrain_render.h"
#include "water_surface.h"
#include "frame_constants.h"
#include "cascaded_shadow.h"
#include "depth_mesh.h"
#include "graphics_capture.h"
#include "weather.h"
#include "level_kit.h"
#include "gfx_perf.h"
#include "game_shaders.h"
#include "classic_ak.h"
#include "pad.h"
#include "viewhand.h"
#include "level_rocket_riot.h"
#include "christmas_models.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <string>

Game* Game::s_self = nullptr;
int runClassicAkAssetTests();
int runOperatorHandsAssetTests();

void logLine(const char* fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    OutputDebugStringA(buf);

    char path[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) slash[1] = 0;
    strcat(path, "mw4.log");
    FILE* f = fopen(path, "a");
    if (f) { fputs(buf, f); fputc('\n', f); fclose(f); }
}

static unsigned int g_rnd01State = 0x8fa3c1d7u;
void rnd01Seed(unsigned int s) { g_rnd01State = s ? s : 0x8fa3c1d7u; }   // tests reseed so results don't depend on earlier suites
float rnd01() {
    unsigned int& s = g_rnd01State;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (s & 0xffffff) / 16777215.0f;
}

float rndRange(float a, float b) { return a + (b - a) * rnd01(); }

LRESULT CALLBACK Game::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Game* g = s_self;
    if (!g) return DefWindowProcA(hwnd, msg, wp, lp);
    if (msg == WM_NCCREATE) {
        g->hwnd = hwnd;
        return DefWindowProcA(hwnd, msg, wp, lp);
    }
    return g->handle(msg, wp, lp);
}

LRESULT Game::handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
            running = false;
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SIZE:
            width = (int)std::max(320L, (long)LOWORD(lp));
            height = (int)std::max(240L, (long)HIWORD(lp));
            return 0;
        case WM_SYSCOMMAND:
            if ((wp & 0xfff0) == SC_KEYMENU) return 0;
            break;
        case WM_SYSKEYDOWN:
            if(wp==VK_RETURN && (lp & LPARAM(0x20000000))) {
                if(!(lp & LPARAM(0x40000000)))toggleFullscreen();
                return 0;
            }
            break;
        case WM_KEYDOWN: {
            int vk = (int)wp;
            bool repeat = (lp & 0x40000000) != 0;
            padNoteKeyboardMouse();
            inputKey(vk, true, repeat);
            if (repeat && (vk == VK_ESCAPE || vk == VK_F11)) return 0;
            if (vk == VK_F11) toggleFullscreen();
            return 0;
        }
        case WM_KEYUP:
            inputKey((int)wp, false, false);
            return 0;
        case WM_LBUTTONDOWN:
            padNoteKeyboardMouse();
            inputKey(VK_LBUTTON, true, false);
            clicked = true;
            SetCapture(hwnd);
            return 0;
        case WM_LBUTTONUP:
            inputKey(VK_LBUTTON, false, false);
            ReleaseCapture();
            return 0;
        case WM_RBUTTONDOWN:
            inputKey(VK_RBUTTON, true, false);
            return 0;
        case WM_RBUTTONUP:
            inputKey(VK_RBUTTON, false, false);
            return 0;
        case WM_MBUTTONDOWN:
            inputKey(VK_MBUTTON, true, false);
            return 0;
        case WM_MBUTTONUP:
            inputKey(VK_MBUTTON, false, false);
            return 0;
        case WM_XBUTTONDOWN:
            inputKey(HIWORD(wp) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2, true, false);
            return TRUE;
        case WM_XBUTTONUP:
            inputKey(HIWORD(wp) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2, false, false);
            return TRUE;
        case WM_MOUSEWHEEL:
            if (armoryVisible()) armoryUi.wheel += (short)HIWORD(wp) / WHEEL_DELTA;
            else if (state==ST_MENU || pauseMenuOpen()) mu.wheel += (short)HIWORD(wp) / WHEEL_DELTA;
            else if (state == ST_PLAY) {
                int dir = ((short)HIWORD(wp) > 0) ? +1 : -1;          // wheel up = next weapon, down = previous
                if (curWeapon == W_M24 && vm.scoped) vm.zoomStep = dir > 0 ? 1 : 0;   // sniper scope: wheel = 4x / 8x
                else wheelQueue += dir;                               // applied in updateWeapons (one notch per frame)
            }
            return 0;
        case WM_MOUSEMOVE:   // C10: raw input off = ordinary pointer deltas, re-centred every move
            { static LPARAM last = 0; if (!mouseCaptured && lp != last) { last = lp; padNoteKeyboardMouse(); } }
            if (!g_set.rawInput && mouseCaptured && GetForegroundWindow() == hwnd) {
                RECT rc; GetClientRect(hwnd, &rc);
                POINT c = { (rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2 };
                int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
                if (mx != c.x || my != c.y) {
                    mouseDX += (float)(mx - c.x); mouseDY += (float)(my - c.y);
                    POINT sp = c; ClientToScreen(hwnd, &sp); SetCursorPos(sp.x, sp.y);
                }
            }
            break;
        case WM_INPUT: {
            if (g_set.rawInput && mouseCaptured && GetForegroundWindow() == hwnd) {   // C10: raw deltas (settings: raw_input)
                UINT size = 0;
                GetRawInputData((HRAWINPUT)lp, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
                if (size > 0 && size < 256) {
                    BYTE buf[256];
                    if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) == size) {
                        RAWINPUT* raw = (RAWINPUT*)buf;
                        if (raw->header.dwType == RIM_TYPEMOUSE) {
                            mouseDX += (float)raw->data.mouse.lLastX;
                            mouseDY += (float)raw->data.mouse.lLastY;
                        }
                    }
                }
            }
            return 0;
        }
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) {
                armoryFocusLost();
                if (state == ST_PLAY && shotPath.empty()) { state = ST_PAUSE; mu.pausePage = 0; mu.row = 0; mu.capturing = false; mu.confirm = 0; mu.selY = -1; captureMouse(false); }
                clearGameplayInput();
            }
            return 0;
        case WM_SETCURSOR:
            if (mouseCaptured) { SetCursor(nullptr); return TRUE; }
            break;
        case WM_ERASEBKGND:
            return 1;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

bool Game::createNativeWindow() {
    s_self = this;
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Game::wndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.hIcon = LoadIconA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(1));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = "MW4NativeEngineWindow";
    ATOM atom = RegisterClassExA(&wc);
    if (!atom) {
        logLine("RegisterClassEx failed: %lu", GetLastError());
        return false;
    }

    int reqW = DEFAULT_W, reqH = DEFAULT_H;
    bool exactCaptureSize=false;
    if (const char* rs = getenv("MW4_RES")) { int a = 0, b = 0; if (sscanf(rs, "%dx%d", &a, &b) == 2 && a >= 320 && b >= 240) { reqW = a; reqH = b;exactCaptureSize=true; } }
    const bool fullPopup = exactCaptureSize && (reqW >= GetSystemMetrics(SM_CXSCREEN) || reqH >= GetSystemMetrics(SM_CYSCREEN));
    RECT work{};SystemParametersInfoA(SPI_GETWORKAREA,0,&work,0);
    if(!exactCaptureSize) {
        reqW=std::max(320,std::min(reqW,int(work.right-work.left)-40));
        reqH=std::max(240,std::min(reqH,int(work.bottom-work.top)-80));
    }
    RECT r = {0, 0, reqW, reqH};
    if (!fullPopup) AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
    windowedStyle=WS_OVERLAPPEDWINDOW;
    RECT restore={0,0,std::max(320,std::min(DEFAULT_W,int(work.right-work.left)-80)),std::max(240,std::min(DEFAULT_H,int(work.bottom-work.top)-100))};
    AdjustWindowRect(&restore,windowedStyle,FALSE);
    const int restoreW=restore.right-restore.left,restoreH=restore.bottom-restore.top;
    windowedRect={work.left+(work.right-work.left-restoreW)/2,work.top+(work.bottom-work.top-restoreH)/2,0,0};
    windowedRect.right=windowedRect.left+restoreW;windowedRect.bottom=windowedRect.top+restoreH;
    fullscreen=fullPopup;
    SetLastError(0);
    hwnd = CreateWindowExA(0, wc.lpszClassName, "BREACH",
                           fullPopup ? (WS_POPUP | WS_VISIBLE) : WS_OVERLAPPEDWINDOW, fullPopup ? 0 : sx, fullPopup ? 0 : sy, ww, wh, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        logLine("CreateWindowEx failed: %lu (inst=%p class=%s size=%dx%d)",
                GetLastError(), (void*)hInst, wc.lpszClassName, ww, wh);
        return false;
    }
    hdc = GetDC(hwnd);
    if(g_set.fullscreen&&!exactCaptureSize&&!fullscreen)toggleFullscreen();
    ShowWindow(hwnd, serverEnabled() ? SW_SHOWMINNOACTIVE : SW_SHOW);   // dedicated server: minimised, never drawn to
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    // The initial WM_SIZE can precede the visible client area. Use its actual
    // dimensions before allocating render targets and laying out the first HUD.
    RECT client = {};
    if (GetClientRect(hwnd, &client)) {
        width = std::max(320L, client.right - client.left);
        height = std::max(240L, client.bottom - client.top);
    }

    RAWINPUTDEVICE rid = {};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x02;
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
    return true;
}

bool Game::createGLContext() {
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    pfd.iLayerType = PFD_MAIN_PLANE;
    int pf = ChoosePixelFormat(hdc, &pfd);
    if (!pf) { logLine("ChoosePixelFormat failed"); return false; }
    if (!SetPixelFormat(hdc, pf, &pfd)) { logLine("SetPixelFormat failed"); return false; }

    HGLRC temp = wglCreateContext(hdc);
    if (!temp) { logLine("wglCreateContext failed"); return false; }
    wglMakeCurrent(hdc, temp);

    auto createCtx = (PFNWGLCREATECONTEXTATTRIBSARBPROC)wglGetProcAddress("wglCreateContextAttribsARB");
    if (createCtx) {
        int attribs[] = {
            WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
            WGL_CONTEXT_MINOR_VERSION_ARB, 3,
            WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
            0
        };
        HGLRC core = createCtx(hdc, nullptr, attribs);
        if (core) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(temp);
            temp = core;
            wglMakeCurrent(hdc, temp);
        }
    }
    glrc = temp;
    if (!glLoadFunctions()) { logLine("Failed loading modern GL functions"); return false; }
    auto swapInt = (PFNWGLSWAPINTERVALEXTPROC)wglGetProcAddress("wglSwapIntervalEXT");
    if (swapInt) swapInt(getenv("MW4_NOVSYNC") ? 0 : 1);
    const char* ver = (const char*)glGetString(GL_VERSION);
    const char* ren = (const char*)glGetString(GL_RENDERER);
    logLine("GL_VERSION: %s", ver ? ver : "?");
    logLine("GL_RENDERER: %s", ren ? ren : "?");
    { extern void crashSetGpuInfo(const char*, const char*, const char*); crashSetGpuInfo((const char*)glGetString(GL_VENDOR), ren, ver); }   // crash report: GPU / driver (crash.cpp)
    return true;
}

void Game::toggleFullscreen() {
    if(!hwnd)return;
    if (!fullscreen) {
        windowedStyle = (DWORD)GetWindowLongPtrA(hwnd, GWL_STYLE);
        GetWindowRect(hwnd, &windowedRect);
        windowedPlacement.length=sizeof(windowedPlacement);
        windowedPlacementValid=GetWindowPlacement(hwnd,&windowedPlacement)!=FALSE;
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongPtrA(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        fullscreen = true;
    } else {
        SetWindowLongPtrA(hwnd, GWL_STYLE, windowedStyle);
        if(windowedPlacementValid) {
            SetWindowPlacement(hwnd,&windowedPlacement);
            SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED|SWP_SHOWWINDOW);
        } else SetWindowPos(hwnd, nullptr, windowedRect.left, windowedRect.top,
                           windowedRect.right - windowedRect.left, windowedRect.bottom - windowedRect.top,
                           SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        fullscreen = false;
    }
    g_set.fullscreen=fullscreen;g_setDirty=true;
    RECT client{};GetClientRect(hwnd,&client);
    logLine("[display] mode=%s client=%ldx%ld",fullscreen?"fullscreen":"windowed",client.right,client.bottom);
    if (mouseCaptured) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        POINT tl = {rc.left, rc.top}, br = {rc.right, rc.bottom};
        ClientToScreen(hwnd, &tl);
        ClientToScreen(hwnd, &br);
        RECT clip = {tl.x, tl.y, br.x, br.y};
        ClipCursor(&clip);
    }
}

void Game::clearGameplayInput() {
    std::memset(keys, 0, sizeof(keys));
    std::memset(pressed, 0, sizeof(pressed));
    for (int i=0;i<3;i++) mouseDown[i]=mousePressed[i]=false;
    mouseDX=mouseDY=0;wheelQueue=0;clicked=false;
    adsLatch=sprintLatch=false;fireBufT=0;actQueue=ActionQueue();
    infectionAttackCharge=infectionShareHold=0;
    infectionShareSent=false;
    player.slideBuffer=0;
    player.motion.jumpBuffer=player.motion.sprintBlockT=0;player.motion.tacWanted=player.motion.jumpWas=player.motion.sprintWas=false;player.motion.sprintPressAge=10;
    for(auto& weapon:weapons)weaponBurstCancel(weapon);
}

void Game::captureMouse(bool on) {
    if (on == mouseCaptured) return;
    clearGameplayInput();
    mouseCaptured = on;
    if (!hwnd) return;
    if (on) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        POINT tl = {rc.left, rc.top}, br = {rc.right, rc.bottom};
        ClientToScreen(hwnd, &tl);
        ClientToScreen(hwnd, &br);
        RECT clip = {tl.x, tl.y, br.x, br.y};
        ClipCursor(&clip);
        SetCursorPos((tl.x + br.x) / 2, (tl.y + br.y) / 2);
        mouseDX = mouseDY = 0;
        if (!cursorHidden) {
            while (ShowCursor(FALSE) >= 0) {}
            cursorHidden = true;
        }
    } else {
        ClipCursor(nullptr);
        if (cursorHidden) {
            while (ShowCursor(TRUE) < 0) {}
            cursorHidden = false;
        }
    }
}

// SCENE_FS is an uber shader with feature macros; the 4 variants drop the code a draw never needs (point lights on day maps, bump mapping on
// characters, skin / fabric break-up on the world). Index: 0 level full, 1 level lite, 2 actor full, 3 actor lite.
static std::string sceneFsVariant(const char* defs) {
    std::string s = loadSceneFragment(SCENE_FS);
    size_t nl = s.find('\n');
    return s.substr(0, nl + 1) + "#define F_LEGACY_ONLY\n" + defs + s.substr(nl + 1);
}

bool Game::compileShaders() {
    std::string err;
    static const char* defs[4] = { "#define F_NORMAL\n#define F_LIGHTS\n", "#define F_NORMAL\n", "#define F_OPSURF\n#define F_LIGHTS\n", "#define F_OPSURF\n" };
    const bool uber = getenv("MW4_UBER") != nullptr;          // A/B aid: every variant gets every feature (the old single shader)
    for (int i = 0; i < 4; i++) {
        std::string fs = sceneFsVariant(uber ? "#define F_NORMAL\n#define F_OPSURF\n#define F_LIGHTS\n" : defs[i]);
        if (!sceneVar[i].compile(SCENE_VS, fs.c_str(), err)) { logLine("scene shader variant %d: %s", i, err.c_str()); return false; }
    }
    std::swap(sceneShader, sceneVar[2]); sceneVarCur = 2;      // sceneShader always holds the checked-out variant (Game::sceneSelect)
    if (!shadowShader.compile(SHADOW_VS, SHADOW_FS, err)) { logLine("shadow shader: %s", err.c_str()); return false; }
    if (!compileWeaponShader(vmShader,SCENE_VS,VM_FS,err)) { logLine("vm shader: %s", err.c_str()); return false; }
    std::string skySrc = loadSkyFragment(SKY_FS);
    if (const char* sf = getenv("MW4_SKYFS")) { FILE* f = fopen(sf, "rb"); if (f) { std::string t; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) t.append(b, n); fclose(f); skySrc = t; logLine("sky shader override: %s", sf); } }   // shader iteration aid
    if (!skyShader.compile(SKY_VS, skySrc.c_str(), err)) {
        logLine("sky shader: %s",err.c_str());
        if(getenv("MW4_SKYFS")||getenv("MW4_OLDSKY"))return false;
        logLine("[sky] optimized shader unavailable; retaining legacy sky");
        skyShader.destroy();err.clear();
        if(!skyShader.compile(SKY_VS,SKY_FS,err)){logLine("legacy sky shader: %s",err.c_str());return false;}
    }
    prepareSkyEnvironment();
    return true;
}

void Game::setupFonts() {
    if (!fontBig.create("Bahnschrift", 72)) logLine("fontBig failed");
    if (!fontSmall.create("Bahnschrift", 30)) logLine("fontSmall failed");
}

void Game::applyGfxQuality() {
    if(graphicsVeryLow()){gfxQuality=0;screenAoRelease();cascadedShadowRelease();weatherRelease();}
    if (gfxQuality < 0) gfxQuality = 0;
    if (gfxQuality > 3) gfxQuality = 3;      // 3 = ULTRA (a real tier: 4096 shadows, wider camera-fit box, sharpened native output)
    if(glGenVertexArrays)for(int id=MAT_DESERT_SAND;id<MAT_COUNT;id++) {
        if(levelMeshes[id].indexCount)loadScannedMaterial(id,gfxQuality,matMaps[id]);
        else matMaps[id].destroy();
    }
    prepareEnvironmentProbe(mapIndex,gfxQuality,skyShader,sunDir,skyNight,ambient);
    terrainBeginMap(mapIndex,gfxQuality);
    terrainBakeContactAO(gfxQuality,colliders);
    waterSurfaceSetQuality(gfxQuality);
    vegetationPrepare(gfxQuality);
    if(!graphicsVeryLow())weatherPrepare(mapIndex,gfxQuality);
    if(graphicsVeryLow())releaseArsenalMaterials();
    { extern void prepareGunMaterials();setGunMaterialQuality(gfxQuality);prepareGunMaterials(); }
    post.quality = gfxQuality;
    post.sharpenNative = gfxQuality >= 3;
    {   static const float fitR[4] = {36.0f, 40.0f, 48.0f, 58.0f};    // camera-fit shadow box half extent per tier (metres)
        shadowFitRadius = fitR[gfxQuality]; }
    gfxBloom = gfxQuality >= 3 ? 0.36f : (gfxQuality == 2 ? 0.34f : (gfxQuality == 1 ? 0.26f : 0.0f));
    gfxExposure = 1.08f;
    gfxVignette = gfxQuality >= 2 ? 0.26f : (gfxQuality == 1 ? 0.20f : 0.14f);
    // Allocate once even on LOW so changing the scale slider or governor does
    // not recreate targets in a match. LOW at native resolution bypasses it;
    // scaled LOW only copies the already-tonemapped scene, without bloom.
    postEnabled = true;
    int sz = graphicsVeryLow()?512:gfxQuality >= 3 ? 4096 : (gfxQuality == 2 ? 2048 : 1024);
    if (!shadow.create(sz)) {
        if (!shadow.create(sz > 1024 ? sz / 2 : 512)) logLine("shadow map failed");
    }
    shadowBaseSize = shadow.size; updateShadowVP();      // big maps grow the shadow map (game_level.cpp)
    if (postEnabled && post.sceneFbo == 0 && width > 0 && height > 0) {
        if (post.init(width, height)) post.enabled = true;
        else { postEnabled = false; logLine("post init failed"); }
    }
}

void Game::reloadBaseMaterials() {
    LARGE_INTEGER textureStart, textureEnd, textureFrequency;
    QueryPerformanceFrequency(&textureFrequency);
    QueryPerformanceCounter(&textureStart);
    const long long textureBytesBefore = gfxTextureBytes;
    const int matSize = graphicsVeryLow()?256:1024;
    for(int id=MAT_GROUND;id<=MAT_SAND;id++)matMaps[id].destroy();
    matMaps[MAT_GROUND]   = genMaterialMaps(MAT_GROUND, matSize);
    matMaps[MAT_ASPHALT]  = genMaterialMaps(MAT_ASPHALT, matSize);
    matMaps[MAT_CONCRETE] = genMaterialMaps(MAT_CONCRETE, matSize);
    matMaps[MAT_METAL]    = genMaterialMaps(MAT_METAL, matSize);
    matMaps[MAT_WOOD]     = genMaterialMaps(MAT_WOOD, matSize);
    matMaps[MAT_SAND]     = genMaterialMaps(MAT_SAND, matSize);
    QueryPerformanceCounter(&textureEnd);
    logLine("[load] materialTextures %.1f ms | textureUpload %.2f MiB (six world sets, including mips)",
            (textureEnd.QuadPart - textureStart.QuadPart) * 1000.0 / textureFrequency.QuadPart,
            (gfxTextureBytes - textureBytesBefore) / (1024.0 * 1024.0));
    texGround = matMaps[MAT_GROUND].albedo;
    texAsphalt = matMaps[MAT_ASPHALT].albedo;
    texConcrete = matMaps[MAT_CONCRETE].albedo;
    texMetal = matMaps[MAT_METAL].albedo;
    texWood = matMaps[MAT_WOOD].albedo;
    texSand = matMaps[MAT_SAND].albedo;
    gfxVeryLowApplied=graphicsVeryLow();
    logLine("[graphics-profile] very-low=%d base-textures=%d",graphicsVeryLow()?1:0,matSize);
}

bool Game::initResources() {
    reloadBaseMaterials();
    texWhite = makeWhiteTexture();
    texSoft = texSoftParticle(64);
    texMuzzle = ::texMuzzle(128);
    texFlash = texFlashBurst(128);
    texHole = texBulletHole(64);
    texVignette = ::texVignette(256);
    texScopeMask = ::texScope(512);
    texCamo = genCamoTexture(256);
    infectionBuildMaterials();

    buildPropMeshes();
    buildLevel();
    buildWeaponMeshes();
    buildHandMeshes();
    // All peers can introduce a new weapon/skin mid-match. Prepare shared
    // procedural textures and common attachments behind the loading card,
    // rather than blocking the first visible shot or weapon switch.
    showLoading("PREPARING EQUIPMENT", .5f);
    { extern void prepareGunMaterials();setGunMaterialQuality(gfxQuality);prepareGunMaterials(); }
    { extern GLuint camoTextureId(int); for(int skin=1;skin<prog::CAMO_COUNT;skin++)camoTextureId(skin); }
    { extern GLuint viewHandGloveTex(); extern GLuint viewHandGloveNormal(); viewHandGloveTex();viewHandGloveNormal(); }
    buildViewmodelExtras();
    buildAttachmentMeshes();
    buildEnemyFaceAssets();
    { extern void prepareActorAssets(); prepareActorAssets(); }


    updateShadowVP();
    applyGfxQuality();

    if (!hud.initialized && !hud.init()) { logLine("HUD init failed"); return false; }
    if (!fx.init()) { logLine("FX init failed"); return false; }
    if (!vmFx.init()) { logLine("VM FX init failed"); return false; }
    if (!fontBig.tex) setupFonts();

    float quad[] = {-1, -1, 1, -1, 1, 1, -1, 1};
    glGenVertexArrays(1, &skyVao);
    glGenBuffers(1, &skyVbo);
    glBindVertexArray(skyVao);
    glBindBuffer(GL_ARRAY_BUFFER, skyVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glBindVertexArray(0);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glClearColor(fogColor.x, fogColor.y, fogColor.z, 1.0f);

    if (!mute) {
        if (!audio.init()) logLine("Audio init failed (continuing silent)");
        else { audio.setAmbientVolume(0.09f); applyAudioSettings(); }
    }
    return true;
}

bool Game::initApp(HINSTANCE inst, const char* cmdline) {
    hInst = inst;
    {   // started from another folder (shortcut, zip): make the relative asset paths resolve next to the exe
        char ep[MAX_PATH] = {0};
        GetModuleFileNameA(nullptr, ep, MAX_PATH);
        char* sl = strrchr(ep, '\\');
        if (sl && GetFileAttributesA("assets") == INVALID_FILE_ATTRIBUTES && GetFileAttributesA("..\\assets") == INVALID_FILE_ATTRIBUTES) {
            *sl = 0;
            SetCurrentDirectoryA(ep);
        }
    }
    std::string cmd = cmdline ? cmdline : "";
    bool menuShot = cmd.find("--menu") != std::string::npos;
    if (cmd.find("--demo") != std::string::npos) demo = true;
    if (cmd.find("--mute") != std::string::npos) mute = true;
    size_t p = cmd.find("--shot ");
    if (p != std::string::npos) {
        size_t s = p + 7;
        while (s < cmd.size() && cmd[s] == ' ') s++;
        size_t e = s;
        if (s < cmd.size() && (cmd[s] == '"' || cmd[s] == '\'')) {
            char q = cmd[s++];
            e = cmd.find(q, s);
        } else {
            e = cmd.find(' ', s);
        }
        if (e == std::string::npos) e = cmd.size();
        shotPath = cmd.substr(s, e - s);
    }
    p = cmd.find("--frames ");
    if (p != std::string::npos) shotFrame = atoi(cmd.c_str() + p + 9);
    if (!shotPath.empty() && shotFrame <= 0) shotFrame = demo ? 100 : 40;

    const bool firstRun = GetFileAttributesA(settingsPath().c_str()) == INVALID_FILE_ATTRIBUTES;   // no breach.cfg yet: pick the default preset from the GPU below
    rpg::loadDefaultConfig();                     // rpg.cfg next to the exe (created with the defaults on first run)
    settingsLoad(); infectionPreference = g_set.infectedClass;                               // breach.cfg next to the exe; command-line flags below override it
    progInit(cmdline && (strstr(cmdline, "test") || strstr(cmdline, "--bench") || strstr(cmdline, "--shot") || strstr(cmdline, "--soak")));   // tests / screenshots never write profile.dat; profile.dat: XP, classes, cosmetics (progression.h)
    // Headless tests: the loopback network suites step with Sleep(1), which waits a whole 15.6 ms default
    // timer tick. 1 ms resolution makes those waits ~15x shorter without changing any simulated time.
    // Windows drops the request when the process exits; normal play is not affected.
    if(cmdline && strstr(cmdline, "test")) timeBeginPeriod(1);
    if(cmd.find("--verylow")!=std::string::npos || (getenv("MW4_VERYLOW")&&atoi(getenv("MW4_VERYLOW"))!=0)) {
        const bool dirty=g_setDirty;settingsApplyPreset(4);g_setDirty=dirty;
    }
    else if(cmd.find("--quality ")!=std::string::npos)g_set.veryLow=false;
    gfxQuality = graphicsVeryLow()?0:g_set.quality;
    autoScale = g_set.autoScale;
    renderScale = g_set.renderScale;                 // G14: base render scale from the settings (--scale N overrides below)

    auto numArg = [&](const char* key, int def) -> int {
        size_t q = cmd.find(key);
        return q == std::string::npos ? def : atoi(cmd.c_str() + q + strlen(key));
    };
    gameMode = (GameMode)clampInt(numArg("--mode ", 0), 0, MODE_COUNT - 1);
    mapIndex = (MapId)clampInt(numArg("--map ", 0), 0, mapDefCount() - 1);   // hidden registry maps (greybox = 5) are reachable only this way
    if(cmd.find("--extraction")!=std::string::npos || gameMode==MODE_EXTRACTION) {gameMode=MODE_EXTRACTION;extern int extractionMapId();mapIndex=extractionMapId();}
    difficulty = (Difficulty)clampInt(numArg("--diff ", 1), 0, DIFF_COUNT - 1);
    pvpSel=clampInt(numArg("--pvp-mode ",PVP_TDM),0,PVP_COUNT-1);
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CASTEL)mapIndex=woodenPalaceMapId();
    if(gameMode==MODE_DEATHMATCH&&pvpRocketArenaMode(pvpSel))mapIndex=pvpSel==PVP_KNOCKOUT?knockoutMapId():rocketRiotMapId();
    if(cmdline&&strstr(cmdline,"--team blue"))net.setPreferredTeam(0);
    if(cmdline&&strstr(cmdline,"--team red"))net.setPreferredTeam(1);
    startWeapon = numArg("--weapon ", g_set.primary);     // ARSENAL choice (breach.cfg) unless --weapon N overrides it for this run
    g_set.skin = clampInt(numArg("--operator ",g_set.skin),0,SKIN_COUNT-1);
    faceArg = numArg("--face ", -1);
    gfxQuality = clampInt(numArg("--quality ", gfxQuality), 0, 3);
    if(graphicsVeryLow())gfxQuality=0;
    { size_t ip = cmd.find("--ip "); if (ip != std::string::npos) { netChoice = 2; joinIp = cmd.substr(ip + 5, cmd.find(' ', ip + 5) == std::string::npos ? std::string::npos : cmd.find(' ', ip + 5) - ip - 5); } }
    { char un[64] = {0}; DWORD unl = sizeof(un); if (GetUserNameA(un, &unl) && un[0]) playerName = un; }   // distinct default per PC
    if (cmd.find("--noscale") != std::string::npos) autoScale = false;
    { size_t sp = cmd.find("--scale "); if (sp != std::string::npos) { renderScale = clampf((float)atof(cmd.c_str() + sp + 8), 0.4f, 1.0f); autoScale = false; } }
    if (cmd.find("--bench") != std::string::npos) benchInit(cmd);      // gfx_perf.cpp: fixed camera path on a few maps, avg / p95 frame ms + draw calls to mw4.log
    if (cmd.find("--net host") != std::string::npos) netChoice = 1;
    if (cmd.find("--net join") != std::string::npos) netChoice = 2;
    if (cmd.find("--team") != std::string::npos) netMode = 1;
    if (cmd.find("--coop") != std::string::npos) netMode = 0;
    netOverlay=getenv("MW4_NETDBG")!=nullptr;
    if (cmd.find("--noai") != std::string::npos) hostilesEnabled = false;
    if (cmd.find("--aidebug") != std::string::npos) aiDebug = true;
    if (cmd.find("--ads") != std::string::npos) demoAds = true;
    if (cmd.find("--static") != std::string::npos) demoStatic = true;      // demo screenshots without the auto-fire (deterministic A/B frames)
    if (cmd.find("--reload") != std::string::npos) demoReload = true;
    if (cmd.find("--coltest") != std::string::npos) colTest = true;
    {
        size_t fp = cmd.find("--freecam ");
        if (fp != std::string::npos) {
            float v[5] = {0, 40, 0, 0, -1.2f};
            sscanf(cmd.c_str() + fp + 10, "%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4]);
            freecam = true; freecamPos = Vec3(v[0], v[1], v[2]);
            freecamYaw = v[3]; freecamPitch = v[4];
        }
    }

    QueryPerformanceFrequency(&perfFreq);
    QueryPerformanceCounter(&perfLast);

    if (!createNativeWindow()) return false;
    if (!createGLContext()) return false;
    glLogEnvironment();   // graphics overhaul (Phase 0): GL environment + VRAM + extension report into mw4.log
    {   // first run on this PC: choose the default preset from GL_RENDERER (integrated GPU -> MEDIUM at 0.85 scale with the governor on)
        const char* gr = (const char*)glGetString(GL_RENDERER);
        int cls = gfxClassifyGpu(gr);
        logLine("GPU class %d (%s)%s", cls, gr ? gr : "?", firstRun ? ", first run" : "");
        const bool flagged = graphicsVeryLow() || cmd.find("--quality ") != std::string::npos || cmd.find("--scale ") != std::string::npos || cmd.find("--noscale") != std::string::npos || benchActive();
        if (firstRun && cls != 0 && !flagged) {
            int q; float sc; bool gov;
            gfxPresetForGpu(cls, q, sc, gov);
            g_set.quality = q; g_set.renderScale = sc; g_set.autoScale = gov; g_setDirty = true;
            gfxQuality = q; renderScale = sc; autoScale = gov;
            settingsSave();
            logLine("first-run GPU preset: quality %d, render scale %.2f, dynamic resolution %s", q, sc, gov ? "on" : "off");
        }
    }
    if (!mute && !demo && shotPath.empty() && !menuShot && !benchActive()) {   // first-run consent box, crash notice, opt-in update check (firstrun.cpp, crash.cpp)
        extern bool crashPreviousRunCrashed(std::string&); extern int updateCheckRun();
        std::string cs;
        const bool crashed = crashPreviousRunCrashed(cs);
        if (crashed) logLine("[crash] previous run crashed: %s", cs.c_str());
        welcomeOpen(firstRunPrepare(firstRun, crashed, width, height, g_set.quality, (const char*)glGetString(GL_RENDERER)));   // drawn over the main menu
        updateCheckRun();   // returns immediately unless breach_update.cfg has enabled=1
    }
    if (!compileShaders()) return false;
    if (hud.init()) { setupFonts(); showLoading("STARTING UP", .15f); }   // first frame: a loading card instead of a black window while textures load
    if (!initResources()) return false;
    if (colTest) { runCollisionTests(); if (shotPath.empty()) running = false; }

    resetGame();
    state = ST_MENU;
    if(netChoice!=0 && !demo && cmd.find("--play")==std::string::npos && !getenv("MW4_MENUPAGE")) {
        if(netChoice==1) { menuGo(2); menuSetRole(1); }
        else { lobbyOpen(); lobbyAddr=joinIp; }
    }
    player.pos = Vec3(0, 0, 25);
    player.yaw = 0;
    player.pitch = 0;

    if (menuShot) {
        state = ST_MENU;
        logLine("Menu screenshot mode, frame %d", shotFrame);
    } else if (cmd.find("--play") != std::string::npos) {
        deploy();captureMouse(shotPath.empty());
    } else if (demo) {
        deploy();
        captureMouse(false);
        enemies.clear();
        player.pos = Vec3(0, 0, 19);
        player.vel = Vec3(0, 0, 0);
        player.yaw = 0.04f;
        player.pitch = 0.0f;
        if(gameMode!=MODE_EXTRACTION) {weapons[W_M4].mag = 30;weapons[W_M4].reserve = 120;}
        // Offline render fixtures can inspect the Evolution-only models without
        // changing inventory eligibility or a live match's assigned stage.
        if (pvpEvolutionAllowedWeapon(startWeapon)) {
            curWeapon = startWeapon;
            weapons[curWeapon].switchTimer = 0.0f;
            if(gameMode!=MODE_EXTRACTION) {weapons[curWeapon].mag = WEAPONS[curWeapon].magSize;weapons[curWeapon].reserve = WEAPONS[curWeapon].maxReserve;}
            logLine("[weapon-capture] selected=%d name=%s",curWeapon,WEAPONS[curWeapon].name);
        }
        if (demoReload && curWeapon != W_KATANA && gameMode!=MODE_EXTRACTION) {
            weapons[curWeapon].mag = 0;
            weapons[curWeapon].reserve = WEAPONS[curWeapon].maxReserve;
        }
        if ((int)mapIndex != 0) player.pos = playerSpawn;
        if (freecam) { player.yaw = freecamYaw; player.pitch = freecamPitch; }
        if (faceArg >= 0) {
            demoStatic = true;
            enemies.clear();
            for (int i = 0; i < 3; i++) {
                Enemy e;
                if (const char* zk = getenv("MW4_ZFACE")) e = makeZombie(clampInt(atoi(zk) + i, 0, ZK_COUNT - 1), Vec3(0, 0, 0));   // debug: zombie kinds instead of soldiers
                e.pos = Vec3((float)(i - 1) * 0.9f, 0, -6.0f);
                e.faceId = clampInt(faceArg + i, 0, FACE_COUNT - 1);
                e.yaw = 3.14159265f;
                e.walkPhase = (float)i * 1.3f;
                e.passive = true;
                if(const char* weapon=getenv("MW4_FACEWEAPON")) {
                    char* end=nullptr;long w=strtol(weapon,&end,10);
                    if(!*weapon||*end||w<0||w>=WEAPON_COUNT)throw std::runtime_error("Invalid face-scene weapon ID");
                    e.operatorId=isSignatureWeapon(int(w))?int(w)-W_SPECTRE:i%SKIN_COUNT;e.operatorWeapon=int(w);
                    e.targetId=-2; // Same fixed-facing convention as MW4_LINEUP; passive AI must not turn this fixture.
                    if(const char* yaw=getenv("MW4_FACEYAW"))e.yaw=clampf(float(atof(yaw)),-6.3f,6.3f);
                    if(const char* pose=getenv("MW4_FACEPOSE")) {
                        int flags=atoi(pose);e.presentation.flags=flags&(WP_AIM|WP_RELOAD|WP_EMPTY);
                        if(flags&WP_RELOAD){e.presentation.phase=RP_MAG_IN;e.presentation.phaseU=550;}
                    }
                    e.animAim=(e.presentation.flags&WP_AIM)?1.f:.7f;
                    if(i==0)logLine("[arsenal-world] weapon=%d actors=3 pose=%d",int(w),e.presentation.flags);
                }
                enemies.push_back(e);
            }
            player.pos = Vec3(0, 0, -6.0f + (getenv("MW4_FACEDIST") ? (float)atof(getenv("MW4_FACEDIST")) : 1.5f));   // MW4_FACEDIST=metres: debug viewing distance
            player.eye = player.eyeTarget = 1.66f;
            player.yaw = 0.0f;
            player.pitch = 0.0f;
            mouseDown[0] = false;
        }
        if(gameMode==MODE_EXTRACTION) {mouseDown[0]=false;enemies.clear();return true;}
        int spots[3][2] = {{0, -8}, {-4, -13}, {5, -16}};
        if (faceArg >= 0) { mouseDown[0] = false; logLine("Demo face mode active, frame %d", shotFrame); return true; }
        for (int i = 0; i < 3; i++) {
            Enemy e;
            e.pos = Vec3((float)spots[i][0], 0, (float)spots[i][1]);
            e.maxHealth = e.health = 100;
            e.passive = true;
            e.yaw = atan2f(-(player.pos.x - e.pos.x), -(player.pos.z - e.pos.z));
            e.walkPhase = i * 1.7f;
            e.lastSeen = player.pos;
            enemies.push_back(e);
        }
        enemyDebugPowerups();
        enemyDebugLineup();      // MW4_LINEUP="0,1,z3,..." replaces the demo enemies by a row of enemy types (screenshots; enemy_types.cpp)
        mouseDown[0] = !demoStatic;
        logLine("Demo mode active, screenshot frame %d", shotFrame);
    }
    if (getenv("MW4_PAUSE") && !menuShot) {                // screenshot hook: MW4_PAUSE=1 pause menu, =2 pause > settings, MW4_MENUPAGE sets the tab,row
        state = ST_PAUSE; captureMouse(false);
        mu.pausePage = clampInt(atoi(getenv("MW4_PAUSE"))-1,0,2);
        if (const char* mp = getenv("MW4_MENUPAGE")) { int pg = 0, tb = 0, rw = 0; sscanf(mp, "%d,%d,%d", &pg, &tb, &rw); mu.tab = clampInt(tb, 0, 6); mu.row = rw; }
    }
    if (getenv("MW4_OPERATOR_MENU")) {
        mu.operatorChoosing = true;
        mu.operatorChoice = clampInt(atoi(getenv("MW4_OPERATOR_MENU")), 0, SKIN_COUNT-1);
    }
    return true;
}

void Game::saveScreenshot(const char* path) {
    int w = width, h = height;
    GLint savedReadFramebuffer=0;
    const bool previewCapture=getenv("MW4_ARMORY_PREVIEW")!=nullptr;
    if(previewCapture) {
        char* end=nullptr;const char* requested=getenv("MW4_ARMORY_PREVIEW");long selected=strtol(requested,&end,10);
        if(!*requested||*end||selected<0||selected>=WEAPON_COUNT)throw std::runtime_error("Invalid preview weapon ID");
        if(runArmoryPreviewTests(*this))throw std::runtime_error("Live Armory preview validation failed");
        armory::WeaponConfig config;config.weapon=int(selected);
        int variant=getenv("MW4_ARMORY_PREVIEW_VARIANT")?atoi(getenv("MW4_ARMORY_PREVIEW_VARIANT")):0;
        auto equip=[&](int slot,int id){if(armory::compatible(config.weapon,slot,id))config.attachments[slot]=id;};
        if(variant==1){
            int optic=armory::ATT_STOCK;
            for(int candidate:{armory::ACOG,armory::RED_DOT,armory::SCOPE,armory::IRON_SIGHT}) {
                const auto* def=armory::attachmentDef(candidate);
                if(armory::compatible(config.weapon,armory::OPTIC,candidate)&&def&&def->optic!=weaponStockOptic(config.weapon)){optic=candidate;break;}
            }
            if(optic==armory::ATT_STOCK)throw std::runtime_error("Preview weapon has no alternate compatible optic");
            equip(armory::OPTIC,optic);
        }
        else if(variant==2){
            equip(armory::BARREL,armory::LONG_BARREL);equip(armory::STOCK,armory::STABLE_STOCK);equip(armory::MAGAZINE,armory::EXTENDED_MAG);equip(armory::MUZZLE,armory::COMPENSATOR);
            bool changed=false;for(int attachment:config.attachments)changed|=attachment!=armory::ATT_STOCK;
            if(!changed)config.skin=1; // Models with cosmetic-only zones still get a distinct permitted preview.
        }
        else if(variant==3){config.skin=3;config.charm=0;config.stickers[0]=1;}
        else if(variant!=0)throw std::runtime_error("Invalid preview variant");
        if(armory::normalize(config)!=0||!armoryPreviewTexture(*this,config,1.15f,-.12f,1,w,h))throw std::runtime_error("Preview capture target failed");
        glGetIntegerv(0x8CAA,&savedReadFramebuffer);glBindFramebuffer(0x8CA8,armoryPreview.fbo);
        logLine("[arsenal-preview] rendered=%d variant=%d checks=pass optic=%d magazine=%d skin=%d",config.weapon,variant,config.attachments[armory::OPTIC],config.attachments[armory::MAGAZINE],config.skin);
    }
    if(getenv("MW4_SHOT_TRACE")) {
        GLint readFbo=0,drawFbo=0,readBuffer=0;glGetIntegerv(0x8CAA,&readFbo);glGetIntegerv(0x8CA6,&drawFbo);glGetIntegerv(GL_READ_BUFFER,&readBuffer);
        logLine("[shot-trace] read=%d draw=%d buffer=0x%x size=%dx%d error=0x%x",readFbo,drawFbo,readBuffer,w,h,glGetError());
    }
    std::vector<unsigned char> pix((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    // Complete queued rendering before reading evidence on a private WGL desktop.
    glFinish();
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pix.data());
    if(getenv("MW4_SHOT_TRACE"))logLine("[shot-trace] read error=0x%x",glGetError());
    if(getenv("MW4_SHOT_TRACE")&&!previewCapture&&post.sceneFbo) {
        GLint readFbo=0;glGetIntegerv(0x8CAA,&readFbo);
        std::vector<unsigned char> scene(pix.size());glBindFramebuffer(0x8CA8,post.sceneFbo);
        glReadPixels(0,0,w,h,GL_RGB,GL_UNSIGNED_BYTE,scene.data());
        logLine("[shot-trace] scene fbo=%u color=%u quad=%u composite=%u rect=%dx%d error=0x%x",post.sceneFbo,post.sceneColor,post.quadVao,post.compositeShader.prog,post.rw,post.rh,glGetError());
        glBindFramebuffer(0x8CA8,readFbo);
        const std::string file=std::string(path)+".scene.ppm";
        if(FILE* dump=fopen(file.c_str(),"wb")){fprintf(dump,"P6\n%d %d\n255\n",w,h);for(int y=h-1;y>=0;y--)fwrite(scene.data()+size_t(y)*w*3,1,size_t(w)*3,dump);fclose(dump);}
    }

    if(previewCapture)glBindFramebuffer(0x8CA8,savedReadFramebuffer);
    int rowSize = (w * 3 + 3) & ~3;
    int dataSize = rowSize * h;
    FILE* f = fopen(path, "wb");
    if (!f) { logLine("Could not write screenshot: %s", path); return; }
    unsigned char hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    int fileSize = 54 + dataSize;
    memcpy(hdr + 2, &fileSize, 4);
    int off = 54;
    memcpy(hdr + 10, &off, 4);
    int hs = 40;
    memcpy(hdr + 14, &hs, 4);
    memcpy(hdr + 18, &w, 4);
    memcpy(hdr + 22, &h, 4);
    short planes = 1, bpp = 24;
    memcpy(hdr + 26, &planes, 2);
    memcpy(hdr + 28, &bpp, 2);
    memcpy(hdr + 34, &dataSize, 4);
    fwrite(hdr, 1, 54, f);
    std::vector<unsigned char> row(rowSize, 0);
    for (int y = 0; y < h; y++) {
        const unsigned char* src = pix.data() + (size_t)y * w * 3;
        for (int x = 0; x < w; x++) {
            row[x*3+0] = src[x*3+2];
            row[x*3+1] = src[x*3+1];
            row[x*3+2] = src[x*3+0];
        }
        fwrite(row.data(), 1, rowSize, f);
    }
    fclose(f);
    logLine("Screenshot saved: %s (%dx%d)", path, w, h);
    logLine("[weapon-capture] rendered=%d shots=%d name=%s",curWeapon,std::max(presentationShots,hfx.stats.shotsFired),WEAPONS[curWeapon].name);
    if(getenv("MW4_RELOADT")) {
        const auto& state=weapons[curWeapon];
        logLine("[weapon-capture] reload=%d frozen=%d phase=%d fraction=%.5f",state.reloading?1:0,state.rl.dbgFrozen?1:0,state.rl.phase,state.rl.total>0?state.rl.t/state.rl.total:0);
    }
    if(const char* selected=getenv("MW4_FACEWEAPON")) {
        const int weapon=atoi(selected);int actors=0;
        for(const auto& e:enemies)if(e.operatorId>=0&&e.operatorWeapon==weapon)actors++;
        logLine("[arsenal-world] rendered=%d actors=%d",weapon,actors);
        const int flags=getenv("MW4_FACEPOSE")?atoi(getenv("MW4_FACEPOSE")):0;
        const float yaw=getenv("MW4_FACEYAW")?float(atof(getenv("MW4_FACEYAW"))):PI;
        int posed=0;for(const auto& e:enemies)if(e.operatorWeapon==weapon&&e.presentation.flags==flags&&std::fabs(e.yaw-yaw)<.001f&&std::fabs(e.animAim-((flags&WP_AIM)?1.f:.7f))<.01f)posed++;
        logLine("[arsenal-world] pose-verified=%d flags=%d yaw=%.3f",posed,flags,yaw);
    }
}

void Game::shutdown() {
    if(glrc)glDeleteTextures(INFECTION_CLASS_COUNT,infectionPortraits);
    christmasReleasePresentation(this);
    screenAoRelease();
    basicWorldRelease();
    extern void dust2Clear();dust2Clear();
    if (g_setDirty) settingsSave();   // settings are normally saved right after each change; this is the safety net on exit
    if (prog::g_profDirty) prog::profileSave(); // Includes pending XP and retriable Armory edits; read-only sessions remain protected.
    net.leave();   // tell the host we're gone (BYE) instead of leaving a ghost player behind
    audio.shutdown();
    sceneSelect(2);releasePhysicalSceneShaders();
    vegetationRelease();terrainRelease();waterSurfaceRelease();releaseShadowDepthBatches();cascadedShadowRelease();frameConstantsRelease();releaseSkyEnvironment();releaseEnvironmentProbe();weatherRelease();levelChunksClear();
    classicAkDestroyTexture();
    g_viewHands.destroy();
    for (int i = 0; i < MAT_COUNT; i++) levelMeshes[i].destroy();
    for (int i = MAT_DESERT_SAND; i < MAT_COUNT; i++) matMaps[i].destroy();
    cubeMesh.destroy();
    infectionParasiteMesh.destroy();
    cylMesh.destroy();
    sphereMesh.destroy();
    for (int w = 0; w < WEAPON_COUNT; w++) for (int i = 0; i < VMM_COUNT; i++) vmGun[w][i].destroy();
    vmHandMesh.destroy();
    vmMagMesh.destroy();
    for (int w = 0; w < WEAPON_COUNT; w++) vmMag[w].destroy();
    for(int i=0;i<SIGNATURE_COUNT;i++) { vmSignatureGlass[i].destroy(); if(signatureArt[i].id) glDeleteTextures(1,&signatureArt[i].id); }
    vmBastionCover.destroy();
    for(auto& m:exMaterials)m.destroy(); exHeli.destroy(); exRotor.destroy(); exRing.destroy(); extractionDestroyMeshes();
    vmHandG22.destroy();
    vmHandG22Sleeve.destroy();
    vmHandKR.destroy();
    vmHandKRSleeve.destroy();
    for (int i = 0; i < FACE_COUNT; i++) faceMeshes[i].destroy();
    if (faceSheet.id) glDeleteTextures(1, &faceSheet.id);
    if (skyVbo) glDeleteBuffers(1, &skyVbo);
    if (skyVao) glDeleteVertexArrays(1, &skyVao);
    if (glrc) {
        sentryRenderRelease();
        armoryPreview.destroy();
        releaseArsenalMaterials();
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(glrc);
        glrc = nullptr;
    }
    if (hdc) { ReleaseDC(hwnd, hdc); hdc = nullptr; }
    if (hwnd) { DestroyWindow(hwnd); hwnd = nullptr; }
    UnregisterClassA("MW4NativeEngineWindow", hInst);
    s_self = nullptr;
}

Game::~Game() {}

struct CrashScope { CrashScope(); ~CrashScope(); };   // crash.cpp: crash handler + memory log
int runRpgTests(Game&); int runRpgNetTests(Game&);
int Game::run(HINSTANCE inst, const char* cmdline) {
    CrashScope crashScope;
    if(cmdline&&strstr(cmdline,"--graphicstest")){extern int runGraphicsTests();return runGraphicsTests()?1:0;}
    serverSetup(cmdline);                                        // server.cpp: --server (dedicated) / --console (admin console)
    if(cmdline && strstr(cmdline,"--deagle-nettest"))return runDeagleNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--classic-ak-assets-test"))return runClassicAkAssetTests()?1:0;
    if(cmdline && strstr(cmdline,"--operator-hands-assets-test"))return runOperatorHandsAssetTests()?1:0;
    if(cmdline && strstr(cmdline,"--operator-hands-test"))return runOperatorHandsTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--classic-ak-test"))return runClassicAkTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--deagle-test"))return runDeagleTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--sentry-test")){extern int runSentryTests(Game&);return runSentryTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--coop-tactics-test")){extern int runCoopTacticsTests(Game&);return runCoopTacticsTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--run-progress-test")){extern int runProgressTests(Game&);return runProgressTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--host-handoff-test")){extern int runHostHandoffTests(Game&);return runHostHandoffTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--squad-test"))return runSquadSupportTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--wave-support-test"))return runWaveSupportTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--pve-balance-test")){extern int runPveBalanceTests(Game&);return runPveBalanceTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--recovery-test")){extern int runPlayerRecoveryTests(Game&);return runPlayerRecoveryTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--extraction-nettest")) return runExtractionNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--extraction-combat-nettest")) return runExtractionCombatNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--lan-overhaul-test")) {extern int runLanOverhaulTests(Game&);return runLanOverhaulTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--extraction-test")) return runExtractionTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--native-polish-test")){extern int runNativePolishTests(Game&);return runNativePolishTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--anti-air-nettest"))return runAntiAirNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--palace-nettest"))return runPalaceHazardNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--death-race-nettest"))return runDeathRaceNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--death-race-test"))return (runDeathRaceTests()+runDeathRaceGameTests(*this))?1:0;
    if(cmdline && strstr(cmdline,"--train-nettest"))return runTrainNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--train-map-test"))return runTrainMapTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--train-test"))return (runTrainModeTests()+runTrainGameTests(*this))?1:0;
    if(cmdline && strstr(cmdline,"--structure-nettest"))return runPalaceStructureNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--structure-test"))return runPalaceStructureTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--palace-hazard-test"))return runPalaceHazardTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--palace-test"))return runWoodenPalaceTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--rpg-test"))return (runRpgTests(*this)+runRpgNetTests(*this))?1:0;
    if(cmdline && strstr(cmdline,"--combat-reaction-test"))return runCombatReactionTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--castel-nettest"))return runCastelNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--castel-test"))return runCastelTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--anti-air-test"))return runAntiAirTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--gunship-nettest"))return runGunshipNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--gunship-test"))return runGunshipTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--air-support-nettest"))return runAirSupportNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--air-support-test"))return runAirSupportTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--air-fx-test"))return runAirEffectsTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--ww2-nettest"))return runWorldWarNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--ww2-test"))return runWorldWarTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--evolution-nettest"))return runPvpEvolutionNetTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--evolution-expansion-test")){extern int runEvolutionExpansionTests();return runEvolutionExpansionTests()?1:0;}
    if(cmdline && strstr(cmdline,"--arsenal-model-test")){extern int runArsenalModelTests();return runArsenalModelTests()?1:0;}
    if(cmdline && strstr(cmdline,"--evolution-test"))return runPvpEvolutionTests(*this)?1:0;
    if(cmdline && strstr(cmdline,"--sirocco-test")){extern int runSiroccoTests(Game&);return runSiroccoTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--pool-test")){extern int runPoolTests(Game&);return runPoolTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--shipment-source-test")){extern int runShipmentSourceTests(Game&);return runShipmentSourceTests(*this)?1:0;}
    if(cmdline && strstr(cmdline,"--knife-test")){extern int runKnifeTests(Game&);return runKnifeTests(*this)?1:0;}   // throwing knives (knife_test.cpp)
    if(cmdline&&strstr(cmdline,"--hands-test"))return runHandsTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--christmas-test"))return runChristmasTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--christmas-audio-test"))return runChristmasAudioTests()?1:0;
    if(cmdline&&strstr(cmdline,"--christmas-presentation-test")){extern int runChristmasPresentationTests();return runChristmasPresentationTests()?1:0;}
    if(cmdline&&strstr(cmdline,"--christmas-audit-test")){extern int runChristmasAuditGameTests(Game&);return runChristmasAuditGameTests(*this)?1:0;}
    if(cmdline&&strstr(cmdline,"--christmas-game-test"))return runChristmasGameTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--christmas-nettest"))return runChristmasNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--christmas-world-test"))return runChristmasWorldTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--christmas-structure-test"))return runChristmasStructureTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--christmas-structure-nettest"))return runChristmasStructureNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--knockout-test"))return runKnockoutTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--knockout-nettest"))return runKnockoutNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--knockout-combat-test"))return runKnockoutCombatTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--knockout-integration-test"))return runKnockoutIntegrationTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--rocket-riot-event-test"))return runRocketRiotEventTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--rocket-riot-event-nettest"))return runRocketRiotEventNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--rocket-riot-movement-test"))return runRocketRiotMovementTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--rocket-riot-nettest"))return runRocketRiotNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--rocket-riot-arena-test"))return runRocketRiotArenaTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--rocket-riot-game-test"))return runRocketRiotGameTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--rocket-riot-test"))return runRocketRiotTests()?1:0;
    if(cmdline&&strstr(cmdline,"--juggernaut-nettest"))return runJuggernautNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--juggernaut-game-test"))return runJuggernautGameTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--juggernaut-test"))return runJuggernautTests()?1:0;
    if(cmdline&&strstr(cmdline,"--hunt-nettest"))return runHuntNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--hunt-world-test"))return runHuntWorldTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--hunt-test"))return (runHuntTests(*this)+runHuntGameTests(*this))?1:0;
    if (cmdline && strstr(cmdline, "--pvp-perf-test")) { extern int runPvpPerfTests(Game&); return runPvpPerfTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--alltests")) return runAllTests() ? 1 : 0;   // alltests.cpp
    if (cmdline && strstr(cmdline, "--menu-test")) return runMenuTests() ? 1 : 0;
    if (cmdline && strstr(cmdline, "--bodytest")) { extern int runBodyTests(Game&); return runBodyTests(*this) ? 1 : 0; }   // third-person body + locomotion packets (body_graph_test.cpp)
    if (cmdline && strstr(cmdline, "--movetest")) { extern int runMoveTests(Game&); return runMoveTests(*this) ? 1 : 0; }   // movement controller (locomotion_test.cpp)
    if (cmdline && strstr(cmdline, "--bottest")) { extern int runBotTests(Game&); return runBotTests(*this) ? 1 : 0; }   // scripted bot matches (bot_test.cpp)
    if (cmdline && strstr(cmdline, "--padtest")) { extern int runPadTests(); return runPadTests() ? 1 : 0; }   // controller math (pad_test.cpp)
    if (cmdline && strstr(cmdline, "--tutorialtest")) { extern int runTutorialTests(); return runTutorialTests() ? 1 : 0; }   // tutorial step engine (tutorial.cpp)
    if (cmdline && strstr(cmdline, "--netxtest")) return runNetxTests() ? 1 : 0;   // headless network extras test (netx_test.cpp)
    if (cmdline && strstr(cmdline, "--nettest")) return runNetTests() ? 1 : 0;   // headless network test (net_test.cpp)
    if (cmdline && strstr(cmdline, "--lobbytest")) return runLobbyTests() ? 1 : 0;   // headless lobby browser test (lobby_test.cpp)
    if (cmdline && strstr(cmdline, "--armory-test")) { extern int runArmoryIntegrationTests(Game&); return runArmoryIntegrationTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--progtest")) { extern int runProgTests(); return runProgTests() ? 1 : 0; }   // headless progression test (prog_test.cpp)
    if (cmdline && strstr(cmdline, "--settingstest")) return runSettingsTests() ? 1 : 0;   // headless settings test (settings_test.cpp)
    if (cmdline && strstr(cmdline, "--reloadtest")) {   // headless weapon / reload logic test (weapon_test.cpp), results in mw4.log
        return runReloadTests() ? 1 : 0;
    }
    if (cmdline && strstr(cmdline, "--zombietest")) {   // headless zombie mode test (zombie_test.cpp), results in mw4.log
        return runZombieTests() ? 1 : 0;
    }
    if (cmdline && strstr(cmdline, "--maptest")) {      // headless map sanity test (level_maptest.cpp), results in mw4.log
        extern int runMapTests(Game&);
        return runMapTests(*this) ? 1 : 0;
    }
    if (cmdline && strstr(cmdline, "--relaytest")) { extern int runRelayTests(Game&); return runRelayTests(*this) ? 1 : 0; }   // RELAY TOWER map test (level_relay_test.cpp)
    if (cmdline && strstr(cmdline, "--raidtest")) { extern int runRaidTests(Game&); return runRaidTests(*this) ? 1 : 0; }   // SALTWIND VILLA map test (level_raid_test.cpp)
    if (cmdline && strstr(cmdline, "--traveltest")) {   // headless ladder / kill volume / collider flag / water / debris test (traversal.cpp)
        return runTraversalTests() ? 1 : 0;
    }
    if (cmdline && strstr(cmdline, "--hudtest")) { extern int runHudTests(); return runHudTests() ? 1 : 0; }   // headless HUD layout test (hud_layout_test.cpp)
    if (cmdline && strstr(cmdline, "--upgradetest")) return runUpgradeTests(*this) ? 1 : 0;   // headless weapon upgrade test (upgrade_test.cpp)
    if (cmdline && strstr(cmdline, "--modetest")) return runModeTests(*this) ? 1 : 0;   // headless S&D / KC / HP / streak / perk test (modes_test.cpp)
    if (cmdline && strstr(cmdline, "--matchsettingstest")) { extern int runMatchSettingsTests(Game&); return runMatchSettingsTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--mutatorstest")) { extern int runMutatorsTests(Game&); return runMutatorsTests(*this) ? 1 : 0; }
    if(cmdline&&strstr(cmdline,"--evolutionarcadetest"))return runEvolutionArcadeTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--evolutionarcadenettest"))return runEvolutionArcadeNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--evolutiondognettest"))return runEvolutionDogNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--evolutiondogtest"))return runEvolutionDogTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--evolutiondecoytest"))return runEvolutionDecoyTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--evolutiondecoynettest"))return runEvolutionDecoyNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--evolutionchaostest"))return runEvolutionChaosTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--evolutionchaosnettest"))return runEvolutionChaosNetTests(*this)?1:0;
    if(cmdline&&strstr(cmdline,"--evolutionreplaytest")){extern int runEvolutionReplayTests(Game&);return runEvolutionReplayTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-expansion-test")) { extern int runInfectionExpansionTests(Game&); return runInfectionExpansionTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--infection-expansion-nettest")) { extern int runInfectionExpansionNetTests(Game&); return runInfectionExpansionNetTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--infection-screamer-test")) { extern int runInfectionScreamerTests(Game&); return runInfectionScreamerTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--infection-loadout-test")) { extern int runInfectionLoadoutTests(Game&); return runInfectionLoadoutTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--infection-test")) { extern int runInfectionTests(Game&); return runInfectionTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--pvptest")) return runPvpTests(*this) ? 1 : 0;   // headless PvP test (pvp_test.cpp)
    if (cmdline && strstr(cmdline, "--pvp-health-test")) { extern int runPvpHealthTests(Game&); return runPvpHealthTests(*this) ? 1 : 0; }
    if (cmdline && strstr(cmdline, "--pvp-nettest")) return runPvpNetTests(*this) ? 1 : 0;
    if (cmdline && strstr(cmdline, "--pvp-social-test")) return (runPvpTeamworkTests(*this)+runPvpPostMatchTests(*this)) ? 1 : 0;
    if (cmdline && strstr(cmdline, "--pvp-social-nettest")) return runPvpSocialNetTests(*this) ? 1 : 0;
    if (cmdline && strstr(cmdline, "--experience-test")) {extern int runPlayerExperienceTests(Game&);return runPlayerExperienceTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--ballistic-cover-test")) {extern int runBallisticCoverTests(Game&);return runBallisticCoverTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--dshk-test")) {extern int runDshkTests(Game&);return runDshkTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infected-body-test")) {extern int runInfectedBodyTests(Game&);return runInfectedBodyTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-predator-test")) {extern int runInfectionPredatorTests(Game&);return runInfectionPredatorTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-window-test")) {extern int runInfectionWindowTests(Game&);return runInfectionWindowTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-knightmare-test")) {extern int runInfectionKnightmareTests(Game&);return runInfectionKnightmareTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-teleporter-test")) {extern int runInfectionTeleporterTests(Game&);return runInfectionTeleporterTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-teleport-flow-test")) {extern int runInfectionTeleportFlowTests(Game&);return runInfectionTeleportFlowTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--loadout-test")) return runLoadoutTests(*this) ? 1 : 0;
    if (cmdline && strstr(cmdline, "--infection-poison-test")) {extern int runInfectionPoisonTests(Game&);return runInfectionPoisonTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-frame-test")) {extern int runInfectionFrameTests(Game&);return runInfectionFrameTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-pursuit-test")) {extern int runInfectionPursuitTests(Game&);return runInfectionPursuitTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--night-city-test")) {extern int runNightCityTests(Game&);return runNightCityTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-shifter-test")) {extern int runInfectionShifterTests(Game&);return runInfectionShifterTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-mind-test")) {extern int runInfectionMindTests(Game&);return runInfectionMindTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-stalker-test")) {extern int runInfectionStalkerTests(Game&);return runInfectionStalkerTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-grapple-flow-test")) {extern int runInfectionGrappleFlowTests(Game&);return runInfectionGrappleFlowTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--infection-harpy-test")) {extern int runInfectionHarpyTests(Game&);return runInfectionHarpyTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--melee-regression-test")) {extern int runMeleeRegressionTests(Game&);return runMeleeRegressionTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--katana-net-test")) {extern int runKatanaNetTests(Game&);return runKatanaNetTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--katana-dash-test")) {extern int runKatanaDashTests(Game&);return runKatanaDashTests(*this)?1:0;}
    if (cmdline && strstr(cmdline, "--pvp-drone-nettest")) return runPvpDroneNetTests(*this) ? 1 : 0;
    if (cmdline && strstr(cmdline, "--pvp-drone-test")) return runPvpDroneTests(*this) ? 1 : 0;
    if (cmdline && strstr(cmdline, "--nuketowntest")) { extern int runNuketownTests(Game&); return runNuketownTests(*this) ? 1 : 0; }   // ELM COURT checks (nuketown_test.cpp)
    if (cmdline && strstr(cmdline, "--rusttest")) { extern int runRustTests(Game&); return runRustTests(*this) ? 1 : 0; }   // SALT FLAT DERRICK checks (rust_test.cpp)
    if (cmdline && strstr(cmdline, "--standofftest")) { extern int runStandoffTests(Game&); return runStandoffTests(*this) ? 1 : 0; }   // ASHFORD JUNCTION checks (standoff_test.cpp)
    if (cmdline && strstr(cmdline, "--sumtest")) { extern int runSummitTests(Game&); return runSummitTests(*this) ? 1 : 0; }   // HOARFROST STATION checks (level_summit_test.cpp)
    if (cmdline && strstr(cmdline, "--swtest")) { extern int runSkyworksTests(Game&); return runSkyworksTests(*this) ? 1 : 0; }   // GIRDERLINE checks (level_skyworks_test.cpp)
    if (cmdline && strstr(cmdline, "--oqtest")) { extern int runOldQuarterTests(Game&); return runOldQuarterTests(*this) ? 1 : 0; }   // HALDEN ROW checks (level_oldquarter_test.cpp)
    if (cmdline && strstr(cmdline, "--termtest")) { extern int runTerminalTests(Game&); return runTerminalTests(*this) ? 1 : 0; }   // HALVERN GATES checks (level_terminal_test.cpp)
    if (cmdline && strstr(cmdline, "--shoothousetest")) { extern int runShoothouseTests(Game&); return runShoothouseTests(*this) ? 1 : 0; }   // THREE LANES YARD checks (level_shoothouse_test.cpp)
    if (cmdline && strstr(cmdline, "--stairtest")) {    // headless stair / landing test (stair_test.cpp), results in mw4.log
        extern int runStairTests(Game&);
        return runStairTests(*this) ? 1 : 0;
    }
    if (!initApp(inst, cmdline)) {
        if (!demo) {
            MessageBoxA(nullptr, "MW4 native engine failed to start.\nCheck mw4.log next to the executable.",
                        "Breach - Error", MB_OK | MB_ICONERROR);
        }
        shutdown();
        return 1;
    }
    if (cmdline && strstr(cmdline, "--ui-gallery-test")) {   // paints the UI toolkit widgets (ui_test.cpp)
        extern int runUiGallery(HUD&, const Font&, const Font&, int, int, const std::function<void(const char*)>&);
        return runUiGallery(hud, fontSmall, fontBig, width, height, [this](const char* path) { saveScreenshot(path); }) ? 1 : 0;
    }
    logLine("MW4 engine running %dx%d", width, height);
    if (serverEnabled()) serverInit(*this);                      // dedicated server: host + deploy right away
    if (cmdline) {                                               // internet play helpers: --pw <join password>, --password <host password>, --rdv ip:port
        std::string c2 = cmdline;
        auto val = [&](const char* k) { size_t p = c2.find(k); if (p == std::string::npos) return std::string(); size_t s0 = p + strlen(k), e = c2.find(' ', s0); return c2.substr(s0, e == std::string::npos ? std::string::npos : e - s0); };
        if (!val("--pw ").empty()) net.setJoinPassword(val("--pw "));
        if (!serverEnabled() && !val("--password ").empty()) net.setPassword(val("--password "));
    }

    const bool profileFrames=getenv("MW4_PERF")!=nullptr||benchActive();
    const bool reviewSettings=getenv("MW4_SETTINGS_CYCLE")!=nullptr;
    double profilePad=0,profileUpdate=0,profileRender=0,profilePadMax=0,profileUpdateMax=0,profileRenderMax=0;
    double profilePresent=0,profilePresentMax=0;
    int profileSamples=0;
    while (running) {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) running = false;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!running) break;
        if(reviewSettings)graphicsSettingsReview(frameNo);

        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        float dt = (float)((double)(now.QuadPart - perfLast.QuadPart) / (double)perfFreq.QuadPart);
        perfLast = now;
        const float wallFrameSeconds=dt;
        if (dt < 0.0005f) dt = 0.0005f;
        if (dt > 0.1f) dt = 0.1f;
        if (!shotPath.empty()) { static float sdt = getenv("MW4_SHOTDT") ? (float)atof(getenv("MW4_SHOTDT")) : (1.0f / 60.0f); dt = sdt; }   // screenshots: fixed time step = reproducible frames (clouds, animation) across builds
        frameTime = dt;

        { static bool gEnv = getenv("MW4_GRAPH") != nullptr; if (gEnv) { gfxperf::graphOn = true; gEnv = false; } }   // start with the graph visible (screenshots)
        if (pressed[VK_F3]) gfxperf::graphOn = !gfxperf::graphOn;          // frametime graph + per-pass GPU ms (gfx_perf.cpp)
        if (pressed[VK_F4]) netOverlay = !netOverlay;
        if (pressed[VK_F5] && keys[VK_CONTROL]) hg::reload();
        if (pressed[VK_F5] && keys[VK_CONTROL]) addFeed(locoReloadTuning() ? "MOVEMENT TUNING RELOADED" : "MOVEMENT TUNING NOT LOADED - SEE mw4.log", Vec3(.6f, .9f, 1.f));
        {
            static int perfEnv = -1; if (perfEnv < 0) perfEnv = getenv("MW4_PERF") ? 1 : 0;
            gfxperf::gpuOn = gfxperf::graphOn || perfEnv || benchActive();
        }
        gfxperf::pushFrame(wallFrameSeconds * 1000.0f);
        if (!benchTick(wallFrameSeconds)) { running = false; break; }
        LARGE_INTEGER profileStart{},profileAfterPad{},profileAfterUpdate{},profileAfterRender{};
        const bool timeCpu=profileFrames || (gfxperf::gpuOn && !serverEnabled());
        if(timeCpu)QueryPerformanceCounter(&profileStart);
        { extern void padFrame(Game&, float); padFrame(*this, dt); }   // XInput controller -> inputKey / mouse deltas (pad.cpp)
        if(timeCpu)QueryPerformanceCounter(&profileAfterPad);
        update(dt);
        { extern void tutorialFrame(Game&, float); tutorialFrame(*this, dt); }   // guided tutorial steps + target dummies (tutorial_game.cpp), only on the TRAINING GROUNDS map
        if(timeCpu)QueryPerformanceCounter(&profileAfterUpdate);
        if (serverEnabled()) { serverTick(*this, dt); Sleep(4); } else render();   // dedicated server (server.cpp): simulate only, never draw
        gfxperf::frameEnd();
        if(timeCpu){
            QueryPerformanceCounter(&profileAfterRender);
            const double clockToMs=1000.0/(double)perfFreq.QuadPart;
            gfxperf::cpuUpdateMs=(profileAfterUpdate.QuadPart-profileStart.QuadPart)*clockToMs;
            gfxperf::cpuSubmitMs=(profileAfterRender.QuadPart-profileAfterUpdate.QuadPart)*clockToMs;
        }
        if(profileFrames){
            const double toMs=1000.0/(double)perfFreq.QuadPart;
            const double padMs=(profileAfterPad.QuadPart-profileStart.QuadPart)*toMs;
            const double updateMs=(profileAfterUpdate.QuadPart-profileAfterPad.QuadPart)*toMs;
            const double renderMs=(profileAfterRender.QuadPart-profileAfterUpdate.QuadPart)*toMs;
            profilePad+=padMs;profileUpdate+=updateMs;profileRender+=renderMs;
            profilePadMax=std::max(profilePadMax,padMs);profileUpdateMax=std::max(profileUpdateMax,updateMs);profileRenderMax=std::max(profileRenderMax,renderMs);
        }

        // dynamic-resolution governor: keep ~60 fps by lowering the internal render scale when frames run long
        if (autoScale && postEnabled && post.enabled && state == ST_PLAY && dt < 0.09f) {
            govAcc += dt; govN++;
            if (govAcc >= 1.0f) {
                float avg = govAcc / govN;
                govAcc = 0; govN = 0;
                if (govCool > 0) govCool -= 1.0f;
                if (avg > 0.0185f && govCool <= 0 && renderScale > std::min(0.60f, g_set.renderScale) + 0.001f) {
                    govFail = renderScale;
                    renderScale = gfxLowerRenderScale(renderScale, g_set.renderScale, avg);   // only moves the render rect (no FBO re-creation)
                    govCool = 2.0f; govGood = 0;
                    logLine("governor: %.1f ms avg -> render scale %.2f", avg * 1000.0f, renderScale);
                } else if (avg < 0.0172f) {
                    govGood++;
                    if (govGood >= 60) govFail = 1.1f;   // retry full resolution after a minute of headroom
                    if (govGood >= 10 && renderScale < g_set.renderScale - 0.001f && renderScale + 0.05f < govFail) {
                        renderScale = std::min(g_set.renderScale, renderScale + 0.05f);
                        govGood = 0;
                        logLine("governor: headroom -> render scale %.2f", renderScale);
                    }
                } else govGood = 0;
            }
        }

        // perf log: set MW4_PERF=1 -> avg/max frame time every 240 frames in mw4.log
        {
            static int perfOn = -1;
            static double acc = 0, worst = 0, cpuUpdate = 0, cpuSubmit = 0; static int cnt = 0;
            if (perfOn < 0) perfOn = getenv("MW4_PERF") ? 1 : 0;
            if (perfOn) {
                acc += wallFrameSeconds; if (wallFrameSeconds > worst) worst = wallFrameSeconds; cnt++;
                cpuUpdate += gfxperf::cpuUpdateMs; cpuSubmit += gfxperf::cpuSubmitMs;
                if (cnt >= 240) {
                    logLine("perf: q=%d %dx%d scale %.2f avg %.2f ms (%.0f fps) worst %.1f ms | draws %d tris %ldK | gpu %.2f [shadow %.2f world %.2f enemy %.2f sky %.2f fx %.2f vm %.2f post %.2f] | cpu update %.3f submit %.3f ms", gfxQuality, width, height, renderScale, acc / cnt * 1000.0, cnt / acc, worst * 1000.0,
                            gfxperf::lastDraws, gfxperf::lastTris / 1000, gfxperf::gpuTotalMs, gfxperf::gpuMs[0], gfxperf::gpuMs[1], gfxperf::gpuMs[2], gfxperf::gpuMs[3], gfxperf::gpuMs[4], gfxperf::gpuMs[5], gfxperf::gpuMs[6], cpuUpdate / cnt, cpuSubmit / cnt);
                    acc = 0; worst = 0; cpuUpdate = cpuSubmit = 0; cnt = 0;
                }
            }
        }

        // Opt-in native capture remains dormant during normal play.
        if(demo)operatorHandsNativeProbe(*this,-1.f);
        std::string sequenceImage;bool sequenceFinished=false;
        const bool sequenceActive=graphicsCaptureFrame(frameNo,shotFrame,shotPath,sequenceImage,sequenceFinished);
        if(!sequenceImage.empty())saveScreenshot(sequenceImage.c_str());
        if(sequenceFinished)running=false;
        if (!sequenceActive && !shotPath.empty() && frameNo >= shotFrame + 6 && frameNo > 0) {
            saveScreenshot(shotPath.c_str());
            running = false;
        }

        LARGE_INTEGER presentStart{},presentEnd{};
        if(profileFrames)QueryPerformanceCounter(&presentStart);
        if (!serverEnabled()) SwapBuffers(hdc);
        // Private desktops can otherwise queue frames far ahead of the GPU.
        if (benchActive() && !serverEnabled()) glFinish();
        if(profileFrames){
            QueryPerformanceCounter(&presentEnd);
            const double ms=1000.0*(presentEnd.QuadPart-presentStart.QuadPart)/(double)perfFreq.QuadPart;
            profilePresent+=ms;profilePresentMax=std::max(profilePresentMax,ms);
            if(ms>50)logLine("cpu-stall: frame=%d present %.3f ms",frameNo,ms);
            if(++profileSamples==240){
                logLine("cpu-perf: input avg %.3f max %.3f | update avg %.3f max %.3f | render-submit avg %.3f max %.3f | present avg %.3f max %.3f ms",profilePad/240,profilePadMax,profileUpdate/240,profileUpdateMax,profileRender/240,profileRenderMax,profilePresent/240,profilePresentMax);
                profilePad=profileUpdate=profileRender=profilePadMax=profileUpdateMax=profileRenderMax=0;profileSamples=0;
                profilePresent=profilePresentMax=0;
            }
        }
        frameNo++;

        for (int i = 0; i < 256; i++) pressed[i] = false;
        mousePressed[0] = mousePressed[1] = mousePressed[2] = false;
        clicked = false;
    }

    logLine("MW4 engine shutdown");
    shutdown();
    return 0;
}
