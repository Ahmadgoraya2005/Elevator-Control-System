#include <array>
#include <iomanip>
#include <iostream>

#include "car_controller/Elevator.h"
#include "common/Config.h"
#include "common/Types.h"

int main() {
    using namespace elevator;
    using elevator::car_controller::Elevator;

    std::cout << config::kProjectName << " - Phase 2 Headless Simulation\n\n";

    std::array<Elevator, config::kElevatorCount> elevators = {
        Elevator('A', 1),
        Elevator('B', 5),
        Elevator('C', 10)
    };

    elevators[0].boardPassengers(2);
    elevators[0].addCabinRequest(4);
    elevators[0].addCabinRequest(7);

    elevators[1].assignHallPickup(101, 2, Direction::UP);
    elevators[1].addCabinRequest(8);

    elevators[2].boardPassengers(1);
    elevators[2].addCabinRequest(6);
    elevators[2].addCabinRequest(3);

    for (int tick = 0; tick <= 20; ++tick) {
        std::cout << "=== Tick " << std::setw(2) << tick << " ===\n";
        bool anyActive = false;

        for (auto& car : elevators) {
            if (tick > 0) {
                car.tick();
            }
            const auto snap = car.getSnapshot();
            if (snap.state != ElevatorOperationalState::IDLE || snap.pendingStopCount > 0) {
                anyActive = true;
            }
            std::cout << "  Elevator " << snap.elevatorId
                      << " | Floor: " << std::setw(2) << snap.currentFloor
                      << " | Dir: " << std::setw(4) << toString(snap.currentDirection)
                      << " | State: " << std::setw(12) << toString(snap.state)
                      << " | Door: " << std::setw(7) << toString(snap.doorStatus)
                      << " | Occ: " << snap.occupancy << "/" << snap.maxCapacity
                      << " | Dist: " << snap.totalDistanceTravelled
                      << " | Trips: " << snap.completedTrips << "\n";
        }

        if (tick > 0 && !anyActive) {
            std::cout << "\nAll three elevators completed their stops and returned to IDLE.\n";
            break;
        }
    }

    return 0;
}
