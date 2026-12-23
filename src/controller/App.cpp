#include "PngFile.h"
#include "ExperimentResultsFile.h"
#include "App.h"
#include "../model/PieMenu.h"
#include "ConfigLoader.h"
#include "LidarProcessor.h"
#include "ModeSwitch.h"
#include "RobotPhysics.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

#ifdef _WIN32
    #define GLFW_EXPOSE_NATIVE_WIN32
    #include <GLFW/glfw3native.h>
    #include <dwmapi.h>
#endif

App::~App() {
    if (window) {
        glfwSetWindowRefreshCallback(window, nullptr);
        glfwSetFramebufferSizeCallback(window, nullptr);
        glfwSetScrollCallback(window, nullptr);
    }

    if (imguiInitialized) {
        size_t iniLen = 0;
        const char* iniData = ImGui::SaveIniSettingsToMemory(&iniLen);
        if (iniData && iniLen > 0) {
            session.dockLayoutIni.assign(iniData, iniLen);
        }
    }

    if (scene) {
        AppWindowSettings winSettings;
        winSettings.width = session.savedWinWidth;
        winSettings.height = session.savedWinHeight;
        winSettings.maximized = session.winMaximized;
        winSettings.followRobot = camera.followRobot;
        winSettings.lockViewOnLayoutChange = camera.lockViewOnLayoutChange;
        winSettings.showFpsOverlay = session.showFpsOverlay;
        winSettings.showHud = session.showHud;
        winSettings.hideHudWithUi = session.hideHudWithUi;
        winSettings.keyHints = session.keyHints;
        winSettings.palettePlace = session.palettePlace;
        winSettings.sectionGroups = session.sectionGroups;
        winSettings.hudItems = session.hudItems;
        winSettings.hudStyle = session.hudStyle;
        winSettings.telemetryLayout = session.telemetryLayout;
        winSettings.experimentsSideWidth = session.experimentsSideWidth;
        if (mapEditor) {
            winSettings.snapToGrid = mapEditor->snapToGrid;
            winSettings.snapStep = mapEditor->snapStep;
        }
        winSettings.lastMap = session.currentMapPath;
        winSettings.lastProfile = session.currentProfileName;
        winSettings.recentMaps = session.recentMaps;
        winSettings.dockLayoutIni = session.dockLayoutIni;
        winSettings.sideTabs = session.sideTabs;
        ConfigLoader::saveAppSettings("settings.json", scene.get(), false, &winSettings);
    }

    // Спершу звільняємо об'єкти, потім контекст OpenGL/ImGui
    scene.reset();
    mapEditor.reset();
    guiManager.reset();
    
    if (imguiInitialized) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }

    if (window) {
        glfwDestroyWindow(window);
    }
    
    glfwTerminate();
}

void App::onFramebufferSize(GLFWwindow* win, int newFbW, int newFbH) {
    auto* app = static_cast<App*>(glfwGetWindowUserPointer(win));
    if (!app) return;

    app->fbWidth = newFbW;
    app->fbHeight = newFbH;
    glfwGetWindowSize(win, &app->winWidth, &app->winHeight);
    app->updateViewportRect();
}

void App::onWindowRefresh(GLFWwindow* win) {
    auto* app = static_cast<App*>(glfwGetWindowUserPointer(win));
    if (!app || app->isRenderingFrame || !app->imguiInitialized || !app->scene || !app->guiManager) return;

    // Вікно розтягують у Windows: перемальовуємо кадр без кроку фізики
    app->lastFrameTime = static_cast<float>(glfwGetTime());
    app->hasLastFrameTime = true;
    app->stepper.reset();
    app->renderFrame();
}

void App::onScroll(GLFWwindow* win, double /*xoffset*/, double yoffset) {
    auto* app = static_cast<App*>(glfwGetWindowUserPointer(win));
    if (!app) return;
    app->pendingScrollY += static_cast<float>(yoffset);
}

void App::computeGlViewport(int& glX, int& glY, int& glW, int& glH) const {
    if (fbWidth <= 0 || fbHeight <= 0 || winWidth <= 0 || winHeight <= 0) {
        glX = glY = glW = glH = 0;
        return;
    }

    const Rect2D& viewRect = camera.viewport;
    float scaleX = static_cast<float>(fbWidth) / static_cast<float>(winWidth);
    float scaleY = static_cast<float>(fbHeight) / static_cast<float>(winHeight);
    glX = static_cast<int>(std::round(viewRect.x * scaleX));
    glW = std::max(0, static_cast<int>(std::round(viewRect.w * scaleX)));
    glH = std::max(0, static_cast<int>(std::round(viewRect.h * scaleY)));
    glY = fbHeight - static_cast<int>(std::round((viewRect.y + viewRect.h) * scaleY));
}

bool App::isScreenPointInViewport(const glm::vec2& screenPt) const {
    const Rect2D& vp = camera.viewport;
    return vp.w > 0.0f && vp.h > 0.0f &&
           screenPt.x >= vp.x && screenPt.x <= (vp.x + vp.w) &&
           screenPt.y >= vp.y && screenPt.y <= (vp.y + vp.h);
}

void App::updateViewportRect() {
    if (fbWidth <= 0 || fbHeight <= 0 || winWidth <= 0 || winHeight <= 0) {
        camera.setViewport(Rect2D{ 0.0f, 0.0f, 0.0f, 0.0f });
        return;
    }

    // Беремо прямокутник центрального dock-вузла (якщо GuiManager його вже порахував)
    Rect2D viewRect{ 0.0f, 0.0f, static_cast<float>(winWidth), static_cast<float>(winHeight) };
    if (guiManager) {
        const Rect2D& central = guiManager->getCentralViewportRect();
        if (central.w > 1.0f && central.h > 1.0f) {
            viewRect = central;
        }
    }
    camera.setViewport(viewRect);

    int glX = 0, glY = 0, glW = 0, glH = 0;
    computeGlViewport(glX, glY, glW, glH);
    glViewport(glX, glY, glW, glH);
}

void App::fitArena() {
    if (!scene || !scene->getEnvironmentPointer()) return;
    const Environment* env = scene->getEnvironmentPointer();
    camera.fit(Rect2D{ env->entityPos.x, env->entityPos.y, env->width, env->height }, 36.0f);
    camera.followRobot = false;
}

// F у редакторі: показуємо вибраний об'єкт посередині
// false - вибрана арена або нічого, тоді вписуємо всю арену
bool App::frameEditorSelection() {
    if (!scene || !mapEditor) return false;
    glm::vec2 minBounds(0.0f), maxBounds(0.0f);
    Entity* selected = mapEditor->getSelectedEntity();
    if (selected && selected != scene->getEnvironmentPointer() && selected->getBounds(minBounds, maxBounds)) {
        // межі дав сам об'єкт
    } else if (mapEditor->isSpawnSelected() && scene->getRobot()) {
        minBounds = maxBounds = scene->getRobot()->startPos;
    } else if (scene->mission.validIndex(scene->mission.selectedIndex)) {
        minBounds = maxBounds = scene->mission.pointPos(scene->mission.selectedIndex);
    } else {
        return false;
    }
    camera.fit(frameRectAround(minBounds, maxBounds), 36.0f);
    camera.followRobot = false;
    return true;
}

// F11: на весь екран поточного монітора і назад на старе місце
void App::toggleFullscreen() {
    if (!window) return;
    if (!session.fullscreen) {
        // Беремо місце й розмір вікна як зараз на екрані (для розгорнутого - розгорнуту область)
        // Windows сама пам'ятає, що воно розгорнуте, а зі звичайним розміром виходить вікно без рамки
        windowedMaximized = (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE);
        glfwGetWindowPos(window, &windowedX, &windowedY);
        glfwGetWindowSize(window, &windowedW, &windowedH);

        // Монітор, на якому центр вікна (або головний)
        const int centerX = windowedX + windowedW / 2;
        const int centerY = windowedY + windowedH / 2;
        GLFWmonitor* target = glfwGetPrimaryMonitor();
        int monitorCount = 0;
        GLFWmonitor** monitors = glfwGetMonitors(&monitorCount);
        for (int i = 0; i < monitorCount; ++i) {
            int mx = 0, my = 0;
            glfwGetMonitorPos(monitors[i], &mx, &my);
            const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
            if (mode && centerX >= mx && centerX < mx + mode->width && centerY >= my && centerY < my + mode->height) {
                target = monitors[i];
            }
        }
        const GLFWvidmode* mode = target ? glfwGetVideoMode(target) : nullptr;
        if (!mode) return;
        // Прапорець ставимо до зміни вікна: GLFW під час неї перемальовує кадр і запам'ятав би цей розмір
        session.fullscreen = true;
        glfwSetWindowMonitor(window, target, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(window, nullptr, windowedX, windowedY, windowedW, windowedH, GLFW_DONT_CARE);
        // Запасний крок, якщо система не зберегла стан "розгорнуто"
        if (windowedMaximized && glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != GLFW_TRUE) glfwMaximizeWindow(window);
        // Знімаємо прапорець після зміни вікна
        session.fullscreen = false;
    }
}

void App::updateWindowTitle() {
    if (!window) return;
    std::string shortMap = std::filesystem::u8path(session.currentMapPath).filename().u8string();
    if (shortMap.empty()) shortMap = session.currentMapPath;
    std::string title = "Robot Simulation - " + shortMap + (session.mapDirty ? " *" : "");
    if (title != lastWindowTitle) {
        glfwSetWindowTitle(window, title.c_str());
        lastWindowTitle = title;
    }
}

void App::initSessionAndScene() {
    namespace fs = std::filesystem;
    session.statusLog.info("Data folder: " + ConfigLoader::getBaseDir().u8string());

    bool legacySettings = ConfigLoader::isLegacySettingsFile("settings.json");
    bool settingsExists = fs::exists(fs::u8path(ConfigLoader::resolveDataPath("settings.json")));

    // Читаємо останню карту та профіль із settings.json
    AppWindowSettings loadedWinCfg;
    if (settingsExists && !legacySettings) {
        auto dummyRobot = std::make_unique<Robot>(glm::vec2(0.0f), 15.0f, 300.0f);
        auto dummyEnv = std::make_unique<Environment>(glm::vec2(0.0f), 500.0f, 500.0f);
        Scene tempScene(std::move(dummyRobot), std::move(dummyEnv));
        ConfigLoader::loadAppSettings("settings.json", &tempScene, false, &loadedWinCfg);
    }

    std::string targetMap = loadedWinCfg.lastMap.empty() ? "config.json" : loadedWinCfg.lastMap;
    std::string mapErr;
    RobotProfile mapLegacyProfile;
    bool hasLegacyRobotInMap = false;

    scene = ConfigLoader::tryLoadMap(targetMap, mapErr, &mapLegacyProfile, &hasLegacyRobotInMap);
    if (!scene && targetMap != "config.json") {
        session.statusLog.warning("Could not open '" + targetMap + "' (" + mapErr + "), falling back to config.json");
        targetMap = "config.json";
        scene = ConfigLoader::tryLoadMap(targetMap, mapErr, &mapLegacyProfile, &hasLegacyRobotInMap);
    }

    if (!scene) {
        session.statusLog.error("Failed to load '" + targetMap + "': " + mapErr + ". Created empty fallback scene.");
        auto r = std::make_unique<Robot>(glm::vec2(winWidth * 0.5f, winHeight * 0.5f), 15.0f, 300.0f);
        auto env = std::make_unique<Environment>(glm::vec2(22.0f, 20.0f), 980.0f, 700.0f);
        scene = std::make_unique<Scene>(std::move(r), std::move(env));
    }
    session.currentMapPath = fs::u8path(targetMap).generic_u8string();
    session.mapDirty = false;
    session.recentMaps = loadedWinCfg.recentMaps;
    ConfigLoader::pushRecentMap(session.recentMaps, session.currentMapPath);

    // Міграція старого формату settings.json / config.json
    if (legacySettings || (!settingsExists && hasLegacyRobotInMap)) {
        RobotProfile migrated = hasLegacyRobotInMap ? mapLegacyProfile : RobotProfile{};
        if (settingsExists) {
            ConfigLoader::loadLegacyRobotOverrides("settings.json", migrated);
            ConfigLoader::loadAppSettings("settings.json", scene.get(), false, &loadedWinCfg);
        }

        RobotProfile defaultProf;
        std::string defErr;
        bool hasDefaultOnDisk = ConfigLoader::loadRobotProfile("robots/default.json", defaultProf, defErr);

        if (!hasDefaultOnDisk) {
            migrated.name = "default";
            ConfigLoader::saveRobotProfile("robots/default.json", migrated);
            session.currentProfileName = "default";
            ConfigLoader::applyRobotProfile(*scene, migrated);
            session.statusLog.info("Migrated legacy robot settings -> robots/default.json");
        } else if (!ConfigLoader::profilesApproximatelyEqual(migrated, defaultProf)) {
            migrated.name = "migrated";
            ConfigLoader::saveRobotProfile("robots/migrated.json", migrated);
            session.currentProfileName = "migrated";
            ConfigLoader::applyRobotProfile(*scene, migrated);
            session.statusLog.info("Migrated legacy robot settings -> robots/migrated.json");
        } else {
            session.currentProfileName = "default";
            ConfigLoader::applyRobotProfile(*scene, defaultProf);
            if (legacySettings) {
                session.statusLog.info("Migrated settings.json to M1 format (profile 'default')");
            }
        }

        camera.followRobot = loadedWinCfg.followRobot;
        camera.lockViewOnLayoutChange = loadedWinCfg.lockViewOnLayoutChange;
        session.showFpsOverlay = loadedWinCfg.showFpsOverlay;
        session.showHud = loadedWinCfg.showHud;
        session.hideHudWithUi = loadedWinCfg.hideHudWithUi;
        session.keyHints = loadedWinCfg.keyHints;
        session.palettePlace = loadedWinCfg.palettePlace;
        session.sectionGroups = loadedWinCfg.sectionGroups;
        session.hudItems = loadedWinCfg.hudItems;
        session.hudStyle = loadedWinCfg.hudStyle;
        session.telemetryLayout = loadedWinCfg.telemetryLayout;
        session.experimentsSideWidth = loadedWinCfg.experimentsSideWidth;
        if (mapEditor) {
            mapEditor->snapToGrid = loadedWinCfg.snapToGrid;
            mapEditor->snapStep = loadedWinCfg.snapStep;
        }
        session.dockLayoutIni = loadedWinCfg.dockLayoutIni;
        session.sideTabs = loadedWinCfg.sideTabs;
        if (imguiInitialized && !session.dockLayoutIni.empty()) {
            ImGui::LoadIniSettingsFromMemory(session.dockLayoutIni.c_str(), session.dockLayoutIni.size());
        }

        // Одразу записуємо settings.json у новому форматі (старий config.json не чіпаємо)
        AppWindowSettings saveCfg = loadedWinCfg;
        saveCfg.width = session.savedWinWidth;
        saveCfg.height = session.savedWinHeight;
        saveCfg.maximized = session.winMaximized;
        saveCfg.showHud = session.showHud;
        saveCfg.hideHudWithUi = session.hideHudWithUi;
        saveCfg.keyHints = session.keyHints;
        saveCfg.palettePlace = session.palettePlace;
        saveCfg.sectionGroups = session.sectionGroups;
        saveCfg.hudItems = session.hudItems;
        saveCfg.hudStyle = session.hudStyle;
        saveCfg.telemetryLayout = session.telemetryLayout;
        saveCfg.experimentsSideWidth = session.experimentsSideWidth;
        saveCfg.lastMap = session.currentMapPath;
        saveCfg.lastProfile = session.currentProfileName;
        saveCfg.recentMaps = session.recentMaps;
        saveCfg.dockLayoutIni = session.dockLayoutIni;
        saveCfg.sideTabs = session.sideTabs;
        ConfigLoader::saveAppSettings("settings.json", scene.get(), false, &saveCfg);
    } else {
        // Звичайний запуск: застосовуємо збережений профіль і налаштування
        std::string profName = loadedWinCfg.lastProfile.empty() ? "default" : loadedWinCfg.lastProfile;
        RobotProfile prof;
        std::string profErr;
        if (!ConfigLoader::loadRobotProfile("robots/" + profName + ".json", prof, profErr)) {
            if (profName != "default" && ConfigLoader::loadRobotProfile("robots/default.json", prof, profErr)) {
                session.statusLog.warning("Profile '" + profName + "' missing, loaded 'default'");
                profName = "default";
            }
        }
        session.currentProfileName = profName;
        ConfigLoader::applyRobotProfile(*scene, prof);

        ConfigLoader::loadAppSettings("settings.json", scene.get(), false, &loadedWinCfg);
        camera.followRobot = loadedWinCfg.followRobot;
        camera.lockViewOnLayoutChange = loadedWinCfg.lockViewOnLayoutChange;
        session.showFpsOverlay = loadedWinCfg.showFpsOverlay;
        session.showHud = loadedWinCfg.showHud;
        session.hideHudWithUi = loadedWinCfg.hideHudWithUi;
        session.keyHints = loadedWinCfg.keyHints;
        session.palettePlace = loadedWinCfg.palettePlace;
        session.sectionGroups = loadedWinCfg.sectionGroups;
        session.hudItems = loadedWinCfg.hudItems;
        session.hudStyle = loadedWinCfg.hudStyle;
        session.telemetryLayout = loadedWinCfg.telemetryLayout;
        session.experimentsSideWidth = loadedWinCfg.experimentsSideWidth;
        if (mapEditor) {
            mapEditor->snapToGrid = loadedWinCfg.snapToGrid;
            mapEditor->snapStep = loadedWinCfg.snapStep;
        }
        session.dockLayoutIni = loadedWinCfg.dockLayoutIni;
        session.sideTabs = loadedWinCfg.sideTabs;
        if (imguiInitialized && !session.dockLayoutIni.empty()) {
            ImGui::LoadIniSettingsFromMemory(session.dockLayoutIni.c_str(), session.dockLayoutIni.size());
        }

        session.statusLog.info("Ready: map '" + session.currentMapPath + "', profile '" + session.currentProfileName + "'");
    }
}

void App::run() {
    if (!glfwInit()) return;
    std::string configPath = ConfigLoader::getConfigPath("config.json", false);
    ConfigLoader::loadWindowSettings("settings.json", configPath, winWidth, winHeight, session.winMaximized);

    GLFWmonitor* primaryMonitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = glfwGetVideoMode(primaryMonitor);
    winWidth = std::clamp(winWidth, MIN_WIN_WIDTH, mode->width);
    winHeight = std::clamp(winHeight, MIN_WIN_HEIGHT, mode->height);
    session.savedWinWidth = winWidth;
    session.savedWinHeight = winHeight;

    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    glfwWindowHint(GLFW_MAXIMIZED, session.winMaximized ? GLFW_TRUE : GLFW_FALSE);

    window = glfwCreateWindow(winWidth, winHeight, "Robot Simulation", NULL, NULL);
    if (!window) { glfwTerminate(); return; }

    glfwSetWindowSizeLimits(window, MIN_WIN_WIDTH, MIN_WIN_HEIGHT, GLFW_DONT_CARE, GLFW_DONT_CARE);

#ifdef _WIN32
    // Темний заголовок вікна (лише Windows)
    #define DWMWA_CAPTION_COLOR 35
    #define DWMWA_TEXT_COLOR 36
    HWND hwnd = glfwGetWin32Window(window);
    COLORREF titleBarColor = RGB(24, 24, 24);
    COLORREF textColor = RGB(255, 255, 255);
    DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &titleBarColor, sizeof(titleBarColor));
    DwmSetWindowAttribute(hwnd, DWMWA_TEXT_COLOR, &textColor, sizeof(textColor));
#endif
    
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return;

    glfwGetWindowSize(window, &winWidth, &winHeight);
    glfwGetFramebufferSize(window, &fbWidth, &fbHeight);

    glfwSetWindowUserPointer(window, this);
    glfwSetFramebufferSizeCallback(window, &App::onFramebufferSize);
    glfwSetScrollCallback(window, &App::onScroll);

    // Ініціалізація ImGui (docking, ini зберігаємо в settings.json)
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = nullptr;
    // Вимикаємо перемикач вікон ImGui на Ctrl+Tab, у нас ця клавіша ховає інтерфейс
    ImGui::GetCurrentContext()->ConfigNavWindowingKeyNext = 0; // 0 = немає комбінації
    ImGui::GetCurrentContext()->ConfigNavWindowingKeyPrev = 0;
    ImGui::StyleColorsDark();

    ImGuiStyle& style = ImGui::GetStyle();
    style.Colors[ImGuiCol_WindowBg]  = ImVec4(0.098f, 0.098f, 0.106f, 0.94f);
    style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.094f, 0.094f, 0.098f, 1.0f);
    
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    imguiInitialized = true;

    // Завантаження шейдерів та підсистем
    ShaderManager::getInstance()->loadShader("default", "shader.vert", "defaultShader.frag");
    Renderer* renderer = Renderer::getInstance();

    updateViewportRect();

    mapEditor = std::make_unique<MapEditor>();
    guiManager = std::make_unique<GuiManager>();

    initSessionAndScene();
    bool keepFollow = camera.followRobot;
    fitArena();
    camera.followRobot = keepFollow;
    updateWindowTitle();

    renderer->setProjection(camera.getProjection());
    renderer->applyProjectionToAllShaders();

    glPointSize(8.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glfwSetWindowRefreshCallback(window, &App::onWindowRefresh);

    while (!glfwWindowShouldClose(window)) {
        float dt = computeDeltaTime();

        glfwGetWindowSize(window, &winWidth, &winHeight);
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        bool iconified = (glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE);
        // На весь екран розмір вікна не запам'ятовуємо
        if (!session.fullscreen) session.winMaximized = (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE);

        if (!iconified && !session.fullscreen && !session.winMaximized && winWidth > 0 && winHeight > 0) {
            session.savedWinWidth = winWidth;
            session.savedWinHeight = winHeight;
        }

        if (iconified || fbWidth <= 0 || fbHeight <= 0 || winWidth <= 0 || winHeight <= 0) {
            updateViewportRect();
            stepper.reset();
            lastFrameTime = static_cast<float>(glfwGetTime());
            pendingScrollY = 0.0f;
            isMiddlePanning = false;
            glfwWaitEventsTimeout(0.05);
            continue;
        }


        processInput();

        if (state == AppState::Simulation) {
            if (scene) {
                int steps = stepper.beginFrame(dt);
                for (int i = 0; i < steps; ++i) {
                    scene->update(FixedStepper::FIXED_DT);
                }
                if (steps == 0) {
                    scene->updateIdlePreview();
                }
            }
        } else if (state == AppState::Editor) {
            stepper.reset();
            glm::vec2 mouseScreen = getScreenMousePos();
            bool uiCapturesMouse = ImGui::GetIO().WantCaptureMouse ||
                                   !isScreenPointInViewport(mouseScreen) ||
                                   (scene && scene->targetPoint->isDragging) ||
                                   (guiManager && guiManager->movePickBlocksEditor()); // Move to...: клік вибирає ціль
            if (mapEditor->update(window, scene.get(), getScreenToWorldMousePos(), uiCapturesMouse)) {
                session.mapDirty = true;
            }
            if (scene) scene->updateEditor();
        } else {
            // Experiments: сцена не оновлюється
            stepper.reset();
        }

        if (camera.followRobot && scene && scene->getRobot()) {
            float alpha = 1.0f - std::exp(-12.0f * dt);
            camera.centerOn(glm::mix(camera.center, scene->getRobot()->entityPos, alpha));
        }

        updateWindowTitle();
        renderFrame();
        glfwPollEvents();

        // Питаємо про незбережені зміни, якщо вікно закривають хрестиком
        if (glfwWindowShouldClose(window) && guiManager && !guiManager->allowWindowClose
            && (session.mapDirty || guiManager->routeDirty(scene.get(), session) || guiManager->experimentsNeedQuitQuestion())) {
            glfwSetWindowShouldClose(window, GLFW_FALSE);
            guiManager->requestQuitWithUnsavedCheck(scene.get(), session);
        }
    }
}

// Зберігаємо прямокутник готового кадру у PNG
// ImGui рахує згори і в логічних пікселях, OpenGL - знизу і в пікселях буфера
void App::saveChartImage(const ExperimentResultsView::ChartImageRequest& shot) {
    int fbW = 0, fbH = 0;
    glfwGetFramebufferSize(window, &fbW, &fbH);
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    const int x = std::clamp(static_cast<int>(std::floor(shot.x * scale.x)), 0, std::max(0, fbW - 1));
    const int top = std::clamp(static_cast<int>(std::floor(shot.y * scale.y)), 0, std::max(0, fbH - 1));
    const int w = std::min(static_cast<int>(std::floor(shot.w * scale.x)), fbW - x);
    const int h = std::min(static_cast<int>(std::floor(shot.h * scale.y)), fbH - top);
    if (w <= 0 || h <= 0) {
        session.statusLog.error("Cannot save the chart image: the chart is outside the window");
        return;
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(w) * static_cast<size_t>(h) * 3u);
    glPixelStorei(GL_PACK_ALIGNMENT, 1); // рядки без вирівнювання до 4 байтів
    glReadBuffer(GL_BACK);
    glReadPixels(x, fbH - top - h, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    // OpenGL віддає рядки знизу вгору, PNG пише згори вниз
    const size_t rowBytes = static_cast<size_t>(w) * 3u;
    std::vector<unsigned char> flipped(pixels.size());
    for (int row = 0; row < h; ++row) {
        std::copy(pixels.begin() + static_cast<std::ptrdiff_t>(static_cast<size_t>(h - 1 - row) * rowBytes),
                  pixels.begin() + static_cast<std::ptrdiff_t>(static_cast<size_t>(h - row) * rowBytes),
                  flipped.begin() + static_cast<std::ptrdiff_t>(static_cast<size_t>(row) * rowBytes));
    }
    const std::string path = ExperimentResultsFile::writeBytes(shot.folder, shot.fileName, PngFile::encode(flipped, w, h));
    if (path.empty()) session.statusLog.error("Cannot write " + shot.fileName);
    else session.statusLog.success("Saved " + path);
}

void App::renderFrame() {
    if (isRenderingFrame || !imguiInitialized || !window) return;

    glfwGetWindowSize(window, &winWidth, &winHeight);
    glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
    bool iconified = (glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE);
    // Те саме, що в головному циклі
    if (!session.fullscreen) session.winMaximized = (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE);

    if (!iconified && !session.fullscreen && !session.winMaximized && winWidth > 0 && winHeight > 0) {
        session.savedWinWidth = winWidth;
        session.savedWinHeight = winHeight;
    }

    if (iconified || fbWidth <= 0 || fbHeight <= 0 || winWidth <= 0 || winHeight <= 0) {
        updateViewportRect();
        return;
    }

    isRenderingFrame = true;

    // 1. Спершу кадр ImGui та DockSpace, щоб centralViewportRect був точним
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    if (guiManager) {
        guiManager->render(window, scene, mapEditor.get(), stepper, camera, session, state, winWidth, winHeight);
    }

    updateViewportRect();
    if (pendingInitialFit) {
        pendingInitialFit = false;
        bool keepFollow = camera.followRobot;
        fitArena();
        camera.followRobot = keepFollow;
    }


    Renderer* renderer = Renderer::getInstance();
    renderer->setProjection(camera.getProjection());
    renderer->applyProjectionToAllShaders();

    // 2. Очищуємо весь framebuffer фоном інтерфейсу
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(0.11f, 0.11f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // 3. Малюємо сцену лише в прямокутнику центрального dock-вузла
    int glX = 0, glY = 0, glW = 0, glH = 0;
    computeGlViewport(glX, glY, glW, glH);
    if (scene && glW > 0 && glH > 0 && state != AppState::Experiments) { // Experiments закриває карту
        glViewport(glX, glY, glW, glH);
        glEnable(GL_SCISSOR_TEST);
        glScissor(glX, glY, glW, glH);
        glClearColor(0.157f, 0.157f, 0.157f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        scene->render(renderer, state);
        glDisable(GL_SCISSOR_TEST);
    }


    // 4. Малюємо ImGui поверх кадру
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    // Знімок графіка: кадр уже намальовано, беремо з нього прямокутник
    ExperimentResultsView::ChartImageRequest shot;
    if (guiManager && guiManager->takeChartImageRequest(shot)) saveChartImage(shot);

    glfwSwapBuffers(window);
    isRenderingFrame = false;
}

void App::processInput() {
    // Читаємо клавіші через реєстр дій
    actionInput.beginFrame(window);

    // Клавіші pie-меню читаємо тут: у GLFW клавіша фізична, а ImGui перекладає ` за розкладкою
    if (guiManager) {
        for (const PieDef* def : allPieDefs()) {
            guiManager->setPieKey(def->trigger, actionInput.pressed(def->trigger), actionInput.keyDown(def->trigger));
        }
    }

    // На весь екран: діє в усіх режимах
    if (actionInput.pressed(Action::ToggleFullscreen) || session.fullscreenRequest) {
        session.fullscreenRequest = false;
        toggleFullscreen();
    }

    // Experiments: карти немає, миша і клавіші симуляції не діють
    if (state == AppState::Experiments) {
        pendingScrollY = 0.0f;
        isMiddlePanning = false;
        return;
    }

    glm::vec2 mouseScreen = getScreenMousePos();
    const bool mouseOverMap = !ImGui::GetIO().WantCaptureMouse && isScreenPointInViewport(mouseScreen);

    // 1. Керування камерою (лише коли курсор над картою)
    if (pendingScrollY != 0.0f) {
        if (mouseOverMap) {
            float factor = std::pow(1.15f, pendingScrollY);
            camera.zoomAt(mouseScreen, factor);
        }
        pendingScrollY = 0.0f;
    }

    int middleMouseState = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE);
    // Alt + середня кнопка над HUD тягне HUD, камеру не рухаємо
    const bool hudDragActive = guiManager && guiManager->isHudDragging();
    if (middleMouseState == GLFW_PRESS && !hudDragActive) {
        if (!isMiddlePanning && mouseOverMap) {
            isMiddlePanning = true;
            lastPanMouseScreen = mouseScreen;
        } else if (isMiddlePanning) {
            glm::vec2 delta = mouseScreen - lastPanMouseScreen;
            lastPanMouseScreen = mouseScreen;
            if (glm::dot(delta, delta) > 0.0f) {
                camera.pan(delta);
                camera.followRobot = false;
            }
        }
    } else {
        isMiddlePanning = false;
    }

    const bool isCtrlDownAny = actionInput.ctrlDown();

    // Над графіком Telemetry F належить графіку, у редакторі F спершу показує вибраний об'єкт
    // Fit Arena з палітри чи pie-меню від місця курсора не залежить
    const bool fitByName = ActionInput::fired(Action::CameraFit);
    if (fitByName || (!ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantTextInput
        && !(guiManager && guiManager->telemetryPlotHovered()))) {
        if (!fitByName && state == AppState::Editor && actionInput.pressed(Action::EditorFrame) && frameEditorSelection()) {
            session.statusLog.info("Camera on the selected object");
        } else if (actionInput.pressed(Action::CameraFit)) {
            fitArena();
            session.statusLog.info("Camera fit to arena");
        }
    }

    if (!scene) return;
    Robot* robot = scene->getRobot();

    // 2. Перетягування цілі лівою кнопкою (світові координати через Camera2D)
    int leftMouseState = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT);
    glm::vec2 mouseWorld = getScreenToWorldMousePos();

    // Alt + курсор над точкою маршруту: підсвічуємо точку
    const bool isAltDown = actionInput.altDown();
    // Replay: маршрут і ціль мишею не змінюємо
    const bool replayLock = guiManager && guiManager->replayActive();
    const bool waypointsClickable = mouseOverMap && state == AppState::Simulation && scene->showWaypoints && !replayLock;
    scene->mission.hoveredIndex = (isAltDown && waypointsClickable && scene->mission.draggingIndex < 0)
        ? scene->mission.hitTest(mouseWorld) : -1;

    if (leftMouseState == GLFW_PRESS && !replayLock) {
        if (!wasLeftMouseDownForTarget) {
            wasLeftMouseDownForTarget = true;
            // Спершу перевіряємо точки маршруту
            const int hitWaypoint = waypointsClickable ? scene->mission.hitTest(mouseWorld) : -1;
            if (hitWaypoint >= 0 && isAltDown) {
                // Alt + ЛКМ по точці: відкриваємо її вікно, точку не тягнемо
                scene->mission.selectedIndex = hitWaypoint;
                if (guiManager) guiManager->openWaypointWindow();
            } else {
                if (mouseOverMap && state == AppState::Simulation) {
                    // Клік по карті закриває вікно точки
                    // Вибір лишається, тільки якщо клацнули по самій точці
                    if (guiManager) guiManager->closeWaypointWindow();
                    if (hitWaypoint != scene->mission.selectedIndex) scene->mission.selectedIndex = -1;
                }
                if (hitWaypoint >= 0 && !scene->routeMode) {
                    // Single target: точки не рухаються, клік по точці робить її ціллю
                    const bool alreadyGoal = scene->targetPoint->active
                        && glm::distance(scene->targetPoint->entityPos, scene->mission.pointPos(hitWaypoint)) < 0.5f;
                    if (!alreadyGoal) {
                        scene->setSingleGoalToWaypoint(hitWaypoint);
                        session.statusLog.info("Target: waypoint #" + std::to_string(hitWaypoint + 1));
                    }
                    scene->mission.selectedIndex = hitWaypoint;
                } else if (hitWaypoint >= 0) {
                    scene->mission.draggingIndex = hitWaypoint;
                    // Тягнемо точку, до якої їде робот -> зупиняємо рух
                    if (hitWaypoint == scene->mission.currentIndex) scene->stopTask();
                } else if (mouseOverMap && (state == AppState::Simulation || scene->mission.empty())
                           && scene->targetPoint->containsPoint(mouseWorld)) {
                    // У редакторі точки рухає сам редактор, ціль тягнемо лише без маршруту
                    scene->targetPoint->isDragging = true;
                    scene->targetPoint->isMovingTo = false;
                }
            }
        }
        if (scene->mission.draggingIndex >= 0) {
            scene->moveWaypoint(scene->mission.draggingIndex, mouseWorld);
        } else if (scene->targetPoint->isDragging) {
            scene->targetPoint->entityPos = mouseWorld;
            scene->requestPathUpdate();
            // Ціль стоїть у поточній точці маршруту: точка переїжджає разом з нею
            // (у Single target ціль вільна і точку не тягне)
            if (scene->routeActive()) {
                scene->moveWaypoint(scene->mission.currentIndex, mouseWorld);
            }
        }
    } else if (leftMouseState == GLFW_RELEASE) {
        wasLeftMouseDownForTarget = false;
        scene->targetPoint->isDragging = false;
        // Точку відпустили: у Shortest route перераховуємо порядок
        if (scene->mission.draggingIndex >= 0 && scene->mission.autoOrder) scene->optimizeMissionOrder();
        scene->mission.draggingIndex = -1;
    }

    // 3. Робот та плеєр керуються лише в режимі симуляції
    if (state == AppState::Simulation && robot) {
        if (!ImGui::GetIO().WantTextInput) {
            // Пауза часу: Space або P, діє і під час Replay
            if (actionInput.pressed(Action::PauseTime)) {
                stepper.togglePause();
                session.statusLog.info(stepper.paused ? "Simulation time paused" : "Simulation time resumed");
            }
            // GO / STOP: Enter, таймер симуляції не чіпаємо
            // Під час Replay завдання не зупиняємо
            else if (!replayLock && actionInput.pressed(Action::ToggleTask)) {
                if (scene->autonomousMode && scene->targetPoint->active) {
                    scene->toggleTask();
                    session.statusLog.info(scene->targetPoint->isMovingTo ? "Autopilot started" : "Autopilot stopped");
                }
            }

            // Крок на паузі: '.'
            if (actionInput.pressed(Action::StepTime) && stepper.paused) {
                stepper.requestSingleStep();
            }

            // Швидкість часу: '[' повільніше, ']' швидше
            if (actionInput.pressed(Action::TimeSlower)) {
                stepper.stepDownTimeScale();
            }
            if (actionInput.pressed(Action::TimeFaster)) {
                stepper.stepUpTimeScale();
            }
            // Backspace: швидкість назад до x1
            if (actionInput.pressed(Action::TimeNormal)) {
                stepper.setTimeScale(1.0f);
            }
        }

        if (!scene->autonomousMode) {
            if (isCtrlDownAny || ImGui::GetIO().WantTextInput) {
                robot->stopCommand();
            } else {
                // Танкове керування: throttle (W = +1, S = -1), turn (D = +1, A = -1)
                float throttle = 0.0f;
                float turn = 0.0f;
                if (actionInput.held(Action::DriveForward)) throttle += 1.0f;
                if (actionInput.held(Action::DriveBackward)) throttle -= 1.0f;
                if (actionInput.held(Action::TurnRight)) turn += 1.0f;
                if (actionInput.held(Action::TurnLeft)) turn -= 1.0f;
                RobotPhysics::applyManualInput(*robot, throttle, turn);
            }
        } else {
            // ПКМ - ціль (поки кнопка натиснута, їде за курсором)
            // Shift + ПКМ - нова точка в кінець маршруту, одна на натискання
            static bool wasRightMouseDown = false;
            const bool isRightMouseDown = (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
            const bool isShiftDown = actionInput.shiftDown();
            if (isRightMouseDown && mouseOverMap && !replayLock) {
                // ПКМ теж закриває вікно точки
                if (!wasRightMouseDown && guiManager) guiManager->closeWaypointWindow();
                if (isShiftDown) {
                    if (!wasRightMouseDown) {
                        scene->addWaypoint(getScreenToWorldMousePos());
                    }
                } else if (scene->mission.empty()) {
                    scene->setTarget(getScreenToWorldMousePos());
                } else {
                    // Є маршрут: ПКМ його не чіпає, ставимо вільну ціль (Single target)
                    if (!wasRightMouseDown && scene->routeMode) {
                        session.statusLog.info("Single target mode: the route is kept, GO drives to the target only");
                    }
                    scene->setFreeTarget(getScreenToWorldMousePos());
                }
            }
            wasRightMouseDown = isRightMouseDown;
        }

        // Скидання прогону: Ctrl+R
        if (actionInput.pressed(replayLock ? Action::ReplayRestart : Action::ResetRun) && !ImGui::GetIO().WantTextInput) {
            if (replayLock) {
                guiManager->requestReplayRestart();
            } else {
                scene->resetRobotState(false);
                stepper.resetClock();
                session.statusLog.info("Run reset to start pose");
            }
        }
    }

    if (actionInput.pressed(Action::ToggleInterface) && guiManager && !ImGui::GetIO().WantTextInput) {
        guiManager->showUi = !guiManager->showUi;
    }
}

glm::vec2 App::getScreenMousePos() const {
    double mouseX = 0.0, mouseY = 0.0;
    glfwGetCursorPos(window, &mouseX, &mouseY);
    return glm::vec2(static_cast<float>(mouseX), static_cast<float>(mouseY));
}

glm::vec2 App::getScreenToWorldMousePos() const {
    return camera.screenToWorld(getScreenMousePos());
}

float App::computeDeltaTime() {
    float currentTime = static_cast<float>(glfwGetTime());
    if (!hasLastFrameTime) {
        lastFrameTime = currentTime;
        hasLastFrameTime = true;
        return 0.0f;
    }
    float dt = currentTime - lastFrameTime;
    lastFrameTime = currentTime;
    return (dt > 0.1f) ? 0.1f : dt;
}
