#include <cassert>
#include <chrono>
#include <csignal>
#include <iostream>
#include <string>
#include <thread>
#include <unistd.h>

#include "common/IPCProtocol.h"
#include "common/Types.h"
#include "ipc/NamedFifo.h"
#include "ipc/PipeChannel.h"
#include "processes/Supervisor.h"
#include "signals/SignalHandler.h"

using namespace elevator;
using namespace elevator::ipc;
using namespace elevator::processes;
using elevator::signals::SignalHandler;

static void testSignalHandlingFlags() {
    assert(SignalHandler::installHandlers());
    SignalHandler::resetFlags();

    assert(!SignalHandler::isShutdownRequested());
    assert(!SignalHandler::consumeUsr1());
    assert(!SignalHandler::consumeUsr2());
    assert(!SignalHandler::consumeAlrm());

    ::raise(SIGUSR1);
    assert(SignalHandler::consumeUsr1());
    assert(!SignalHandler::consumeUsr1());

    ::raise(SIGUSR2);
    assert(SignalHandler::consumeUsr2());

    ::raise(SIGALRM);
    assert(SignalHandler::consumeAlrm());

    ::raise(SIGINT);
    assert(SignalHandler::isShutdownRequested());
    assert(SignalHandler::lastTerminationSignal() == SIGINT);

    SignalHandler::resetFlags();
    std::cout << "[PASS] testSignalHandlingFlags\n";
}

static void testUnnamedPipeFramingAndValidation() {
    PipeChannel pipeChan;
    assert(pipeChan.create());

    auto env = makeEnvelope(MessageType::HALL_REQUEST_ASSIGN,
                            ModuleId::DISPATCHER,
                            ModuleId::CAR_CONTROLLER,
                            42,
                            12345);
    env.payload.hallAssign.requestId = 99;
    env.payload.hallAssign.elevatorId = 'A';
    env.payload.hallAssign.pickupFloor = 7;
    env.payload.hallAssign.requestedDirection = Direction::UP;

    assert(pipeChan.send(env));

    IPCEnvelope received{};
    assert(pipeChan.receive(received, 200) == ChannelPollStatus::MESSAGE_READY);
    assert(received.header.sequenceNumber == 42);
    assert(received.payload.hallAssign.requestId == 99);
    assert(received.payload.hallAssign.elevatorId == 'A');
    assert(received.payload.hallAssign.pickupFloor == 7);

    // Timeout check when empty
    assert(pipeChan.receive(received, 15) == ChannelPollStatus::TIMEOUT);

    // Corrupted magic rejection
    IPCEnvelope bad = env;
    bad.header.magic = 0xDEADBEEF;
    assert(::write(pipeChan.writeFd(), &bad, sizeof(bad)) == static_cast<ssize_t>(sizeof(bad)));
    assert(pipeChan.receive(received, 100) == ChannelPollStatus::INVALID_FRAME);

    std::cout << "[PASS] testUnnamedPipeFramingAndValidation\n";
}

static void testNamedFifoTransport() {
    const std::string fifoPath =
        "/tmp/b2_test_fifo_" + std::to_string(::getpid()) + ".fifo";
    ::unlink(fifoPath.c_str());

    NamedFifo reader(fifoPath);
    assert(reader.createNode());
    assert(reader.openForRead());

    NamedFifo writer(fifoPath);
    assert(writer.openForWrite(500));

    auto env = makeEnvelope(MessageType::FAULT_ALERT,
                            ModuleId::ENERGY_MAINTENANCE,
                            ModuleId::DISPATCHER,
                            7);
    env.payload.faultAlert.elevatorId = 'C';
    env.payload.faultAlert.faultType = FaultType::SENSOR_MALFUNCTION;
    env.payload.faultAlert.restrictAssignments = 1;

    assert(writer.send(env));

    IPCEnvelope out{};
    assert(reader.receive(out, 200) == ChannelPollStatus::MESSAGE_READY);
    assert(out.header.sequenceNumber == 7);
    assert(out.payload.faultAlert.elevatorId == 'C');
    assert(out.payload.faultAlert.restrictAssignments == 1);

    writer.closeFd();
    reader.closeFd();
    reader.unlinkNode();

    std::cout << "[PASS] testNamedFifoTransport\n";
}

static void testMultiProcessSupervisorAndCrossProcessIpc() {
    Supervisor supervisor;
    assert(supervisor.startAllModules());
    assert(supervisor.allModulesRunning());
    assert(supervisor.checkChildHealth() == 3);

    const auto statuses = supervisor.getModuleStatuses();
    for (const auto& s : statuses) {
        assert(s.pid > 0);
        assert(s.ready);
    }

    // Exercise cross-process FIFO pipeline: Supervisor -> Dispatcher -> CarController -> Energy
    assert(supervisor.submitHallCallViaFifo(4, Direction::UP, 3));
    assert(supervisor.submitHallCallViaFifo(7, Direction::DOWN, 5));
    assert(supervisor.sendSignalToModule(ModuleId::ENERGY_MAINTENANCE, SIGUSR2));

    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    assert(supervisor.allModulesRunning());

    supervisor.stopAllModules();
    assert(!supervisor.allModulesRunning());
    assert(supervisor.checkChildHealth() == 0);

    std::cout << "[PASS] testMultiProcessSupervisorAndCrossProcessIpc\n";
}

int main() {
    testSignalHandlingFlags();
    testUnnamedPipeFramingAndValidation();
    testNamedFifoTransport();
    testMultiProcessSupervisorAndCrossProcessIpc();
    std::cout << "\nAll Phase 6 Process Management & IPC tests passed!\n";
    return 0;
}
