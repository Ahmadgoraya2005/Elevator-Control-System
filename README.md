# B2 – Intelligent Elevator Control and Management System

## Build Instructions (Ubuntu WSL2)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
./build/elevator_sim
