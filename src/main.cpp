#include <atomic>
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
#include "processes/Supervisor.h"
#include "signals/SignalHandler.h"
#include "synchronization/SyncPrimitives.h"
#include "threads/ManagedPthread.h"

int main() {
    using namespace elevator;
    using namespace elevator::car_controller;
    using namespace elevator::dispatcher;
    using namespace elevator::energy_maintenance;
    using namespace elevator::processes;
    using namespace elevator::sync;
    using namespace elevator::threads;

    signals::SignalHandler::installHandlers();

    std::cout << config::kProjectName << " - Phase 7 Concurrency & Synchronization Demo\n\n";

    // 1. Verify custom POSIX thread stack attributes across all 3 module profiles
    ManagedPthread carStackProbe("CarControllerProbe", 2048U * 1024U);
    ManagedPthread dispStackProbe("DispatcherProbe", 1024U * 1024U);
    ManagedPthread energyStackProbe("EnergyMaintenanceProbe", 1024U * 1024U);

    carStackProbe.start([]() {});
    dispStackProbe.start([]() {});
    energyStackProbe.start([]() {});
    carStackProbe.join();
    dispStackProbe.join();
    energyStackProbe.join();

    std::cout << "=== Custom POSIX Thread Stack Verification ===\n"
              << "  CarController Thread      -> Configured: "
              << (carStackProbe.configuredStackSizeBytes() / 1024) << " KB | Verified OS Stack: "
              << (carStackProbe.observedActualStackSizeBytes() / 1024) << " KB\n"
              << "  Dispatcher Thread         -> Configured: "
              << (dispStackProbe.configuredStackSizeBytes() / 1024) << " KB | Verified OS Stack: "
              << (dispStackProbe.observedActualStackSizeBytes() / 1024) << " KB\n"
              << "  EnergyMaintenance Thread  -> Configured: "
              << (energyStackProbe.configuredStackSizeBytes() / 1024) << " KB | Verified OS Stack: "
              << (energyStackProbe.observedActualStackSizeBytes() / 1024) << " KB\n\n";

    // 2. High-contention multi-thread burst across CarController + Dispatcher + Energy/Maintenance
    CarController controller(8, 4);
    if (!controller.start()) {
        std::cerr << "Failed to start CarController.\n";
        return 1;
    }

    Dispatcher dispatcher(SchedulingAlgorithm::PRIORITY, 250);
    EnergyMonitor energyMonitor;
    MaintenanceManager maintenance;

    ThreadBarrier startBarrier(6);
    std::atomic<bool> done{false};
    std::atomic<int> submittedHallCalls{0};
    std::atomic<int> dispatchedHallCalls{0};

    std::vector<ManagedPthread*> workers;
    // 2 concurrent hall-call producers
    for (int p = 0; p < 2; ++p) {
        auto* t = new ManagedPthread("HallProducer-" + std::to_string(p), 512U * 1024U);
        t->start([&, p]() {
            startBarrier.arriveAndWait();
            for (int k = 0; k < 15; ++k) {
                const int floor = 2 + ((k + p * 3) % 8);
                const Direction dir = (floor % 2 == 0) ? Direction::UP : Direction::DOWN;
                if (dispatcher.submitHallRequest(floor, dir, 1 + (k % 5)) == ErrorCode::OK) {
                    submittedHallCalls.fetch_add(1);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
        });
        workers.push_back(t);
    }

    // 1 dispatcher thread
    auto* dispThread = new ManagedPthread("DispatcherWorker", 1024U * 1024U);
    dispThread->start([&]() {
        startBarrier.arriveAndWait();
        while (!done.load()) {
            const auto snaps = controller.getAllSnapshots();
            dispatcher.updateAllTelemetry(snaps);
            const auto batch = dispatcher.dispatchAllAvailable();
            for (const auto& req : batch) {
                controller.assignHallRequest(
                    req.assignedElevator, req.requestId, req.floor, req.direction);
                dispatchedHallCalls.fetch_add(1);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    workers.push_back(dispThread);

    // 2 cabin & passenger contention threads
    for (int c = 0; c < 2; ++c) {
        auto* t = new ManagedPthread("CabinWorker-" + std::to_string(c), 512U * 1024U);
        t->start([&, c]() {
            startBarrier.arriveAndWait();
            const std::array<char, 3> cars = {'A', 'B', 'C'};
            for (int k = 0; k < 12; ++k) {
                const char car = cars[(k + c) % 3];
                controller.boardPassengers(car, 2);
                controller.submitCabinRequest(car, 1 + ((k * 3 + c) % 10));
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                controller.alightPassengers(car, 2);
            }
        });
        workers.push_back(t);
    }

    // 1 energy & fault monitor thread
    auto* energyThread = new ManagedPthread("EnergyWorker", 1024U * 1024U);
    energyThread->start([&]() {
        startBarrier.arriveAndWait();
        auto prev = controller.getAllSnapshots();
        while (!done.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            const auto curr = controller.getAllSnapshots();
            for (std::size_t i = 0; i < config::kElevatorCount; ++i) {
                energyMonitor.syncFromSnapshot(prev[i], curr[i], 10);
            }
            prev = curr;
        }
    });
    workers.push_back(energyThread);

    // Join producers & cabin workers first, then drain remaining requests
    workers[0]->join();
    workers[1]->join();
    workers[3]->join();
    workers[4]->join();
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    done.store(true);
    workers[2]->join();
    workers[5]->join();
    for (auto* w : workers) {
        delete w;
    }

    controller.stop();

    std::cout << "=== High-Contention Multithreaded Burst Summary ===\n"
              << "  Hall Calls Submitted : " << submittedHallCalls.load() << "\n"
              << "  Hall Calls Dispatched: " << dispatchedHallCalls.load() << "\n"
              << "  Est. Energy Accounted: " << std::fixed << std::setprecision(4)
              << energyMonitor.totalBuildingEstimatedEnergyKwh() << " kWh\n"
              << "  All CarController & Module POSIX threads joined with 0 deadlocks.\n\n";

    // 3. Multi-process Supervisor verification with custom-stack worker threads in child processes
    Supervisor supervisor;
    if (supervisor.startAllModules()) {
        supervisor.submitHallCallViaFifo(6, Direction::UP, 4);
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        supervisor.stopAllModules();
        std::cout << "Multi-process Supervisor + custom-stack module workers shut down cleanly.\n";
    }

    return 0;
}
