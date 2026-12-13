#pragma once

// Shared syscall numbers and constants for B2 Elevator OS Project
#define SYS_setprocweight 22
#define SYS_setmemlimit   23
#define SYS_settrace      24

#define B2_MIN_PROC_WEIGHT 1
#define B2_MAX_PROC_WEIGHT 100
#define B2_DEFAULT_PROC_WEIGHT 10
