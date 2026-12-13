# B2 – Intelligent Elevator Control and Management System

University Operating Systems Project (10 Floors, 3 Elevators: A, B, C)

## Team & Module Ownership
- **Subhan Iqbal (242731):** Car Controller (`src/car_controller/`) & `setprocweight` xv6 syscall
- **Ahmad Goraya (242716):** Energy & Maintenance (`src/energy_maintenance/`) & `setmemlimit` xv6 syscall
- **Jawad Akram (242686):** Centralized Dispatcher (`src/dispatcher/`) & `settrace` xv6 syscall

## Progress
- [x] **Phase 1:** C++17 & CMake environment setup
- [x] **Phase 2:** Shared interfaces, elevator state machine, discrete movement, door cycle, capacity handling, stop queues, and unit tests
- [ ] **Phase 3:** Car Controller (SCAN/LOOK algorithms, movement & door threads, mutexes/semaphores)

## Build & Run (Ubuntu WSL2)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/elevator_sim
