#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "common/Config.h"
#include "common/ElevatorState.h"
#include "common/Types.h"

namespace elevator::car_controller {

struct StopEntry {
    bool active = false;
    bool hasCabinDropoff = false;
    bool hasHallPickup = false;
    uint64_t hallRequestId = 0;
    Direction hallDirection = Direction::NONE;
};

class Elevator {
public:
    explicit Elevator(char id,
                      int initialFloor = config::kMinFloor,
                      int maxCapacity = config::kDefaultMaxCapacity);

    ErrorCode addCabinRequest(int destinationFloor);
    ErrorCode assignHallPickup(uint64_t requestId, int pickupFloor, Direction requestedDirection);

    ErrorCode boardPassengers(int count);
    ErrorCode alightPassengers(int count);

    void setAvailable(bool available);
    void setOutOfService(bool outOfService);
    void triggerEmergencyRecall();
    void clearEmergencyRecall();

    void tick();

    char id() const noexcept { return id_; }
    int currentFloor() const noexcept { return currentFloor_; }
    Direction currentDirection() const noexcept { return currentDirection_; }
    ElevatorOperationalState state() const noexcept { return state_; }
    DoorStatus doorStatus() const noexcept { return doorStatus_; }
    int occupancy() const noexcept { return occupancy_; }
    int maxCapacity() const noexcept { return maxCapacity_; }
    bool isAvailable() const noexcept { return available_; }
    bool isEmergencyRecallActive() const noexcept { return emergencyRecallActive_; }
    uint64_t totalDistanceTravelled() const noexcept { return totalDistanceTravelled_; }
    uint64_t completedTrips() const noexcept { return completedTrips_; }
    uint64_t estimatedMovementTimeMs() const noexcept { return estimatedMovementTimeMs_; }

    bool hasPendingStops() const noexcept;
    std::optional<int> selectNextTargetFloor() const;
    ElevatorSnapshot getSnapshot() const;

    static bool isValidFloor(int floor) noexcept {
        return floor >= config::kMinFloor && floor <= config::kMaxFloor;
    }

private:
    void beginDoorOpeningSequence();
    void completeCurrentFloorStop();
    void updateDirectionForTarget(int targetFloor);
    void clearAllStops();

    char id_;
    int currentFloor_;
    Direction currentDirection_;
    ElevatorOperationalState state_;
    DoorStatus doorStatus_;

    int occupancy_;
    int maxCapacity_;
    bool available_;
    bool emergencyRecallActive_;

    std::array<StopEntry, config::kMaxFloor + 1> stops_{};

    uint64_t estimatedMovementTimeMs_;
    uint64_t totalDistanceTravelled_;
    uint64_t completedTrips_;
};

}  // namespace elevator::car_controller
