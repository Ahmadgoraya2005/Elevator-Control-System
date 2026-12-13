#include <chrono>
#include <csignal>
#include <iostream>
#include <thread>

#include "common/Config.h"
#include "common/IPCProtocol.h"
#include "common/Types.h"
#include "processes/Supervisor.h"
#include "signals/SignalHandler.h"

int main() {
    using namespace elevator;
    using namespace elevator::ipc;
    using namespace elevator::processes;
    using elevator::signals::SignalHandler;

    SignalHandler::installHandlers();

    std::cout << config::kProjectName << " - Phase 6 Multi-Process & IPC Demo\n\n";

    Supervisor supervisor;
    std::cout << "Supervisor PID: " << supervisor.supervisorPid() << "\n";

    if (!supervisor.startAllModules()) {
        std::cerr << "Failed to spawn and synchronize module processes.\n";
        return 1;
    }

    for (const auto& info : supervisor.getModuleStatuses()) {
        std::cout << "  Spawned " << info.name << " | PID: " << info.pid
                  << " | Ready: " << (info.ready ? "YES" : "NO") << "\n";
    }

    // 1. Trigger SIGUSR2 on Energy & Maintenance process (simulates fault alert on Elevator B)
    supervisor.sendSignalToModule(ModuleId::ENERGY_MAINTENANCE, SIGUSR2);
    std::this_thread::sleep_for(std::chrono::milliseconds(60));

    // 2. Submit passenger hall requests over Named FIFO into Dispatcher -> CarController -> Energy
    supervisor.submitHallCallViaFifo(5, Direction::UP, 3);
    supervisor.submitHallCallViaFifo(8, Direction::DOWN, 4);

    std::this_thread::sleep_for(std::chrono::milliseconds(350));

    // 3. Trigger SIGUSR1 on CarController process (emergency recall signal demonstration)
    supervisor.sendSignalToModule(ModuleId::CAR_CONTROLLER, SIGUSR1);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    std::cout << "\nActive child processes before shutdown: "
              << supervisor.checkChildHealth() << "/3\n";

    supervisor.stopAllModules();

    std::cout << "Active child processes after waitpid() shutdown: "
              << supervisor.checkChildHealth() << "/3 (0 zombies)\n";

    return 0;
}
