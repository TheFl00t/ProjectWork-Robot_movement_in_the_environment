/* 
    Курсова робота: Симуляція робота в 2D середовищі
    Студент: Худик Данiiл
    Група: IKM223-д
    Рік: 2026
 */

#include "config.h"
#include "controller/App.h"
#include "controller/Cli.h"

int main(int argc, char** argv) {
#ifdef ROBOT_CONSOLE_APP
    // robotsim.exe: консольна програма без вікна
    return Cli::runConsoleApp(argc, argv);
#else
    // З аргументами - консольний режим без вікна
    if (argc > 1) return Cli::run(argc, argv);

    // Створення екземпляру додатку
    App app;
    
    // Запуск головного циклу
    app.run();
    
    return 0;
#endif
}
