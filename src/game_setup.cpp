#include "game.h"
#include "game_shaders.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <string>

Game* Game::s_self = nullptr;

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
        case WM_KEYDOWN: {
            int vk = (int)wp;
            bool was = keys[vk] != 0;
            inputKey(vk, true, was && (lp & 0x40000000) != 0);   // routes fire / aim bindings to mouseDown[] (menu.cpp)
            if (vk == VK_F11) toggleFullscreen();
            if (vk == VK_ESCAPE && state == ST_PLAY && upg.open) { upg.open = false; upg.autoOpened = false; return 0; }   // Esc closes the upgrade menu first
            if (vk == VK_ESCAPE && state == ST_PLAY && wpnMenuOpen) { wpnMenuOpen = false; wpnMenuSticky = false; return 0; }   // Esc closes the X weapon menu first
            if (vk == VK_ESCAPE) {
                if (state == ST_PLAY) { state = ST_PAUSE; mu.pausePage = 0; mu.row = 0; mu.capturing = false; mu.confirm = 0; mu.selY = -1; captureMouse(false); audio.play(SND_UI, 0.5f); }
                else if (state == ST_PAUSE && mu.pausePage == 0 && !mu.operatorChoosing && !mu.confirm) { state = ST_PLAY; captureMouse(true); audio.play(SND_UI, 0.5f); }   // (settings sub-page: ESC goes back, see menuFrame)
            }
            return 0;
        }
        case WM_KEYUP:
            inputKey((int)wp, false, false);
            return 0;
        case WM_LBUTTONDOWN:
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
            if (state == ST_PLAY) {
                int dir = ((short)HIWORD(wp) > 0) ? +1 : -1;          // wheel up = next weapon, down = previous
                if (curWeapon == 3 && vm.scoped) vm.zoomStep = dir > 0 ? 1 : 0;   // sniper scope: wheel = 4x / 8x
                else wheelQueue += dir;                               // applied in updateWeapons (one notch per frame)
            }
            return 0;
        case WM_MOUSEMOVE:   // C10: raw input off = ordinary pointer deltas, re-centred every move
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
                if (state == ST_PLAY && !(demo && !shotPath.empty())) { state = ST_PAUSE; mu.pausePage = 0; mu.row = 0; mu.capturing = false; mu.confirm = 0; mu.selY = -1; captureMouse(false); }
                for (int i = 0; i < 256; i++) keys[i] = false;
                mouseDown[0] = mouseDown[1] = false;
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

    RECT r = {0, 0, DEFAULT_W, DEFAULT_H};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
    SetLastError(0);
    hwnd = CreateWindowExA(0, wc.lpszClassName, "BREACH",
                           WS_OVERLAPPEDWINDOW, sx, sy, ww, wh, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        logLine("CreateWindowEx failed: %lu (inst=%p class=%s size=%dx%d)",
                GetLastError(), (void*)hInst, wc.lpszClassName, ww, wh);
        return false;
    }
    hdc = GetDC(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);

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
    return true;
}

void Game::toggleFullscreen() {
    if (!fullscreen) {
        windowedStyle = (DWORD)GetWindowLongPtrA(hwnd, GWL_STYLE);
        GetWindowRect(hwnd, &windowedRect);
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongPtrA(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        fullscreen = true;
    } else {
        SetWindowLongPtrA(hwnd, GWL_STYLE, windowedStyle);
        SetWindowPos(hwnd, nullptr, windowedRect.left, windowedRect.top,
                     windowedRect.right - windowedRect.left, windowedRect.bottom - windowedRect.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        fullscreen = false;
    }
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

void Game::captureMouse(bool on) {
    if (on == mouseCaptured) return;
    mouseCaptured = on;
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

bool Game::compileShaders() {
    std::string err;
    if (!sceneShader.compile(SCENE_VS, SCENE_FS, err)) { logLine("scene shader: %s", err.c_str()); return false; }
    if (!shadowShader.compile(SHADOW_VS, SHADOW_FS, err)) { logLine("shadow shader: %s", err.c_str()); return false; }
    if (!vmShader.compile(SCENE_VS, VM_FS, err)) { logLine("vm shader: %s", err.c_str()); return false; }
    if (!skyShader.compile(SKY_VS, SKY_FS, err)) { logLine("sky shader: %s", err.c_str()); return false; }
    return true;
}

void Game::setupFonts() {
    if (!fontBig.create("Bahnschrift", 72)) logLine("fontBig failed");
    if (!fontSmall.create("Bahnschrift", 30)) logLine("fontSmall failed");
}

void Game::applyGfxQuality() {
    if (gfxQuality < 0) gfxQuality = 0;
    if (gfxQuality > 2) gfxQuality = 2;
    post.quality = gfxQuality;
    gfxBloom = gfxQuality >= 2 ? 0.34f : (gfxQuality == 1 ? 0.26f : 0.0f);
    gfxExposure = 1.08f;
    gfxVignette = gfxQuality >= 2 ? 0.26f : (gfxQuality == 1 ? 0.20f : 0.14f);
    postEnabled = gfxQuality > 0;
    int sz = gfxQuality >= 2 ? 2048 : 1024;   // 4096 was 4x the fill cost for no visible gain at 116 m coverage
    if (!shadow.create(sz)) {
        if (!shadow.create(sz > 1024 ? sz / 2 : 512)) logLine("shadow map failed");
    }
    shadowBaseSize = shadow.size; updateShadowVP();      // big maps grow the shadow map (game_level.cpp)
    if (postEnabled && post.sceneFbo == 0 && width > 0 && height > 0) {
        if (post.init(width, height)) post.enabled = true;
        else { postEnabled = false; logLine("post init failed"); }
    }
}

bool Game::initResources() {
    // real PBR sets (assets\pbr) are 1K; low/medium quality sample them at 512 to save bandwidth (procedural fallback is always 512)
    const int matSize = gfxQuality >= 2 ? 1024 : 512;
    matMaps[MAT_GROUND]   = genMaterialMaps(MAT_GROUND, matSize);
    matMaps[MAT_ASPHALT]  = genMaterialMaps(MAT_ASPHALT, matSize);
    matMaps[MAT_CONCRETE] = genMaterialMaps(MAT_CONCRETE, matSize);
    matMaps[MAT_METAL]    = genMaterialMaps(MAT_METAL, matSize);
    matMaps[MAT_WOOD]     = genMaterialMaps(MAT_WOOD, matSize);
    matMaps[MAT_SAND]     = genMaterialMaps(MAT_SAND, matSize);
    texGround = matMaps[MAT_GROUND].albedo;
    texAsphalt = matMaps[MAT_ASPHALT].albedo;
    texConcrete = matMaps[MAT_CONCRETE].albedo;
    texMetal = matMaps[MAT_METAL].albedo;
    texWood = matMaps[MAT_WOOD].albedo;
    texSand = matMaps[MAT_SAND].albedo;
    texWhite = makeWhiteTexture();
    texSoft = texSoftParticle(64);
    texMuzzle = ::texMuzzle(128);
    texFlash = texFlashBurst(128);
    texHole = texBulletHole(64);
    texVignette = ::texVignette(256);
    texScopeMask = ::texScope(512);
    texCamo = genCamoTexture(256);

    buildPropMeshes();
    buildLevel();
    buildWeaponMeshes();
    buildHandMeshes();
    buildEnemyFaceAssets();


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

    settingsLoad();                               // breach.cfg next to the exe; command-line flags below override it
    gfxQuality = g_set.quality;
    autoScale = g_set.autoScale;
    renderScale = g_set.renderScale;                 // G14: base render scale from the settings (--scale N overrides below)

    auto numArg = [&](const char* key, int def) -> int {
        size_t q = cmd.find(key);
        return q == std::string::npos ? def : atoi(cmd.c_str() + q + strlen(key));
    };
    gameMode = (GameMode)clampInt(numArg("--mode ", 0), 0, MODE_COUNT - 1);
    mapIndex = (MapId)clampInt(numArg("--map ", 0), 0, mapDefCount() - 1);   // hidden registry maps (greybox = 5) are reachable only this way
    difficulty = (Difficulty)clampInt(numArg("--diff ", 1), 0, DIFF_COUNT - 1);
    startWeapon = numArg("--weapon ", g_set.primary);     // ARSENAL choice (breach.cfg) unless --weapon N overrides it for this run
    faceArg = numArg("--face ", -1);
    gfxQuality = clampInt(numArg("--quality ", gfxQuality), 0, 2);
    { size_t ip = cmd.find("--ip "); if (ip != std::string::npos) { netChoice = 2; joinIp = cmd.substr(ip + 5, cmd.find(' ', ip + 5) == std::string::npos ? std::string::npos : cmd.find(' ', ip + 5) - ip - 5); } }
    { char un[64] = {0}; DWORD unl = sizeof(un); if (GetUserNameA(un, &unl) && un[0]) playerName = un; }   // distinct default per PC
    if (cmd.find("--noscale") != std::string::npos) autoScale = false;
    { size_t sp = cmd.find("--scale "); if (sp != std::string::npos) { renderScale = clampf((float)atof(cmd.c_str() + sp + 8), 0.4f, 1.0f); autoScale = false; } }
    if (cmd.find("--net host") != std::string::npos) netChoice = 1;
    if (cmd.find("--net join") != std::string::npos) netChoice = 2;
    if (cmd.find("--team") != std::string::npos) netMode = 1;
    if (cmd.find("--coop") != std::string::npos) netMode = 0;
    if (cmd.find("--noai") != std::string::npos) hostilesEnabled = false;
    if (cmd.find("--aidebug") != std::string::npos) aiDebug = true;
    if (cmd.find("--ads") != std::string::npos) demoAds = true;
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
    if (!compileShaders()) return false;
    if (hud.init()) { setupFonts(); showLoading("STARTING UP"); }   // first frame: a loading card instead of a black window while textures load
    if (!initResources()) return false;
    if (colTest) { runCollisionTests(); if (shotPath.empty()) running = false; }

    resetGame();
    state = ST_MENU;
    if (netChoice != 0) mu.page = 2;                       // --net host|join starts on the Multiplayer page
    player.pos = Vec3(0, 0, 25);
    player.yaw = 0;
    player.pitch = 0;

    if (menuShot) {
        state = ST_MENU;
        logLine("Menu screenshot mode, frame %d", shotFrame);
    } else if (demo) {
        deploy();
        captureMouse(false);
        enemies.clear();
        player.pos = Vec3(0, 0, 19);
        player.vel = Vec3(0, 0, 0);
        player.yaw = 0.04f;
        player.pitch = 0.0f;
        weapons[0].mag = 30;
        weapons[0].reserve = 120;
        if (startWeapon >= 0 && startWeapon < WEAPON_COUNT) {
            curWeapon = startWeapon;
            weapons[curWeapon].switchTimer = 0.0f;
            weapons[curWeapon].mag = WEAPONS[curWeapon].magSize;
            weapons[curWeapon].reserve = WEAPONS[curWeapon].maxReserve;
        }
        if (demoReload && curWeapon != 4) {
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
                enemies.push_back(e);
            }
            player.pos = Vec3(0, 0, -6.0f + (getenv("MW4_FACEDIST") ? (float)atof(getenv("MW4_FACEDIST")) : 1.5f));   // MW4_FACEDIST=metres: debug viewing distance
            player.eye = player.eyeTarget = 1.66f;
            player.yaw = 0.0f;
            player.pitch = 0.0f;
            mouseDown[0] = false;
        }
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
        mu.pausePage = atoi(getenv("MW4_PAUSE")) >= 2 ? 1 : 0;
        if (const char* mp = getenv("MW4_MENUPAGE")) { int pg = 0, tb = 0, rw = 0; sscanf(mp, "%d,%d,%d", &pg, &tb, &rw); mu.tab = clampInt(tb, 0, 3); mu.row = rw; }
    }
    if (getenv("MW4_OPERATOR_MENU")) {
        mu.operatorChoosing = true;
        mu.operatorChoice = clampInt(atoi(getenv("MW4_OPERATOR_MENU")), 0, SKIN_COUNT-1);
    }
    return true;
}

void Game::saveScreenshot(const char* path) {
    int w = width, h = height;
    std::vector<unsigned char> pix((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pix.data());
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
}

void Game::shutdown() {
    if (g_setDirty) settingsSave();   // settings are normally saved right after each change; this is the safety net on exit
    net.leave();   // tell the host we're gone (BYE) instead of leaving a ghost player behind
    audio.shutdown();
    for (int i = 0; i < MAT_COUNT; i++) levelMeshes[i].destroy();
    cubeMesh.destroy();
    cylMesh.destroy();
    sphereMesh.destroy();
    for (int w = 0; w < WEAPON_COUNT; w++) for (int i = 0; i < VMM_COUNT; i++) vmGun[w][i].destroy();
    vmHandMesh.destroy();
    vmMagMesh.destroy();
    for (int w = 0; w < WEAPON_COUNT; w++) vmMag[w].destroy();
    vmHandG22.destroy();
    vmHandG22Sleeve.destroy();
    vmHandKR.destroy();
    vmHandKRSleeve.destroy();
    for (int i = 0; i < FACE_COUNT; i++) faceMeshes[i].destroy();
    if (faceSheet.id) glDeleteTextures(1, &faceSheet.id);
    if (skyVbo) glDeleteBuffers(1, &skyVbo);
    if (skyVao) glDeleteVertexArrays(1, &skyVao);
    if (glrc) {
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
int Game::run(HINSTANCE inst, const char* cmdline) {
    CrashScope crashScope;
    if (cmdline && strstr(cmdline, "--alltests")) return runAllTests() ? 1 : 0;   // alltests.cpp
    if (cmdline && strstr(cmdline, "--nettest")) return runNetTests() ? 1 : 0;   // headless network test (net_test.cpp)
    if (cmdline && strstr(cmdline, "--lobbytest")) return runLobbyTests() ? 1 : 0;   // headless lobby browser test (lobby_test.cpp)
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
    if (cmdline && strstr(cmdline, "--pvptest")) return runPvpTests(*this) ? 1 : 0;   // headless PvP test (pvp_test.cpp)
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
    logLine("MW4 engine running %dx%d", width, height);

    while (running) {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) running = false;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!running) break;

        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        float dt = (float)((double)(now.QuadPart - perfLast.QuadPart) / (double)perfFreq.QuadPart);
        perfLast = now;
        if (dt < 0.0005f) dt = 0.0005f;
        if (dt > 0.1f) dt = 0.1f;
        frameTime = dt;

        update(dt);
        render();

        // dynamic-resolution governor: keep ~60 fps by lowering the internal render scale when frames run long
        if (autoScale && postEnabled && post.enabled && state == ST_PLAY && dt < 0.09f) {
            govAcc += dt; govN++;
            if (govAcc >= 1.0f) {
                float avg = govAcc / govN;
                govAcc = 0; govN = 0;
                if (govCool > 0) govCool -= 1.0f;
                if (avg > 0.0185f && govCool <= 0 && renderScale > 0.61f) {
                    govFail = renderScale;
                    renderScale = std::max(0.6f, renderScale - 0.1f);
                    govCool = 3.0f; govGood = 0;
                    logLine("governor: %.1f ms avg -> render scale %.2f", avg * 1000.0f, renderScale);
                } else if (avg < 0.0172f) {
                    govGood++;
                    if (govGood >= 60) govFail = 1.1f;   // retry full resolution after a minute of headroom
                    if (govGood >= 10 && renderScale < g_set.renderScale - 0.001f && renderScale + 0.05f < govFail) {
                        renderScale = std::min(g_set.renderScale, renderScale + 0.1f);
                        govGood = 0;
                        logLine("governor: headroom -> render scale %.2f", renderScale);
                    }
                } else govGood = 0;
            }
        }

        // perf log: set MW4_PERF=1 -> avg/max frame time every 240 frames in mw4.log
        {
            static int perfOn = -1;
            static double acc = 0, worst = 0; static int cnt = 0;
            if (perfOn < 0) perfOn = getenv("MW4_PERF") ? 1 : 0;
            if (perfOn) {
                acc += dt; if (dt > worst) worst = dt; cnt++;
                if (cnt >= 240) {
                    logLine("perf: q=%d %dx%d avg %.2f ms (%.0f fps) worst %.1f ms", gfxQuality, width, height, acc / cnt * 1000.0, cnt / acc, worst * 1000.0);
                    acc = 0; worst = 0; cnt = 0;
                }
            }
        }

        if (!shotPath.empty() && frameNo >= shotFrame + 6 && frameNo > 0) {
            saveScreenshot(shotPath.c_str());
            running = false;
        }

        SwapBuffers(hdc);
        frameNo++;

        for (int i = 0; i < 256; i++) pressed[i] = false;
        mousePressed[0] = mousePressed[1] = mousePressed[2] = false;
        clicked = false;
    }

    logLine("MW4 engine shutdown");
    shutdown();
    return 0;
}
