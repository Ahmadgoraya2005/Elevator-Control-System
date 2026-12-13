#include <chrono>
#include <iomanip>
#include <iostream>
#include <thread>
#include <vector>

#include "car_controller/CarController.h"
#include "common/Config.h"
#include "common/Types.h"
#include "dispatcher/Dispatcher.h"

int main() {
    using namespace elevator;
    using namespace elevator::car_controller;
    using namespace elevator::dispatcher;

    std::cout << config::kProjectName << " - Phase 4 Dispatcher & Car Controller Demo\n\n";

    // 1. Compare FCFS vs Priority Scheduling (with aging) on simultaneous hall calls
    const std::vector<DispatchBenchmarkInput> workload = {
        {2, Direction::UP,   1, 100},   // Low priority early call (tests aging)
        {8, Direction::DOWN, 5, 200},   // High priority call
        {5, Direction::UP,   3, 250},   // Medium priority call
        {9, Direction::DOWN, 4, 300},   // High priority call
        {3, Direction::UP,   1, 350}    // Low priority call
    };

    const auto fcfsStats =
        Dispatcher::evaluateAlgorithmWorkload(SchedulingAlgorithm::FCFS, 500, workload, 300);
    const auto prioStats =
        Dispatcher::evaluateAlgorithmWorkload(SchedulingAlgorithm::PRIORITY, 500, workload, 300);

    std::cout << "=== FCFS vs Priority Scheduling (with Aging) Comparison ===\n"
              << "  FCFS     -> Avg Wait: " << std::fixed << std::setprecision(1)
              << fcfsStats.averageWaitingTimeMs << " ms | Max Wait: "
              << fcfsStats.maxWaitingTimeMs << " ms | Completed: "
              << fcfsStats.completedCount << "\n"
              << "  PRIORITY -> Avg Wait: " << std::fixed << std::setprecision(1)
              << prioStats.averageWaitingTimeMs << " ms | Max Wait: "
              << prioStats.maxWaitingTimeMs << " ms | Completed: "
              << prioStats.completedCount << "\n\n";

    // 2. Live integrated dispatch + multithreaded CarController execution
    CarController controller(20, 12);
    if (!controller.start()) {
        std::cerr << "Failed to start CarController.\n";
        return 1;
    }

    Dispatcher dispatcher(SchedulingAlgorithm::PRIORITY, 500);
    dispatcher.setMaintenanceRestriction('C', true);  // Simulate Car C under maintenance
    dispatcher.updateAllTelemetry(controller.getAllSnapshots());

    dispatcher.submitHallRequest(4, Direction::UP, 2);
    dispatcher.submitHallRequest(9, Direction::DOWN, 5);
    dispatcher.submitHallRequest(2, Direction::UP, 1);

    const auto assigned = dispatcher.dispatchAllAvailable();
    std::cout << "Dispatched " << assigned.size() << " hall calls (Car C restricted for maintenance):\n";
    for (const auto& req : assigned) {
        std::cout << "  Request #" << req.requestId << " (Floor " << req.floor
                  << " " << toString(req.direction) << ", Prio=" << req.priority
                  << ") -> Assigned to Elevator " << req.assignedElevator << "\n";
        controller.assignHallRequest(req.assignedElevator, req.requestId, req.floor, req.direction);
    }

    for (int step = 0; step < 30; ++step) {
        std::this_thread::sleep_for(std::chrono::milliseconds(35));
        const auto snaps = controller.getAllSnapshots();
        dispatcher.updateAllTelemetry(snaps);

        if (controller.allElevatorsIdle()) {
            for (const auto& req : assigned) {
                dispatcher.markRequestCompleted(req.requestId);
            }
            break;
        }
    }

    const auto finalStats = dispatcher.getStatistics();
    std::cout << "\nCompleted all " << finalStats.completedCount
              << " dispatched hall calls cleanly.\n";

    controller.stop();
    return 0;
}
