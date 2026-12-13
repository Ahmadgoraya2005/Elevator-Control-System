# B2 – Intelligent Elevator Control & Management System: Presentation & Demo Runbook

## 1. System Overview & Team Responsibilities
* **Building & Fleet:** 10 floors (`1`–`10`) and 3 elevators (`A`, `B`, `C`).
* **Subhan Iqbal (242731):** Car Controller (`SCAN` & `LOOK` stop scheduling, POSIX threads/mutexes/semaphores) & `setprocweight` xv6 syscall.
* **Ahmad Goraya (242716):** Energy & Maintenance (`EnergyMonitor`, simulated fault restrictions, Banker's Algorithm, Deadlock Detection) & `setmemlimit` xv6 syscall.
* **Jawad Akram (242686):** Centralized Dispatcher (multi-factor car scoring, `FCFS` & `PRIORITY` scheduling with anti-starvation aging) & `settrace` xv6 syscall.

## 2. Pre-Demo Verification Commands
```bash
cd ~/projects/Elevator-Control-System
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/elevator_sim --headless-check
