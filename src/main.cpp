#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <thread>

#include "car_controller/CarController.h"
#include "common/Config.h"
#include "common/Types.h"
#include "dispatcher/Dispatcher.h"
#include "energy_maintenance/EnergyMonitor.h"
#include "energy_maintenance/MaintenanceManager.h"
#include "persistence/DatabaseManager.h"

int main() {
    using namespace elevator;
    using namespace elevator::car_controller;
    using namespace elevator::dispatcher;
    using namespace elevator::energy_maintenance;
    using namespace elevator::persistence;

    std::cout << config::kProjectName << " - Phase 8 SQLite3 Persistence & Recovery Demo\n\n";

    const std::string dbFile = "data/elevator_system.db";
    std::error_code ec;
    std::filesystem::remove(dbFile, ec);
    std::filesystem::remove(dbFile + "-wal", ec);
    std::filesystem::remove(dbFile + "-shm", ec);

    // Session 1: Run simulated operations and persist across all 7 SQLite tables
    {
        DatabaseManager db(dbFile);
        if (!db.openAndInitialize()) {
            std::cerr << "Failed to initialize SQLite database at " << dbFile << "\n";
            return 1;
        }

        db.logSystemEvent(ModuleId::SUPERVISOR, "SYSTEM_START", "INFO",
                          "Initialized SQLite3 persistence layer");

        CarController controller(15, 8);
        if (!controller.start()) {
            std::cerr << "Failed to start CarController.\n";
            return 1;
        }

        Dispatcher dispatcher(SchedulingAlgorithm::PRIORITY, 500);
        EnergyMonitor energyMonitor;
        MaintenanceManager maintenance;

        // Log a warning fault on Car C
        const uint64_t faultId = maintenance.reportFault(
            'C', FaultType::MAINTENANCE_WARNING, "Scheduled brake pad inspection", "Tech-Ahmad");
        for (const auto& rec : maintenance.getHistory()) {
            if (rec.maintenanceId == faultId) {
                db.upsertMaintenanceRecord(rec);
            }
        }
        db.logSystemEvent(ModuleId::ENERGY_MAINTENANCE, "FAULT_LOGGED", "WARNING",
                          "Logged maintenance warning #" + std::to_string(faultId));

        auto prevSnaps = controller.getAllSnapshots();
        dispatcher.updateAllTelemetry(prevSnaps);

        // Submit 2 hall calls (1 will complete, 1 will remain pending to test restart recovery)
        uint64_t req1 = 0, req2 = 0;
        dispatcher.submitHallRequest(6, Direction::UP, 4, &req1);
        dispatcher.submitHallRequest(9, Direction::DOWN, 2, &req2);

        for (const auto& h : dispatcher.getRequestHistory()) {
            db.upsertHallRequest(h);
        }

        // Dispatch only the highest-priority request (req1)
        const auto firstAssigned = dispatcher.dispatchNext();
        if (firstAssigned.has_value()) {
            db.upsertHallRequest(*firstAssigned);
            controller.assignHallRequest(firstAssigned->assignedElevator,
                                         firstAssigned->requestId,
                                         firstAssigned->floor,
                                         firstAssigned->direction);

            CabinRequest cab{};
            cab.requestId = 101;
            cab.elevatorId = firstAssigned->assignedElevator;
            cab.destinationFloor = 8;
            cab.requestTimestampMs = 1000;
            cab.completed = false;
            db.upsertCabinRequest(cab);
            controller.submitCabinRequest(cab.elevatorId, cab.destinationFloor);
        }

        for (int step = 0; step < 30; ++step) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            const auto currSnaps = controller.getAllSnapshots();
            for (std::size_t i = 0; i < config::kElevatorCount; ++i) {
                energyMonitor.syncFromSnapshot(prevSnaps[i], currSnaps[i], 25);
            }
            prevSnaps = currSnaps;

            if (controller.allElevatorsIdle()) {
                break;
            }
        }

        const auto finalSnaps = controller.getAllSnapshots();
        db.logAllElevatorTelemetry(finalSnaps);
        db.logAllEnergyMetrics(energyMonitor.getAllMetrics());

        if (firstAssigned.has_value()) {
            dispatcher.markRequestCompleted(firstAssigned->requestId);
            for (const auto& h : dispatcher.getRequestHistory()) {
                db.upsertHallRequest(h);
            }
            CabinRequest cabDone{};
            cabDone.requestId = 101;
            cabDone.elevatorId = firstAssigned->assignedElevator;
            cabDone.destinationFloor = 8;
            cabDone.requestTimestampMs = 1000;
            cabDone.completed = true;
            db.upsertCabinRequest(cabDone);
        }

        uint64_t totalDist = 0;
        for (const auto& s : finalSnaps) {
            totalDist += s.totalDistanceTravelled;
        }
        db.logAlgorithmMetrics(dispatcher.getStatistics(), totalDist);

        const auto counts = db.getTableRowCounts();
        std::cout << "=== Session 1 SQLite3 Table Row Counts (" << dbFile << ") ===\n"
                  << "  elevator_telemetry : " << counts.elevatorTelemetry << "\n"
                  << "  hall_requests      : " << counts.hallRequests << "\n"
                  << "  cabin_requests     : " << counts.cabinRequests << "\n"
                  << "  energy_logs        : " << counts.energyLogs << "\n"
                  << "  maintenance_logs   : " << counts.maintenanceLogs << "\n"
                  << "  algorithm_metrics  : " << counts.algorithmMetrics << "\n"
                  << "  system_events      : " << counts.systemEvents << "\n\n";

        controller.stop();
        db.close();
    }

    // Session 2: Simulate system restart and recover persisted state from SQLite3
    {
        DatabaseManager restartedDb(dbFile);
        if (!restartedDb.openAndInitialize()) {
            std::cerr << "Failed to reopen SQLite database on restart.\n";
            return 1;
        }

        const RecoveryState recovered = restartedDb.recoverSystemState();
        restartedDb.logSystemEvent(ModuleId::SUPERVISOR, "STARTUP_RECOVERY", "INFO",
                                   "Recovered " + std::to_string(recovered.recoveredElevatorCount) +
                                   " elevator states and " +
                                   std::to_string(recovered.unfinishedHallRequests.size()) +
                                   " pending hall requests");

        std::cout << "=== Session 2 Startup Recovery Report ===\n"
                  << "  Recovered Elevator Snapshots: " << recovered.recoveredElevatorCount << "/3\n";
        for (const auto& snap : recovered.elevatorSnapshots) {
            std::cout << "    Elevator " << snap.elevatorId
                      << " -> Restored Floor: " << snap.currentFloor
                      << " | Distance: " << snap.totalDistanceTravelled
                      << " | Trips: " << snap.completedTrips << "\n";
        }
        std::cout << "  Recovered Unfinished Hall Requests: "
                  << recovered.unfinishedHallRequests.size() << "\n"
                  << "  Recovered Unresolved Faults       : "
                  << recovered.unresolvedFaultCount << "\n";

        restartedDb.close();
    }

    return 0;
}
