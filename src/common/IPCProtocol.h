#pragma once

#include <cstdint>
#include <type_traits>

#include "common/Types.h"

namespace elevator::ipc {

inline constexpr uint32_t kProtocolMagic = 0x454C4556;  // "ELEV"
inline constexpr uint16_t kProtocolVersion = 1;
inline constexpr std::size_t kMaxPipeAtomicBytes = 4096;

enum class MessageType : uint16_t {
    HEARTBEAT = 1,
    HALL_REQUEST_ASSIGN = 2,
    ELEVATOR_TELEMETRY = 3,
    REQUEST_COMPLETED = 4,
    FAULT_ALERT = 5,
    AVAILABILITY_UPDATE = 6,
    ENERGY_EVENT = 7,
    EMERGENCY_RECALL = 8,
    SHUTDOWN_COMMAND = 9
};

#pragma pack(push, 1)
struct IPCMessageHeader {
    uint32_t magic = kProtocolMagic;
    uint16_t version = kProtocolVersion;
    MessageType type = MessageType::HEARTBEAT;
    ModuleId sender = ModuleId::SUPERVISOR;
    ModuleId receiver = ModuleId::SUPERVISOR;
    uint64_t sequenceNumber = 0;
    uint64_t timestampMs = 0;
};

struct HallAssignPayload {
    uint64_t requestId = 0;
    char elevatorId = '\0';
    int32_t pickupFloor = 1;
    Direction requestedDirection = Direction::NONE;
    int32_t priority = 1;
};

struct TelemetryPayload {
    char elevatorId = '\0';
    int32_t currentFloor = 1;
    Direction currentDirection = Direction::NONE;
    ElevatorOperationalState state = ElevatorOperationalState::IDLE;
    DoorStatus doorStatus = DoorStatus::CLOSED;
    int32_t occupancy = 0;
    int32_t maxCapacity = 8;
    uint8_t available = 1;
    uint64_t totalDistanceTravelled = 0;
    uint64_t completedTrips = 0;
};

struct RequestCompletedPayload {
    uint64_t requestId = 0;
    char elevatorId = '\0';
    int32_t floor = 1;
    uint8_t isHallRequest = 0;
};

struct FaultAlertPayload {
    char elevatorId = '\0';
    FaultType faultType = FaultType::NONE;
    uint8_t restrictAssignments = 0;
    int32_t severity = 1;
};

struct EnergyEventPayload {
    char elevatorId = '\0';
    ElevatorOperationalState activityState = ElevatorOperationalState::IDLE;
    uint32_t durationMs = 0;
    uint32_t floorsMoved = 0;
};

struct EmergencyRecallPayload {
    uint8_t activate = 1;
    int32_t recallFloor = 1;
};

union IPCPayload {
    HallAssignPayload hallAssign;
    TelemetryPayload telemetry;
    RequestCompletedPayload requestCompleted;
    FaultAlertPayload faultAlert;
    EnergyEventPayload energyEvent;
    EmergencyRecallPayload emergencyRecall;
};

struct IPCEnvelope {
    IPCMessageHeader header{};
    IPCPayload payload{};
};
#pragma pack(pop)

static_assert(std::is_trivially_copyable_v<IPCEnvelope>,
              "IPCEnvelope must be trivially copyable for pipe/FIFO transport");
static_assert(sizeof(IPCEnvelope) <= kMaxPipeAtomicBytes,
              "IPCEnvelope must fit within POSIX PIPE_BUF atomic write limit");

}  // namespace elevator::ipc
