#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <unistd.h>

#include "car_controller/CarController.h"
#include "common/Config.h"
#include "common/IPCProtocol.h"
#include "common/Types.h"
#include "dispatcher/Dispatcher.h"
#include "energy_maintenance/EnergyMonitor.h"
#include "energy_maintenance/MaintenanceManager.h"
#include "ipc/NamedFifo.h"
#include "ipc/PipeChannel.h"
#include "signals/SignalHandler.h"
#include "synchronization/SyncPrimitives.h"
#include "threads/ManagedPthread.h"

namespace {

using namespace elevator;
using namespace elevator::ipc;
using elevator::signals::SignalHandler;
using elevator::sync::PosixLockGuard;
using elevator::sync::PosixMutex;
using elevator::sync::PosixSemaphore;
using elevator::threads::ManagedPthread;

struct WorkerArgs {
    std::string role;
    int pipeReadFd = -1;
    int pipeWriteFd = -1;
    std::string ipcDir;
};

bool parseArgs(int argc, char* argv[], WorkerArgs& out) {
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string flag = argv[i];
        const std::string val = argv[i + 1];
        if (flag == "--module") {
            out.role = val;
        } else if (flag == "--pipe-read") {
            out.pipeReadFd = std::atoi(val.c_str());
        } else if (flag == "--pipe-write") {
            out.pipeWriteFd = std::atoi(val.c_str());
        } else if (flag == "--ipc-dir") {
            out.ipcDir = val;
        }
    }
    return !out.role.empty() && out.pipeReadFd >= 0 && out.pipeWriteFd >= 0 && !out.ipcDir.empty();
}

int runCarControllerProcess(PipeChannel& pipeChan, const std::string& ipcDir) {
    NamedFifo dispToCar(ipcDir + "/disp_to_car.fifo");
    NamedFifo energyToCar(ipcDir + "/energy_to_car.fifo");
    NamedFifo carToDisp(ipcDir + "/car_to_disp.fifo");
    NamedFifo carToEnergy(ipcDir + "/car_to_energy.fifo");

    if (!dispToCar.openForRead() || !energyToCar.openForRead() ||
        !carToDisp.openForWrite(3000) || !carToEnergy.openForWrite(3000)) {
        return 2;
    }

    car_controller::CarController controller(20, 12);
    if (!controller.start()) {
        return 3;
    }

    auto ready = makeEnvelope(MessageType::PROCESS_READY,
                              ModuleId::CAR_CONTROLLER,
                              ModuleId::SUPERVISOR);
    ready.payload.processReady.pid = ::getpid();
    ready.payload.processReady.ppid = ::getppid();
    ready.payload.processReady.module = ModuleId::CAR_CONTROLLER;
    if (!pipeChan.send(ready)) {
        controller.stop();
        return 4;
    }

    auto prevSnaps = controller.getAllSnapshots();
    uint64_t seq = 1;

    while (!SignalHandler::isShutdownRequested()) {
        if (SignalHandler::consumeUsr1()) {
            controller.triggerEmergencyRecallAll();
        }

        IPCEnvelope cmd{};
        const auto pipeStatus = pipeChan.receive(cmd, 5);
        if (pipeStatus == ChannelPollStatus::CLOSED_OR_EOF) {
            break;
        }
        if (pipeStatus == ChannelPollStatus::MESSAGE_READY) {
            if (cmd.header.type == MessageType::SHUTDOWN_COMMAND) {
                break;
            }
            if (cmd.header.type == MessageType::EMERGENCY_RECALL) {
                if (cmd.payload.emergencyRecall.activate != 0) {
                    controller.triggerEmergencyRecallAll();
                } else {
                    controller.clearEmergencyRecallAll();
                }
            } else if (cmd.header.type == MessageType::HEARTBEAT) {
                const auto snaps = controller.getAllSnapshots();
                uint64_t totalTrips = 0;
                uint64_t totalDist = 0;
                for (const auto& s : snaps) {
                    totalTrips += s.completedTrips;
                    totalDist += s.totalDistanceTravelled;
                }
                auto report = makeEnvelope(MessageType::STATUS_REPORT,
                                           ModuleId::CAR_CONTROLLER,
                                           ModuleId::SUPERVISOR,
                                           seq++);
                report.payload.statusReport.pid = ::getpid();
                report.payload.statusReport.metricA = totalTrips;
                report.payload.statusReport.metricB = totalDist;
                report.payload.statusReport.healthy = 1;
                pipeChan.send(report);
            }
        }

        IPCEnvelope assignMsg{};
        while (dispToCar.receive(assignMsg, 0) == ChannelPollStatus::MESSAGE_READY) {
            if (assignMsg.header.type == MessageType::HALL_REQUEST_ASSIGN) {
                controller.assignHallRequest(assignMsg.payload.hallAssign.elevatorId,
                                             assignMsg.payload.hallAssign.requestId,
                                             assignMsg.payload.hallAssign.pickupFloor,
                                             assignMsg.payload.hallAssign.requestedDirection);
            } else if (assignMsg.header.type == MessageType::EMERGENCY_RECALL) {
                controller.triggerEmergencyRecallAll();
            }
        }

        IPCEnvelope faultMsg{};
        while (energyToCar.receive(faultMsg, 0) == ChannelPollStatus::MESSAGE_READY) {
            if (faultMsg.header.type == MessageType::FAULT_ALERT) {
                controller.setElevatorOutOfService(
                    faultMsg.payload.faultAlert.elevatorId,
                    faultMsg.payload.faultAlert.restrictAssignments != 0);
            }
        }

        const auto currSnaps = controller.getAllSnapshots();
        for (std::size_t i = 0; i < config::kElevatorCount; ++i) {
            auto telem = makeEnvelope(MessageType::ELEVATOR_TELEMETRY,
                                      ModuleId::CAR_CONTROLLER,
                                      ModuleId::DISPATCHER,
                                      seq++);
            telem.payload.telemetry.elevatorId = currSnaps[i].elevatorId;
            telem.payload.telemetry.currentFloor = currSnaps[i].currentFloor;
            telem.payload.telemetry.currentDirection = currSnaps[i].currentDirection;
            telem.payload.telemetry.state = currSnaps[i].state;
            telem.payload.telemetry.doorStatus = currSnaps[i].doorStatus;
            telem.payload.telemetry.occupancy = currSnaps[i].occupancy;
            telem.payload.telemetry.maxCapacity = currSnaps[i].maxCapacity;
            telem.payload.telemetry.available = currSnaps[i].available ? 1 : 0;
            telem.payload.telemetry.totalDistanceTravelled = currSnaps[i].totalDistanceTravelled;
            telem.payload.telemetry.completedTrips = currSnaps[i].completedTrips;
            carToDisp.send(telem);

            const uint32_t deltaFloors =
                (currSnaps[i].totalDistanceTravelled >= prevSnaps[i].totalDistanceTravelled)
                    ? static_cast<uint32_t>(
                          currSnaps[i].totalDistanceTravelled - prevSnaps[i].totalDistanceTravelled)
                    : 0;
            if (deltaFloors > 0 || currSnaps[i].state != prevSnaps[i].state) {
                auto energyEvt = makeEnvelope(MessageType::ENERGY_EVENT,
                                              ModuleId::CAR_CONTROLLER,
                                              ModuleId::ENERGY_MAINTENANCE,
                                              seq++);
                energyEvt.payload.energyEvent.elevatorId = currSnaps[i].elevatorId;
                energyEvt.payload.energyEvent.activityState = currSnaps[i].state;
                energyEvt.payload.energyEvent.durationMs = 20;
                energyEvt.payload.energyEvent.floorsMoved = deltaFloors;
                carToEnergy.send(energyEvt);
            }
        }
        prevSnaps = currSnaps;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }

    controller.stop();
    return 0;
}

int runDispatcherProcess(PipeChannel& pipeChan, const std::string& ipcDir) {
    NamedFifo carToDisp(ipcDir + "/car_to_disp.fifo");
    NamedFifo energyToDisp(ipcDir + "/energy_to_disp.fifo");
    NamedFifo extToDisp(ipcDir + "/ext_to_disp.fifo");
    NamedFifo dispToCar(ipcDir + "/disp_to_car.fifo");

    if (!carToDisp.openForRead() || !energyToDisp.openForRead() ||
        !extToDisp.openForRead() || !dispToCar.openForWrite(3000)) {
        return 2;
    }

    dispatcher::Dispatcher dispatcher(SchedulingAlgorithm::PRIORITY, 500);
    PosixMutex fifoOutMutex;
    PosixSemaphore wakeSchedulerSem(0);
    std::atomic<bool> workerStop{false};
    std::atomic<uint64_t> seq{1};

    // Custom 1024 KB stack POSIX thread dedicated to priority scheduling & dispatch
    ManagedPthread schedulerThread("DispatcherSchedulerThread", 1024U * 1024U);
    if (!schedulerThread.start([&]() {
            while (!workerStop.load() && !SignalHandler::isShutdownRequested()) {
                wakeSchedulerSem.timedWait(15);
                if (workerStop.load() || SignalHandler::isShutdownRequested()) {
                    break;
                }
                const auto batch = dispatcher.dispatchAllAvailable();
                for (const auto& req : batch) {
                    auto assign = makeEnvelope(MessageType::HALL_REQUEST_ASSIGN,
                                               ModuleId::DISPATCHER,
                                               ModuleId::CAR_CONTROLLER,
                                               seq.fetch_add(1));
                    assign.payload.hallAssign.requestId = req.requestId;
                    assign.payload.hallAssign.elevatorId = req.assignedElevator;
                    assign.payload.hallAssign.pickupFloor = req.floor;
                    assign.payload.hallAssign.requestedDirection = req.direction;
                    assign.payload.hallAssign.priority = req.priority;
                    PosixLockGuard lock(fifoOutMutex);
                    dispToCar.send(assign);
                }
            }
        })) {
        return 3;
    }

    auto ready = makeEnvelope(MessageType::PROCESS_READY,
                              ModuleId::DISPATCHER,
                              ModuleId::SUPERVISOR);
    ready.payload.processReady.pid = ::getpid();
    ready.payload.processReady.ppid = ::getppid();
    ready.payload.processReady.module = ModuleId::DISPATCHER;
    if (!pipeChan.send(ready)) {
        workerStop.store(true);
        wakeSchedulerSem.post();
        schedulerThread.join();
        return 4;
    }

    while (!SignalHandler::isShutdownRequested()) {
        if (SignalHandler::consumeAlrm()) {
            wakeSchedulerSem.post();
        }

        IPCEnvelope cmd{};
        const auto pipeStatus = pipeChan.receive(cmd, 5);
        if (pipeStatus == ChannelPollStatus::CLOSED_OR_EOF) {
            break;
        }
        if (pipeStatus == ChannelPollStatus::MESSAGE_READY) {
            if (cmd.header.type == MessageType::SHUTDOWN_COMMAND) {
                break;
            }
            if (cmd.header.type == MessageType::EMERGENCY_RECALL) {
                const bool active = (cmd.payload.emergencyRecall.activate != 0);
                dispatcher.setEmergencyRecallActive(active);
                auto fwd = makeEnvelope(MessageType::EMERGENCY_RECALL,
                                        ModuleId::DISPATCHER,
                                        ModuleId::CAR_CONTROLLER,
                                        seq.fetch_add(1));
                fwd.payload.emergencyRecall = cmd.payload.emergencyRecall;
                PosixLockGuard lock(fifoOutMutex);
                dispToCar.send(fwd);
            } else if (cmd.header.type == MessageType::HEARTBEAT) {
                const auto stats = dispatcher.getStatistics();
                auto report = makeEnvelope(MessageType::STATUS_REPORT,
                                           ModuleId::DISPATCHER,
                                           ModuleId::SUPERVISOR,
                                           seq.fetch_add(1));
                report.payload.statusReport.pid = ::getpid();
                report.payload.statusReport.metricA = stats.totalReceived;
                report.payload.statusReport.metricB = schedulerThread.observedActualStackSizeBytes();
                report.payload.statusReport.healthy = 1;
                pipeChan.send(report);
            }
        }

        IPCEnvelope telemMsg{};
        while (carToDisp.receive(telemMsg, 0) == ChannelPollStatus::MESSAGE_READY) {
            if (telemMsg.header.type == MessageType::ELEVATOR_TELEMETRY) {
                ElevatorSnapshot snap{};
                snap.elevatorId = telemMsg.payload.telemetry.elevatorId;
                snap.currentFloor = telemMsg.payload.telemetry.currentFloor;
                snap.currentDirection = telemMsg.payload.telemetry.currentDirection;
                snap.state = telemMsg.payload.telemetry.state;
                snap.doorStatus = telemMsg.payload.telemetry.doorStatus;
                snap.occupancy = telemMsg.payload.telemetry.occupancy;
                snap.maxCapacity = telemMsg.payload.telemetry.maxCapacity;
                snap.available = telemMsg.payload.telemetry.available != 0;
                snap.totalDistanceTravelled = telemMsg.payload.telemetry.totalDistanceTravelled;
                snap.completedTrips = telemMsg.payload.telemetry.completedTrips;
                dispatcher.updateElevatorTelemetry(snap);
            }
        }

        IPCEnvelope faultMsg{};
        while (energyToDisp.receive(faultMsg, 0) == ChannelPollStatus::MESSAGE_READY) {
            if (faultMsg.header.type == MessageType::FAULT_ALERT) {
                dispatcher.setMaintenanceRestriction(
                    faultMsg.payload.faultAlert.elevatorId,
                    faultMsg.payload.faultAlert.restrictAssignments != 0);
            }
        }

        IPCEnvelope hallMsg{};
        bool receivedCalls = false;
        while (extToDisp.receive(hallMsg, 0) == ChannelPollStatus::MESSAGE_READY) {
            if (hallMsg.header.type == MessageType::HALL_REQUEST_SUBMIT) {
                dispatcher.submitHallRequest(hallMsg.payload.hallSubmit.floor,
                                             hallMsg.payload.hallSubmit.direction,
                                             hallMsg.payload.hallSubmit.priority);
                receivedCalls = true;
            }
        }
        if (receivedCalls) {
            wakeSchedulerSem.post();
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }

    workerStop.store(true);
    wakeSchedulerSem.post();
    schedulerThread.join();
    return 0;
}

int runEnergyMaintenanceProcess(PipeChannel& pipeChan, const std::string& ipcDir) {
    NamedFifo carToEnergy(ipcDir + "/car_to_energy.fifo");
    NamedFifo energyToDisp(ipcDir + "/energy_to_disp.fifo");
    NamedFifo energyToCar(ipcDir + "/energy_to_car.fifo");

    if (!carToEnergy.openForRead() ||
        !energyToDisp.openForWrite(3000) ||
        !energyToCar.openForWrite(3000)) {
        return 2;
    }

    energy_maintenance::EnergyMonitor energyMonitor;
    energy_maintenance::MaintenanceManager maintenance;
    std::atomic<bool> workerStop{false};
    std::atomic<uint64_t> auditCycles{0};

    // Custom 1024 KB stack POSIX thread dedicated to periodic energy & fault audit
    ManagedPthread auditThread("EnergyAuditThread", 1024U * 1024U);
    if (!auditThread.start([&]() {
            while (!workerStop.load() && !SignalHandler::isShutdownRequested()) {
                (void)energyMonitor.totalBuildingEstimatedEnergyKwh();
                (void)maintenance.getActiveFaults();
                auditCycles.fetch_add(1);
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
        })) {
        return 3;
    }

    auto ready = makeEnvelope(MessageType::PROCESS_READY,
                              ModuleId::ENERGY_MAINTENANCE,
                              ModuleId::SUPERVISOR);
    ready.payload.processReady.pid = ::getpid();
    ready.payload.processReady.ppid = ::getppid();
    ready.payload.processReady.module = ModuleId::ENERGY_MAINTENANCE;
    if (!pipeChan.send(ready)) {
        workerStop.store(true);
        auditThread.join();
        return 4;
    }

    uint64_t seq = 1;
    while (!SignalHandler::isShutdownRequested()) {
        if (SignalHandler::consumeUsr2()) {
            maintenance.reportFault('B', FaultType::MOTOR_MALFUNCTION, "SIGUSR2 simulated fault");
            auto alert = makeEnvelope(MessageType::FAULT_ALERT,
                                      ModuleId::ENERGY_MAINTENANCE,
                                      ModuleId::DISPATCHER,
                                      seq++);
            alert.payload.faultAlert.elevatorId = 'B';
            alert.payload.faultAlert.faultType = FaultType::MOTOR_MALFUNCTION;
            alert.payload.faultAlert.restrictAssignments = 1;
            alert.payload.faultAlert.severity = 3;
            energyToDisp.send(alert);
            energyToCar.send(alert);
        }

        IPCEnvelope cmd{};
        const auto pipeStatus = pipeChan.receive(cmd, 5);
        if (pipeStatus == ChannelPollStatus::CLOSED_OR_EOF) {
            break;
        }
        if (pipeStatus == ChannelPollStatus::MESSAGE_READY) {
            if (cmd.header.type == MessageType::SHUTDOWN_COMMAND) {
                break;
            }
            if (cmd.header.type == MessageType::HEARTBEAT) {
                const auto totalEnergyMilliKwh =
                    static_cast<uint64_t>(energyMonitor.totalBuildingEstimatedEnergyKwh() * 1000.0);
                auto report = makeEnvelope(MessageType::STATUS_REPORT,
                                           ModuleId::ENERGY_MAINTENANCE,
                                           ModuleId::SUPERVISOR,
                                           seq++);
                report.payload.statusReport.pid = ::getpid();
                report.payload.statusReport.metricA = totalEnergyMilliKwh;
                report.payload.statusReport.metricB = auditThread.observedActualStackSizeBytes();
                report.payload.statusReport.healthy = 1;
                pipeChan.send(report);
            }
        }

        IPCEnvelope energyEvt{};
        while (carToEnergy.receive(energyEvt, 0) == ChannelPollStatus::MESSAGE_READY) {
            if (energyEvt.header.type == MessageType::ENERGY_EVENT) {
                energyMonitor.recordActivity(energyEvt.payload.energyEvent.elevatorId,
                                             energyEvt.payload.energyEvent.activityState,
                                             energyEvt.payload.energyEvent.durationMs,
                                             energyEvt.payload.energyEvent.floorsMoved,
                                             0);
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    workerStop.store(true);
    auditThread.join();
    return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (!SignalHandler::installHandlers()) {
        return 1;
    }

    WorkerArgs args{};
    if (!parseArgs(argc, argv, args)) {
        std::cerr << "Invalid arguments to elevator_module_proc\n";
        return 1;
    }

    PipeChannel supervisorPipe = PipeChannel::adoptEnds(args.pipeReadFd, args.pipeWriteFd);

    if (args.role == "car_controller") {
        return runCarControllerProcess(supervisorPipe, args.ipcDir);
    }
    if (args.role == "dispatcher") {
        return runDispatcherProcess(supervisorPipe, args.ipcDir);
    }
    if (args.role == "energy_maintenance") {
        return runEnergyMaintenanceProcess(supervisorPipe, args.ipcDir);
    }
    return 1;
}
