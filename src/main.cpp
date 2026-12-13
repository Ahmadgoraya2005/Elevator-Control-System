#include <chrono>
#include <iomanip>
#include <iostream>
#include <thread>
#include <vector>

#include "car_controller/CarController.h"
#include "car_controller/StopScheduler.h"
#include "common/Config.h"
#include "common/Types.h"

int main() {
    using namespace elevator;
    using namespace elevator::car_controller;

    std::cout << config::kProjectName << " - Phase 3 Car Controller Demo\n\n";

    // 1. Compare SCAN vs LOOK on an identical stop sequence
    const std::vector<int> sampleStops = {7, 3, 9, 2};
    const auto scanResult =
        StopScheduler::evaluateWorkload(SchedulingAlgorithm::SCAN, 5, Direction::UP, sampleStops);
    const auto lookResult =
        StopScheduler::evaluateWorkload(SchedulingAlgorithm::LOOK, 5, Direction::UP, sampleStops);

    std::cout << "=== SCAN vs LOOK Comparison (Start: Floor 5, Dir: UP, Stops: {7, 3, 9, 2}) ===\n"
              << "  SCAN -> Distance: " << scanResult.totalTravelDistance
              << " floors | Move Time: " << scanResult.totalMovementTimeMs
              << " ms | Avg Wait: " << std::fixed << std::setprecision(1)
              << scanResult.averageWaitingTimeMs << " ms\n"
              << "  LOOK -> Distance: " << lookResult.totalTravelDistance
              << " floors | Move Time: " << lookResult.totalMovementTimeMs
              << " ms | Avg Wait: " << std::fixed << std::setprecision(1)
              << lookResult.averageWaitingTimeMs << " ms\n\n";

    // 2. Run Multithreaded CarController with Elevators A, B, and C
    CarController controller(25, 15);
    if (!controller.start()) {
        std::cerr << "Failed to start CarController worker threads.\n";
        return 1;
    }

    std::cout << "CarController POSIX Threads Started (Configured Stack Size: "
              << (controller.configuredMovementStackSize() / 1024) << " KB)\n\n";

    controller.setSchedulingAlgorithm(SchedulingAlgorithm::LOOK);
    controller.boardPassengers('A', 2);
    controller.submitCabinRequest('A', 4);
    controller.submitCabinRequest('A', 8);

    controller.boardPassengers('B', 1);
    controller.submitCabinRequest('B', 6);
    controller.submitCabinRequest('B', 2);

    controller.boardPassengers('C', 3);
    controller.submitCabinRequest('C', 10);
    controller.submitCabinRequest('C', 5);

    for (int step = 0; step < 30; ++step) {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        const auto snaps = controller.getAllSnapshots();
        std::cout << "[Snapshot " << std::setw(2) << step << "] ";
        for (const auto& s : snaps) {
            std::cout << s.elevatorId << ":F" << s.currentFloor
                      << "(" << toString(s.state) << ",Trips=" << s.completedTrips << ")  ";
        }
        std::cout << "\n";

        if (controller.allElevatorsIdle()) {
            std::cout << "\nAll three elevators completed their concurrent cabin requests.\n";
            break;
        }
    }

    controller.stop();
    return 0;
}
