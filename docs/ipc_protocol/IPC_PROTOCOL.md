# B2 IPC Protocol & Process Architecture Specification

## 1. Process Topology
- **Supervisor Process (`elevator_sim`):** Spawns and monitors three independent child processes via `fork()`, `execv()`, and `waitpid()`.
- **Car Controller Process (`elevator_module_proc --module car_controller`):** Owns Elevators A, B, and C and their POSIX worker threads.
- **Dispatcher Process (`elevator_module_proc --module dispatcher`):** Owns the central hall-request queue and scoring engine.
- **Energy & Maintenance Process (`elevator_module_proc --module energy_maintenance`):** Owns energy telemetry accounting, fault restrictions, Banker's Algorithm, and Deadlock Detection.

## 2. Transport Channels
- **Unnamed Pipes (`pipe()`):** Bidirectional Supervisor $\leftrightarrow$ Child control and health channels (`PROCESS_READY`, `HEARTBEAT`, `STATUS_REPORT`, `EMERGENCY_RECALL`, `SHUTDOWN_COMMAND`).
- **Named FIFOs (`mkfifo()`):**
  - `disp_to_car.fifo`: Dispatcher $\rightarrow$ Car Controller (`HALL_REQUEST_ASSIGN`, `EMERGENCY_RECALL`)
  - `car_to_disp.fifo`: Car Controller $\rightarrow$ Dispatcher (`ELEVATOR_TELEMETRY`)
  - `energy_to_disp.fifo`: Energy & Maintenance $\rightarrow$ Dispatcher (`FAULT_ALERT`)
  - `energy_to_car.fifo`: Energy & Maintenance $\rightarrow$ Car Controller (`FAULT_ALERT`)
  - `car_to_energy.fifo`: Car Controller $\rightarrow$ Energy & Maintenance (`ENERGY_EVENT`)
  - `ext_to_disp.fifo`: Supervisor / GUI $\rightarrow$ Dispatcher (`HALL_REQUEST_SUBMIT`)

## 3. Binary Framing
All messages use fixed-size packed `IPCEnvelope` structures (`sizeof(IPCEnvelope) <= 4096` bytes for atomic writes under `PIPE_BUF`) validated by `magic == 0x454C4556` (`"ELEV"`) and `version == 1`.
