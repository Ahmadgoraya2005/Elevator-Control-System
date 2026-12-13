#include <QApplication>
#include <cassert>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <unistd.h>

#include "common/Types.h"
#include "gui/MainWindow.h"

using namespace elevator;
using namespace elevator::gui;

int main(int argc, char* argv[]) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }

    QApplication app(argc, argv);

    const std::string dbPath =
        "/tmp/b2_phase9_gui_" + std::to_string(::getpid()) + ".db";
    std::error_code ec;
    std::filesystem::remove(dbPath, ec);
    std::filesystem::remove(dbPath + "-wal", ec);
    std::filesystem::remove(dbPath + "-shm", ec);

    {
        MainWindow window(dbPath);
        window.show();
        app.processEvents();

        // 1. Submit hall calls & cabin destination via GUI actions
        window.triggerHallCall(5, Direction::UP, 4);
        window.triggerHallCall(8, Direction::DOWN, 3);
        window.triggerCabinDestination('A', 7);

        // 2. Inject simulated fault on Elevator B, then resolve it
        window.triggerFaultSimulation('B', FaultType::DOOR_MALFUNCTION);
        window.stepSimulationTick();
        app.processEvents();

        window.triggerResolveLatestFault();

        // 3. Advance simulation ticks so dispatcher assigns calls and SQLite logs snapshots
        for (int i = 0; i < 18; ++i) {
            window.stepSimulationTick();
            app.processEvents();
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }

        const auto stats = window.currentDispatcherStats();
        assert(stats.totalReceived == 2);
        assert(stats.pendingCount == 0);

        const auto dbCounts = window.currentDatabaseCounts();
        assert(dbCounts.hallRequests == 2);
        assert(dbCounts.cabinRequests == 1);
        assert(dbCounts.maintenanceLogs == 1);
        assert(dbCounts.elevatorTelemetry >= 3);
        assert(dbCounts.energyLogs >= 3);

        // 4. Test Emergency Recall toggle
        window.triggerEmergencyRecall(true);
        window.stepSimulationTick();
        window.triggerEmergencyRecall(false);
        app.processEvents();
    }

    std::filesystem::remove(dbPath, ec);
    std::filesystem::remove(dbPath + "-wal", ec);
    std::filesystem::remove(dbPath + "-shm", ec);

    std::cout << "[PASS] testQt6MainWindowAndEndToEndControls\n";
    std::cout << "\nAll Phase 9 Qt6 GUI integration tests passed!\n";
    return 0;
}
