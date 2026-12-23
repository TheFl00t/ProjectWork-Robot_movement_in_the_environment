#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include "AppState.h"
#include "Scene.h"
#include "MapEditor.h"
#include "GuiManager.h"
#include "FixedStepper.h"
#include "ActionInput.h"
#include "../view/Camera2D.h"
#include <memory>
#include <string>

/// @brief Головний клас додатку, що керує життєвим циклом програми (ініціалізація, цикл оновлення, рендеринг)
class App {
private:
    static constexpr int MIN_WIN_WIDTH = 960;
    static constexpr int MIN_WIN_HEIGHT = 600;

    GLFWwindow* window = nullptr;              // Вказівник на вікно GLFW
    std::unique_ptr<Scene> scene;              // Сцена
    std::unique_ptr<MapEditor> mapEditor;      // Редактор карти
    std::unique_ptr<GuiManager> guiManager;    // Менеджер графічного інтерфейсу (ImGui)
    Camera2D camera;                           // 2D-камера
    SessionContext session;                    // Поточна карта, профіль робота, журнал повідомлень
    std::string lastWindowTitle;
    AppState state = AppState::Simulation;     // Поточний стан (Симуляція або Редактор)
    // Місце і розмір вікна до F11
    int windowedX = 0, windowedY = 0, windowedW = 1280, windowedH = 800;
    bool windowedMaximized = false;

    int winWidth = 1280;                       // Ширина вікна
    int winHeight = 800;                       // Висота вікна
    int fbWidth = 1280;                        // Ширина framebuffer
    int fbHeight = 800;                        // Висота framebuffer

    float pendingScrollY = 0.0f;               // Рух колеса миші за кадр
    bool isMiddlePanning = false;              // Панорамування середньою кнопкою
    glm::vec2 lastPanMouseScreen{ 0.0f, 0.0f };
    bool wasLeftMouseDownForTarget = false;

    bool imguiInitialized = false;
    bool isRenderingFrame = false;             // Захист від повторного входу під час ресайзу у Windows
    bool pendingInitialFit = true;             // Вписати арену на першому кадрі
    float lastFrameTime = 0.0f;
    bool hasLastFrameTime = false;
    ActionInput actionInput;                   // Клавіатура через реєстр дій
    FixedStepper stepper;                      // Фіксований крок симуляції (1/120 с)

    float computeDeltaTime();
    void initSessionAndScene();
    void updateWindowTitle();
    void processInput();
    void renderFrame();
    void saveChartImage(const ExperimentResultsView::ChartImageRequest& shot); // знімок графіка у PNG
    void updateViewportRect();
    void computeGlViewport(int& glX, int& glY, int& glW, int& glH) const;
    bool isScreenPointInViewport(const glm::vec2& screenPt) const;
    void fitArena();
    bool frameEditorSelection();               // F у редакторі: показати вибраний об'єкт
    void toggleFullscreen();                   // F11
    glm::vec2 getScreenMousePos() const;
    glm::vec2 getScreenToWorldMousePos() const;

    static void onFramebufferSize(GLFWwindow* win, int newFbW, int newFbH);
    static void onWindowRefresh(GLFWwindow* win);
    static void onScroll(GLFWwindow* win, double xoffset, double yoffset);

public:
    App() = default;
    ~App();
    void run();
};
