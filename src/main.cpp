#include <iostream>
#include <sqlite3.h>
#include <QtGlobal>

#include "common/Config.h"

int main() {
    std::cout << elevator::config::kProjectName << "\n"
              << "Floors: " << elevator::config::kMinFloor << "-"
              << elevator::config::kMaxFloor << " | Elevators: ";

    for (std::size_t i = 0; i < elevator::config::kElevatorIds.size(); ++i) {
        std::cout << elevator::config::kElevatorIds[i]
                  << (i + 1 < elevator::config::kElevatorIds.size() ? ", " : "\n");
    }

    std::cout << "SQLite3 version: " << sqlite3_libversion() << "\n"
              << "Qt6 runtime version: " << qVersion() << "\n"
              << "Phase 1 environment check passed.\n";

    return 0;
}
