#include <chrono>
#include <iomanip>
#include <iostream>
#include <thread>
#include <vector>

#include "car_controller/CarController.h"
#include "common/Config.h"
#include "common/Types.h"
#include "dispatcher/Dispatcher.h"
#include "energy_maintenance/EnergyMonitor.h"
#include "energy_maintenance/MaintenanceManager.h"

int main() {
    using namespace elevator;
    using namespace elevator::car_controller;
    using namespace elevator::dispatcher;
    using namespace elevator::energy_maintenance;

    std::cout << config::kProjectName << " - Phase 5 Energy & Maintenance Demo\n\n";

    CarController controller(20, 12);
    if (!controller.start()) {
        std::cerr << "Failed to start CarController.\n";
        return 1;
    }

    Dispatcher dispatcher(SchedulingAlgorithm::PRIORITY, 500);
    EnergyMonitor energyMonitor;
    MaintenanceManager maintenance;

    // 1. Report a simulated motor fault on Elevator B and propagate restriction to Dispatcher & CarController
    const uint64_t faultId = maintenance.reportFault(
        'B', FaultType::MOTOR_MALFUNCTION, "Over-current spike detected on hoist drive", "Tech-Ahmad");
    dispatcher.setMaintenanceRestriction('B', maintenance.isElevatorRestricted('B'));
    controller.setElevatorOutOfService('B', maintenance.isElevatorRestricted('B'));

    std::cout << "[Fault #" << faultId << "] Elevator B MOTOR_MALFUNCTION -> Restricted: "
              << (maintenance.isElevatorRestricted('B') ? "YES" : "NO") << "\n";

    // 2. Dispatch hall calls (only A and C are eligible) and sample simulated energy from real movement
    auto prevSnaps = controller.getAllSnapshots();
    dispatcher.updateAllTelemetry(prevSnaps);

    dispatcher.submitHallRequest(7, Direction::DOWN, 4);
    dispatcher.submitHallRequest(4, Direction::UP, 2);

    const auto batch = dispatcher.dispatchAllAvailable();
    for (const auto& req : batch) {
        std::cout << "  Dispatched Hall Request #" << req.requestId << " (Floor " << req.floor
                  << ") -> Elevator " << req.assignedElevator << "\n";
        controller.assignHallRequest(req.assignedElevator, req.requestId, req.floor, req.direction);
    }

    for (int step = 0; step < 30; ++step) {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        const auto currSnaps = controller.getAllSnapshots();
        for (std::size_t i = 0; i < config::kElevatorCount; ++i) {
            energyMonitor.syncFromSnapshot(prevSnaps[i], currSnaps[i], 30);
        }
        prevSnaps = currSnaps;
        dispatcher.updateAllTelemetry(currSnaps);

        if (controller.allElevatorsIdle()) {
            for (const auto& req : batch) {
                dispatcher.markRequestCompleted(req.requestId);
            }
            break;
        }
    }

    std::cout << "\n=== Simulated Energy Report (Software Estimates) ===\n";
    for (const auto& m : energyMonitor.getAllMetrics()) {
        std::cout << "  Elevator " << m.elevatorId
                  << " | Est. Energy: " << std::fixed << std::setprecision(4)
                  << m.totalEstimatedEnergyKwh << " kWh"
                  << " | Floors: " << m.floorsTravelled
                  << " | Trips: " << m.completedTrips
                  << " | Energy/Floor: " << m.energyPerFloorKwh() << " kWh\n";
    }

    // 3. Demonstrate Banker's Algorithm (Safe vs Unsafe Maintenance Allocation)
    // Pool: {3 Technicians, 2 Service Bays, 3 Spare-Part Kits}
    maintenance.configureResourcePool(
        {3, 2, 3},
        {"Maint-CarA", "Maint-CarB", "Maint-CarC"},
        {{2, 1, 2}, {2, 2, 2}, {1, 1, 2}},
        {{1, 0, 1}, {1, 1, 0}, {0, 0, 1}});

    const auto safeGrant = maintenance.requestMaintenanceResources(0, {1, 0, 0});
    const auto unsafeGrant = maintenance.requestMaintenanceResources(1, {0, 1, 1});

    std::cout << "\n=== Banker's Algorithm Maintenance Resource Allocation ===\n"
              << "  Request 1 (Maint-CarA +1 Tech): "
              << (safeGrant.granted ? "GRANTED" : "DENIED")
              << " (" << safeGrant.reason << ", " << safeGrant.decisionTimeNs << " ns)\n"
              << "  Request 2 (Maint-CarB +1 Bay, +1 Kit): "
              << (unsafeGrant.granted ? "GRANTED" : "DENIED")
              << " (" << unsafeGrant.reason << ", " << unsafeGrant.decisionTimeNs << " ns)\n";

    // 4. Demonstrate Deadlock Detection on circularly blocked maintenance tasks
    const auto dlResult = maintenance.runDeadlockDetection(
        {0, 0, 0},
        {"Task-DoorRepair", "Task-MotorOverhaul", "Task-SensorCalib"},
        {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},
        {{0, 1, 0}, {0, 0, 1}, {0, 0, 0}});

    std::cout << "\n=== Deadlock Detection Result ===\n"
              << "  Deadlock Detected: " << (dlResult.deadlockDetected ? "YES" : "NO")
              << " | Blocked Tasks: " << dlResult.blockedTaskLabels.size()
              << " (" << dlResult.detectionTimeNs << " ns)\n";
    for (const auto& label : dlResult.blockedTaskLabels) {
        std::cout << "    - Blocked: " << label << "\n";
    }

    // Resolve fault and restore Elevator B
    maintenance.resolveFault(faultId);
    dispatcher.setMaintenanceRestriction('B', maintenance.isElevatorRestricted('B'));
    controller.setElevatorOutOfService('B', maintenance.isElevatorRestricted('B'));

    controller.stop();
    return 0;
}
