cmake_minimum_required(VERSION 3.16)
project(ElevatorControlSystem VERSION 0.11.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
add_compile_definitions(QT_NO_KEYWORDS)

add_compile_options(-Wall -Wextra -pedantic)

find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(elevator_core STATIC
    src/car_controller/Elevator.cpp
    src/car_controller/StopScheduler.cpp
    src/car_controller/CarController.cpp
    src/dispatcher/RequestQueue.cpp
    src/dispatcher/AssignmentEngine.cpp
    src/dispatcher/Dispatcher.cpp
    src/energy_maintenance/EnergyMonitor.cpp
    src/energy_maintenance/BankerAlgorithm.cpp
    src/energy_maintenance/DeadlockDetector.cpp
    src/energy_maintenance/MaintenanceManager.cpp
    src/ipc/PipeChannel.cpp
    src/ipc/NamedFifo.cpp
    src/signals/SignalHandler.cpp
    src/processes/Supervisor.cpp
    src/synchronization/SyncPrimitives.cpp
    src/threads/ManagedPthread.cpp
    src/persistence/DatabaseManager.cpp
    src/gui/ElevatorShaftWidget.cpp
    src/gui/MainWindow.cpp
)

target_include_directories(elevator_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(elevator_core PUBLIC
    Threads::Threads
    SQLite::SQLite3
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)

add_executable(elevator_module_proc
    src/processes/module_main.cpp
)

target_link_libraries(elevator_module_proc PRIVATE
    elevator_core
)

add_executable(elevator_sim
    src/main.cpp
)

target_link_libraries(elevator_sim PRIVATE
    elevator_core
)

add_dependencies(elevator_sim elevator_module_proc)

enable_testing()

add_executable(test_phase2_core
    tests/unit/test_phase2_core.cpp
)
target_link_libraries(test_phase2_core PRIVATE elevator_core)
add_test(NAME Phase2CoreTests COMMAND test_phase2_core)

add_executable(test_phase3_car_controller
    tests/unit/test_phase3_car_controller.cpp
)
target_link_libraries(test_phase3_car_controller PRIVATE elevator_core)
add_test(NAME Phase3CarControllerTests COMMAND test_phase3_car_controller)

add_executable(test_phase4_dispatcher
    tests/unit/test_phase4_dispatcher.cpp
)
target_link_libraries(test_phase4_dispatcher PRIVATE elevator_core)
add_test(NAME Phase4DispatcherTests COMMAND test_phase4_dispatcher)

add_executable(test_phase5_energy_maintenance
    tests/unit/test_phase5_energy_maintenance.cpp
)
target_link_libraries(test_phase5_energy_maintenance PRIVATE elevator_core)
add_test(NAME Phase5EnergyMaintenanceTests COMMAND test_phase5_energy_maintenance)

add_executable(test_phase6_ipc_processes
    tests/integration/test_phase6_ipc_processes.cpp
)
target_link_libraries(test_phase6_ipc_processes PRIVATE elevator_core)
add_dependencies(test_phase6_ipc_processes elevator_module_proc)
add_test(NAME Phase6IpcProcessesTests COMMAND test_phase6_ipc_processes)

add_executable(test_phase7_concurrency_stress
    tests/stress/test_phase7_concurrency_stress.cpp
)
target_link_libraries(test_phase7_concurrency_stress PRIVATE elevator_core)
add_test(NAME Phase7ConcurrencyStressTests COMMAND test_phase7_concurrency_stress)

add_executable(test_phase8_persistence
    tests/integration/test_phase8_persistence.cpp
)
target_link_libraries(test_phase8_persistence PRIVATE elevator_core)
add_test(NAME Phase8PersistenceTests COMMAND test_phase8_persistence)

add_executable(test_phase9_gui
    tests/integration/test_phase9_gui.cpp
)
target_link_libraries(test_phase9_gui PRIVATE elevator_core)
add_test(NAME Phase9GuiIntegrationTests COMMAND test_phase9_gui)

add_executable(test_phase10_xv6_syscalls
    tests/unit/test_phase10_xv6_syscalls.cpp
)
target_link_libraries(test_phase10_xv6_syscalls PRIVATE elevator_core)
add_test(NAME Phase10Xv6SyscallsTests COMMAND test_phase10_xv6_syscalls)

add_executable(test_phase11_end_to_end_scenarios
    tests/e2e/test_phase11_end_to_end_scenarios.cpp
)
target_link_libraries(test_phase11_end_to_end_scenarios PRIVATE elevator_core)
add_dependencies(test_phase11_end_to_end_scenarios elevator_module_proc)
add_test(NAME Phase11EndToEndScenariosTests COMMAND test_phase11_end_to_end_scenarios)
