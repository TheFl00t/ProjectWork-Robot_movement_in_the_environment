cmake_minimum_required(VERSION 3.10)

set(PROJECT_NAME RobotSimulation)
project(${PROJECT_NAME} VERSION 2.0.0)

# Налаштування C++
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Додаємо папку cmake для пошуку модулів (FindGLFW3.cmake)
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${CMAKE_SOURCE_DIR}/cmake)

# Пошук пакетів
find_package(OpenGL REQUIRED)
find_package(glfw3 REQUIRED)

# Збираємо файли ImGui
file(GLOB IMGUI_FILES
    dependencies/imgui/*.cpp
    dependencies/imgui/*.h
)

# Увесь код, крім main.cpp, компілюється один раз в об'єктну бібліотеку,
# з неї збираються всі три exe
add_library(robot_objects OBJECT
    # Config
    src/config.h
    src/glad.c
    src/json.hpp

    # ImGui
    ${IMGUI_FILES}

    # Model
    src/model/Entity.h
    src/model/IEntityVisitor.h
    src/model/MotionModel.h
    src/model/AutopilotParams.h
    src/model/AutopilotDebug.h
    src/model/MapLabel.h
    src/model/Mission.h
    src/model/WaypointSettings.h
    src/model/RunTelemetry.h
    src/model/PathTypes.h
    src/model/ActionHints.h
    src/model/ActionRegistry.h
    src/model/PlaceRef.h
    src/model/SpawnMarker.h
    src/model/RouteFile.h
    src/model/Experiment.h
    src/model/ExperimentResults.h
    src/model/ChartAxis.h
    src/model/TextOrder.h
    src/model/RobotProfile.h
    src/model/Obstacle.cpp
    src/model/Environment.cpp
    src/model/Robot.cpp
    src/model/CircleObstacle.cpp
    src/model/RectObstacle.cpp
    src/model/Point.cpp
    src/model/Line.cpp
    src/model/Lidar.cpp
    src/model/PathEntity.cpp
    src/model/NavGrid.cpp
    src/model/TargetPoint.cpp

    # View
    src/view/Camera2D.h
    src/view/Camera2D.cpp
    src/view/Shader.cpp
    src/view/Renderer.cpp
    src/view/ShaderManager.cpp
    src/view/Mesh.h
    src/view/CircleMesh.cpp
    src/view/RectMesh.cpp
    src/view/PointMesh.cpp
    src/view/LineMesh.cpp
    src/view/LidarMesh.cpp
    src/view/PathMesh.cpp

    # Controller
    src/controller/App.cpp
    src/controller/ActionInput.cpp
    src/controller/Scene.cpp
    src/controller/ConfigLoader.cpp
    src/controller/MapEditor.cpp
    src/controller/AppState.h
    src/controller/ModeSwitch.h
    src/controller/ModeSwitch.cpp
    src/controller/LidarProcessor.cpp
    src/controller/Pathfinder.cpp
    src/controller/StatusLog.h
    src/controller/StatusLog.cpp
    src/controller/DockLayoutMath.h
    src/controller/SideTabManager.h
    src/controller/StatusBarFormat.h
    src/controller/HudConfig.h
    src/controller/TelemetryLayout.h
    src/controller/PngFile.h
    src/controller/SectionOrder.h
    src/controller/SectionUi.h
    src/controller/UiFlow.h
    src/controller/SectionUi.cpp
    src/controller/HelpUi.cpp
    src/controller/GuiManager.cpp
    src/controller/GuiBars.cpp
    src/controller/GuiSimPanels.cpp
    src/controller/GuiEditorPanels.cpp
    src/controller/GuiOverlays.cpp
    src/controller/GuiPalette.cpp
    src/controller/GuiEditorMenus.cpp
    src/controller/GuiEditorHistory.cpp
    src/controller/EditorHistory.cpp
    src/controller/GuiPie.cpp
    src/controller/GuiDocking.cpp
    src/controller/GuiWindows.cpp
    src/controller/FixedStepper.h
    src/controller/RobotPhysics.cpp
    src/controller/PathFollower.cpp
    src/controller/AutopilotDebugOverlay.h
    src/controller/AutopilotDebugOverlay.cpp
    src/controller/MissionOverlay.h
    src/controller/RouteOrder.h
    src/controller/MissionOverlay.cpp
    src/controller/HeadlessSim.cpp
    src/controller/Benchmark.cpp
    src/controller/ExperimentFile.cpp
    src/controller/ExperimentRunner.cpp
    src/controller/ExperimentsPage.cpp
    src/controller/ExperimentResultsView.cpp
    src/controller/ChartDraw.cpp
    src/controller/ExperimentResultsFile.cpp
    src/controller/ExperimentReplay.cpp
    src/controller/Cli.cpp
    src/controller/CliSession.cpp
    src/controller/CliWizard.cpp
    src/controller/Console.cpp
    src/controller/ConsoleWidgets.cpp
)

target_include_directories(robot_objects
    PRIVATE dependencies
    PRIVATE dependencies/imgui
)

# 1. Головна програма з вікном: RobotSimulation.exe
add_executable(${PROJECT_NAME} src/main.cpp $<TARGET_OBJECTS:robot_objects>)

# 2. Консольна програма: robotsim.exe. Код той самий, але це завжди програма консолі,
#    бо RobotSimulation.exe у Release збирається без консолі й у терміналі нічого не друкує.
#    ROBOT_CONSOLE_APP: main.cpp не відкриває вікно
add_executable(robotsim src/main.cpp $<TARGET_OBJECTS:robot_objects>)
target_compile_definitions(robotsim PRIVATE ROBOT_CONSOLE_APP)
target_include_directories(robotsim
    PRIVATE dependencies
    PRIVATE dependencies/imgui
)
if(WIN32)
    target_link_libraries(robotsim PRIVATE ${GLFW3_LIBRARY} OpenGL::GL dwmapi comdlg32)
else()
    target_link_libraries(robotsim PRIVATE ${GLFW3_LIBRARY} OpenGL::GL)
endif()
# robotsim лежить поруч із головною програмою і бере її файли даних (maps/, robots/ ...)
add_dependencies(robotsim ${PROJECT_NAME})

# 3. Тести без вікна: robot_tests.exe. Запускати з кореня проєкту (читає maps/) або через ctest
add_executable(robot_tests tests/tests.cpp $<TARGET_OBJECTS:robot_objects>)
target_include_directories(robot_tests
    PRIVATE dependencies
    PRIVATE dependencies/imgui
)
if(WIN32)
    target_link_libraries(robot_tests PRIVATE ${GLFW3_LIBRARY} OpenGL::GL dwmapi comdlg32)
else()
    target_link_libraries(robot_tests PRIVATE ${GLFW3_LIBRARY} OpenGL::GL)
endif()
enable_testing()
add_test(NAME robot_tests COMMAND robot_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# MinGW: бібліотеки компілятора (libstdc++, libgcc, winpthread) вшиваємо в exe,
# інакше на комп'ютері без MSYS2 програма не запуститься
if(MINGW)
    target_link_options(${PROJECT_NAME} PRIVATE -static)
    target_link_options(robotsim PRIVATE -static)
    target_link_options(robot_tests PRIVATE -static)
endif()

# Якщо ми збираємо Release (фінальну версію), то приховуємо консоль
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    # У Release режимі: додаємо властивість WIN32_EXECUTABLE, 
    # це додає прапор -mwindows, який прибирає чорне вікно.
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE ON)
endif()

# Шляхи для заголовків (Include Directories)
target_include_directories(${PROJECT_NAME} 
    PRIVATE dependencies
    PRIVATE dependencies/imgui
)

# Лінковка бібліотек
if(WIN32)
    target_link_libraries(${PROJECT_NAME}
        PRIVATE ${GLFW3_LIBRARY} OpenGL::GL dwmapi comdlg32
    )
else()
    target_link_libraries(${PROJECT_NAME}
        PRIVATE ${GLFW3_LIBRARY} OpenGL::GL
    )
endif()

# 1. Копіюємо налаштування, карти, маршрути, експерименти і профілі робота поруч із .exe.
#    Лише коли файла там ще немає (tools/copy_if_missing.cmake): програма сама зберігає їх поруч із .exe,
#    і копіювання при кожній збірці стирало б збережене.
#    Щоб знову взяти файл із папки проєкту, видаліть його з папки збірки.
set(ROBOT_DATA_FILES
    config.json
    settings_default.json
    maps/open.json
    maps/cluttered.json
    maps/maze.json
    routes/maze_points.json
    routes/maze_tour.json
    experiments/cluttered_search.json
    experiments/drive_cluttered.json
    experiments/drive_cluttered_seed123.json
    experiments/drive_cluttered_seed7.json
    experiments/drive_maze.json
    experiments/drive_maze_seed123.json
    experiments/drive_maze_seed7.json
    experiments/drive_open.json
    experiments/drive_open_seed123.json
    experiments/drive_open_seed7.json
    experiments/lookahead_cluttered.json
    experiments/lookahead_maze.json
    experiments/maze_algorithms.json
    experiments/open_lookahead.json
    experiments/search_cluttered.json
    experiments/search_cluttered_cell10.json
    experiments/search_cluttered_cell15.json
    experiments/search_cluttered_cell30.json
    experiments/search_cluttered_seed123.json
    experiments/search_cluttered_seed7.json
    experiments/search_maze.json
    experiments/search_maze_seed123.json
    experiments/search_maze_seed7.json
    experiments/search_open.json
    experiments/search_open_seed123.json
    experiments/search_open_seed7.json
    robots/default.json
    robots/slow.json
    robots/fast.json
)
foreach(dataFile ${ROBOT_DATA_FILES})
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            "-DSRC=${CMAKE_SOURCE_DIR}/${dataFile}"
            "-DDST=$<TARGET_FILE_DIR:${PROJECT_NAME}>/${dataFile}"
            -P "${CMAKE_SOURCE_DIR}/tools/copy_if_missing.cmake"
    )
endforeach()

# 2. Копіюємо всю папку src/shaders у папку збірки (зберігаючи структуру src/shaders)
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${PROJECT_NAME}>/src/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/src/shaders"
    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/src/shaders"
)
