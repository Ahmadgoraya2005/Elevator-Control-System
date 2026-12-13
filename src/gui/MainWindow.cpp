#include "gui/MainWindow.h"

#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QSplitter>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

namespace elevator::gui {

MainWindow::MainWindow(const std::string& dbPath, QWidget* parent)
    : QMainWindow(parent),
      controller_(120, 80),
      dispatcher_(SchedulingAlgorithm::PRIORITY, 1000),
      database_(dbPath) {
    setWindowTitle("B2 – Intelligent Elevator Control & Management System (Qt6 Dashboard)");
    resize(1280, 780);

    database_.openAndInitialize();
    const auto recovered = database_.recoverSystemState();

    maintenance_.configureResourcePool(
        {3, 3, 2},
        {"CarA-Maint", "CarB-Maint", "CarC-Maint"},
        {{2, 2, 1}, {2, 1, 2}, {1, 1, 1}},
        {{1, 0, 1}, {1, 1, 0}, {0, 0, 1}});

    buildUi();

    controller_.start();
    previousSnapshots_ = controller_.getAllSnapshots();
    dispatcher_.updateAllTelemetry(previousSnapshots_);

    database_.logSystemEvent(ModuleId::GUI, "GUI_STARTED", "INFO",
                             "Qt6 Control Center initialized; recovered " +
                             std::to_string(recovered.recoveredElevatorCount) + " snapshots");
    appendLogLine(QString("[INIT] Qt6 Control Center started (DB: %1 | Recovered snapshots: %2)")
                      .arg(QString::fromStdString(dbPath))
                      .arg(recovered.recoveredElevatorCount));

    onHallFloorChanged(hallFloorSpin_->value());
    refreshTelemetryTable(previousSnapshots_);
    refreshEnergyTable();

    simTimer_ = new QTimer(this);
    connect(simTimer_, &QTimer::timeout, this, &MainWindow::onSimulationTick);
    simTimer_->start(60);
}

MainWindow::~MainWindow() {
    if (simTimer_ != nullptr) {
        simTimer_->stop();
    }
    controller_.stop();
    database_.close();
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    setCentralWidget(central);

    auto* rootLayout = new QHBoxLayout(central);
    auto* splitter = new QSplitter(Qt::Horizontal, central);
    rootLayout->addWidget(splitter);

    // Left: 10-Floor 3-Shaft Visual Simulation
    shaftWidget_ = new ElevatorShaftWidget(splitter);
    splitter->addWidget(shaftWidget_);

    // Right: Tabbed Control & Live Telemetry Panels
    auto* rightTabs = new QTabWidget(splitter);
    splitter->addWidget(rightTabs);
    splitter->setStretchFactor(0, 5);
    splitter->setStretchFactor(1, 6);

    // --- Tab 1: Operations & Controls ---
    auto* opsTab = new QWidget(rightTabs);
    auto* opsLayout = new QVBoxLayout(opsTab);

    // 1. Hall Call Panel
    auto* hallGroup = new QGroupBox("1. Building Hall Call Panel (Floors 1–10)", opsTab);
    auto* hallLayout = new QHBoxLayout(hallGroup);
    hallLayout->addWidget(new QLabel("Floor:", hallGroup));
    hallFloorSpin_ = new QSpinBox(hallGroup);
    hallFloorSpin_->setRange(config::kMinFloor, config::kMaxFloor);
    hallFloorSpin_->setValue(1);
    hallLayout->addWidget(hallFloorSpin_);

    hallLayout->addWidget(new QLabel("Priority:", hallGroup));
    hallPrioritySpin_ = new QSpinBox(hallGroup);
    hallPrioritySpin_->setRange(1, 5);
    hallPrioritySpin_->setValue(2);
    hallLayout->addWidget(hallPrioritySpin_);

    hallUpBtn_ = new QPushButton("Call UP ▲", hallGroup);
    hallDownBtn_ = new QPushButton("Call DOWN ▼", hallGroup);
    hallLayout->addWidget(hallUpBtn_);
    hallLayout->addWidget(hallDownBtn_);
    opsLayout->addWidget(hallGroup);

    connect(hallFloorSpin_, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &MainWindow::onHallFloorChanged);
    connect(hallUpBtn_, &QPushButton::clicked, this, &MainWindow::onSubmitHallUp);
    connect(hallDownBtn_, &QPushButton::clicked, this, &MainWindow::onSubmitHallDown);

    // 2. Cabin & Passenger Panel
    auto* cabinGroup = new QGroupBox("2. Cabin Destination & Passenger Load", opsTab);
    auto* cabinVBox = new QVBoxLayout(cabinGroup);
    auto* cabinTopRow = new QHBoxLayout();
    cabinTopRow->addWidget(new QLabel("Select Elevator:", cabinGroup));
    cabinCarCombo_ = new QComboBox(cabinGroup);
    cabinCarCombo_->addItems({"Elevator A", "Elevator B", "Elevator C"});
    cabinTopRow->addWidget(cabinCarCombo_);

    boardBtn_ = new QPushButton("Board +1 Passenger", cabinGroup);
    alightBtn_ = new QPushButton("Alight -1 Passenger", cabinGroup);
    cabinTopRow->addWidget(boardBtn_);
    cabinTopRow->addWidget(alightBtn_);
    cabinVBox->addLayout(cabinTopRow);

    auto* floorGrid = new QGridLayout();
    for (int f = config::kMinFloor; f <= config::kMaxFloor; ++f) {
        auto* btn = new QPushButton(QString("Floor %1").arg(f), cabinGroup);
        connect(btn, &QPushButton::clicked, this, [this, f]() { onCabinFloorClicked(f); });
        floorGrid->addWidget(btn, (f - 1) / 5, (f - 1) % 5);
    }
    cabinVBox->addLayout(floorGrid);
    opsLayout->addWidget(cabinGroup);

    connect(boardBtn_, &QPushButton::clicked, this, &MainWindow::onBoardPassenger);
    connect(alightBtn_, &QPushButton::clicked, this, &MainWindow::onAlightPassenger);

    // 3. Scheduling Algorithms & Emergency Recall
    auto* schedGroup = new QGroupBox("3. Scheduling Algorithms & Emergency Controls", opsTab);
    auto* schedLayout = new QHBoxLayout(schedGroup);

    schedLayout->addWidget(new QLabel("Car Scheduler:", schedGroup));
    carAlgoCombo_ = new QComboBox(schedGroup);
    carAlgoCombo_->addItems({"LOOK (Boundary-Optimized)", "SCAN (Full-Sweep)"});
    schedLayout->addWidget(carAlgoCombo_);

    schedLayout->addWidget(new QLabel("Dispatcher:", schedGroup));
    dispAlgoCombo_ = new QComboBox(schedGroup);
    dispAlgoCombo_->addItems({"PRIORITY + Aging", "FCFS"});
    schedLayout->addWidget(dispAlgoCombo_);

    emergencyRecallCheck_ = new QCheckBox("EMERGENCY RECALL (Floor 1)", schedGroup);
    emergencyRecallCheck_->setStyleSheet("QCheckBox { color: #ef4444; font-weight: bold; }");
    schedLayout->addWidget(emergencyRecallCheck_);
    opsLayout->addWidget(schedGroup);

    connect(carAlgoCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onCarAlgoChanged);
    connect(dispAlgoCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onDispAlgoChanged);
    connect(emergencyRecallCheck_, &QCheckBox::toggled,
            this, &MainWindow::onEmergencyRecallToggled);

    // 4. Live Telemetry Table
    telemetryTable_ = new QTableWidget(3, 7, opsTab);
    telemetryTable_->setHorizontalHeaderLabels(
        {"Car", "Floor", "Dir", "State", "Doors", "Load", "Distance / Trips"});
    telemetryTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    telemetryTable_->verticalHeader()->setVisible(false);
    telemetryTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    opsLayout->addWidget(telemetryTable_);

    statsBannerLabel_ = new QLabel("Dispatcher Stats: Ready", opsTab);
    opsLayout->addWidget(statsBannerLabel_);

    rightTabs->addTab(opsTab, "Operations & Telemetry");

    // --- Tab 2: Energy, Maintenance & OS Resource Algorithms ---
    auto* maintTab = new QWidget(rightTabs);
    auto* maintLayout = new QVBoxLayout(maintTab);

    auto* faultGroup = new QGroupBox("Simulated Fault Injection & Recovery", maintTab);
    auto* faultLayout = new QHBoxLayout(faultGroup);
    faultCarCombo_ = new QComboBox(faultGroup);
    faultCarCombo_->addItems({"Elevator A", "Elevator B", "Elevator C"});
    faultLayout->addWidget(faultCarCombo_);

    faultTypeCombo_ = new QComboBox(faultGroup);
    faultTypeCombo_->addItems({
        "DOOR_MALFUNCTION",
        "MOTOR_MALFUNCTION",
        "SENSOR_MALFUNCTION",
        "MAINTENANCE_WARNING"
    });
    faultLayout->addWidget(faultTypeCombo_);

    injectFaultBtn_ = new QPushButton("Inject Simulated Fault", faultGroup);
    resolveFaultBtn_ = new QPushButton("Resolve Active Fault", faultGroup);
    faultLayout->addWidget(injectFaultBtn_);
    faultLayout->addWidget(resolveFaultBtn_);
    maintLayout->addWidget(faultGroup);

    connect(injectFaultBtn_, &QPushButton::clicked, this, &MainWindow::onInjectFault);
    connect(resolveFaultBtn_, &QPushButton::clicked, this, &MainWindow::onResolveFault);

    auto* osGroup = new QGroupBox("OS Resource Allocation & Deadlock Prevention", maintTab);
    auto* osVBox = new QVBoxLayout(osGroup);
    auto* osBtnRow = new QHBoxLayout();
    auto* bankerBtn = new QPushButton("Run Banker's Safety Check", osGroup);
    auto* deadlockBtn = new QPushButton("Run Deadlock Detector", osGroup);
    osBtnRow->addWidget(bankerBtn);
    osBtnRow->addWidget(deadlockBtn);
    osVBox->addLayout(osBtnRow);

    osAlgoResultLabel_ = new QLabel(
        "Banker's Pool: {3 Technicians, 3 Service Bays, 2 Spare-Part Kits} | Ready", osGroup);
    osAlgoResultLabel_->setWordWrap(true);
    osVBox->addWidget(osAlgoResultLabel_);
    maintLayout->addWidget(osGroup);

    connect(bankerBtn, &QPushButton::clicked, this, &MainWindow::onTestBankerSafeRequest);
    connect(deadlockBtn, &QPushButton::clicked, this, &MainWindow::onTestDeadlockDetection);

    energyTable_ = new QTableWidget(3, 6, maintTab);
    energyTable_->setHorizontalHeaderLabels(
        {"Car", "Est. Total (kWh)", "Moving (kWh)", "Door/Idle (kWh)", "Floors", "kWh / Floor"});
    energyTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    energyTable_->verticalHeader()->setVisible(false);
    energyTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    maintLayout->addWidget(energyTable_);

    rightTabs->addTab(maintTab, "Energy, Faults & OS Algorithms");

    // --- Tab 3: Live Event & SQLite3 Log ---
    auto* logTab = new QWidget(rightTabs);
    auto* logLayout = new QVBoxLayout(logTab);
    eventLogView_ = new QPlainTextEdit(logTab);
    eventLogView_->setReadOnly(true);
    logLayout->addWidget(eventLogView_);
    rightTabs->addTab(logTab, "System & SQLite3 Log");
}

void MainWindow::appendLogLine(const QString& text) {
    if (eventLogView_ == nullptr) {
        return;
    }
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");
    eventLogView_->appendPlainText(QString("[%1] %2").arg(ts, text));
}

void MainWindow::onHallFloorChanged(int floor) {
    hallUpBtn_->setEnabled(floor < config::kMaxFloor);
    hallDownBtn_->setEnabled(floor > config::kMinFloor);
}

void MainWindow::triggerHallCall(int floor, Direction direction, int priority) {
    uint64_t reqId = 0;
    const ErrorCode rc = dispatcher_.submitHallRequest(floor, direction, priority, &reqId);
    if (rc != ErrorCode::OK) {
        appendLogLine(QString("[REJECTED] Hall Call Floor %1 %2 -> %3")
                          .arg(floor)
                          .arg(toString(direction))
                          .arg(toString(rc)));
        return;
    }

    for (const auto& req : dispatcher_.getRequestHistory()) {
        if (req.requestId == reqId) {
            database_.upsertHallRequest(req);
            break;
        }
    }

    appendLogLine(QString("[HALL] Submitted Request #%1 (Floor %2 %3, Priority=%4)")
                      .arg(reqId)
                      .arg(floor)
                      .arg(toString(direction))
                      .arg(priority));
}

void MainWindow::onSubmitHallUp() {
    triggerHallCall(hallFloorSpin_->value(), Direction::UP, hallPrioritySpin_->value());
}

void MainWindow::onSubmitHallDown() {
    triggerHallCall(hallFloorSpin_->value(), Direction::DOWN, hallPrioritySpin_->value());
}

void MainWindow::triggerCabinDestination(char elevatorId, int floor) {
    const ErrorCode rc = controller_.submitCabinRequest(elevatorId, floor);
    if (rc == ErrorCode::OK) {
        CabinRequest cab{};
        cab.requestId = nextCabinReqId_++;
        cab.elevatorId = elevatorId;
        cab.destinationFloor = floor;
        cab.requestTimestampMs =
            static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch());
        cab.completed = false;
        database_.upsertCabinRequest(cab);
        appendLogLine(QString("[CABIN] Elevator %1 -> Destination Floor %2")
                          .arg(QChar(elevatorId))
                          .arg(floor));
    } else {
        appendLogLine(QString("[CABIN REJECTED] Elevator %1 Floor %2 -> %3")
                          .arg(QChar(elevatorId))
                          .arg(floor)
                          .arg(toString(rc)));
    }
}

void MainWindow::onCabinFloorClicked(int floor) {
    const char carId = config::kElevatorIds[static_cast<std::size_t>(cabinCarCombo_->currentIndex())];
    triggerCabinDestination(carId, floor);
}

void MainWindow::onBoardPassenger() {
    const char carId = config::kElevatorIds[static_cast<std::size_t>(cabinCarCombo_->currentIndex())];
    const ErrorCode rc = controller_.boardPassengers(carId, 1);
    appendLogLine(QString("[PASSENGER] Board +1 on Elevator %1 -> %2")
                      .arg(QChar(carId))
                      .arg(toString(rc)));
}

void MainWindow::onAlightPassenger() {
    const char carId = config::kElevatorIds[static_cast<std::size_t>(cabinCarCombo_->currentIndex())];
    const ErrorCode rc = controller_.alightPassengers(carId, 1);
    appendLogLine(QString("[PASSENGER] Alight -1 on Elevator %1 -> %2")
                      .arg(QChar(carId))
                      .arg(toString(rc)));
}

void MainWindow::onCarAlgoChanged(int index) {
    const SchedulingAlgorithm algo =
        (index == 1) ? SchedulingAlgorithm::SCAN : SchedulingAlgorithm::LOOK;
    controller_.setSchedulingAlgorithm(algo);
    appendLogLine(QString("[CONFIG] Car Controller algorithm set to %1")
                      .arg(index == 1 ? "SCAN" : "LOOK"));
}

void MainWindow::onDispAlgoChanged(int index) {
    const SchedulingAlgorithm algo =
        (index == 1) ? SchedulingAlgorithm::FCFS : SchedulingAlgorithm::PRIORITY;
    dispatcher_.setSchedulingAlgorithm(algo);
    appendLogLine(QString("[CONFIG] Dispatcher algorithm set to %1")
                      .arg(index == 1 ? "FCFS" : "PRIORITY + Aging"));
}

void MainWindow::triggerEmergencyRecall(bool activate) {
    dispatcher_.setEmergencyRecallActive(activate);
    if (activate) {
        controller_.triggerEmergencyRecallAll();
        database_.logSystemEvent(ModuleId::SUPERVISOR, "EMERGENCY_RECALL", "CRITICAL",
                                 "All elevators recalled to Floor 1");
        appendLogLine("[EMERGENCY] Emergency Recall ACTIVATED -> All cars returning to Floor 1");
    } else {
        controller_.clearEmergencyRecallAll();
        database_.logSystemEvent(ModuleId::SUPERVISOR, "EMERGENCY_CLEARED", "INFO",
                                 "Emergency recall cleared; normal dispatch resumed");
        appendLogLine("[EMERGENCY] Emergency Recall CLEARED -> Normal dispatch resumed");
    }
}

void MainWindow::onEmergencyRecallToggled(bool checked) {
    triggerEmergencyRecall(checked);
}

void MainWindow::triggerFaultSimulation(char elevatorId, FaultType faultType) {
    const uint64_t fid = maintenance_.reportFault(
        elevatorId, faultType, "Simulated fault triggered from Qt6 Control Panel", "Tech-GUI");
    const bool restricted = maintenance_.isElevatorRestricted(elevatorId);
    dispatcher_.setMaintenanceRestriction(elevatorId, restricted);
    controller_.setElevatorOutOfService(elevatorId, restricted);

    for (const auto& rec : maintenance_.getHistory()) {
        if (rec.maintenanceId == fid) {
            database_.upsertMaintenanceRecord(rec);
            break;
        }
    }
    database_.logSystemEvent(ModuleId::ENERGY_MAINTENANCE, "FAULT_SIMULATED", "WARNING",
                             std::string("Fault #") + std::to_string(fid) + " on Elevator " +
                             std::string(1, elevatorId));

    appendLogLine(QString("[FAULT #%1] Elevator %2 %3 (Restricted: %4)")
                      .arg(fid)
                      .arg(QChar(elevatorId))
                      .arg(energy_maintenance::toString(faultType))
                      .arg(restricted ? "YES" : "NO"));
}

void MainWindow::onInjectFault() {
    const char carId = config::kElevatorIds[static_cast<std::size_t>(faultCarCombo_->currentIndex())];
    FaultType ft = FaultType::DOOR_MALFUNCTION;
    switch (faultTypeCombo_->currentIndex()) {
        case 0: ft = FaultType::DOOR_MALFUNCTION; break;
        case 1: ft = FaultType::MOTOR_MALFUNCTION; break;
        case 2: ft = FaultType::SENSOR_MALFUNCTION; break;
        default: ft = FaultType::MAINTENANCE_WARNING; break;
    }
    triggerFaultSimulation(carId, ft);
}

void MainWindow::triggerResolveLatestFault() {
    const auto active = maintenance_.getActiveFaults();
    if (active.empty()) {
        appendLogLine("[MAINT] No active faults to resolve.");
        return;
    }
    const auto target = active.front();
    maintenance_.resolveFault(target.maintenanceId);
    const bool stillRestricted = maintenance_.isElevatorRestricted(target.elevatorId);
    dispatcher_.setMaintenanceRestriction(target.elevatorId, stillRestricted);
    controller_.setElevatorOutOfService(target.elevatorId, stillRestricted);

    for (const auto& rec : maintenance_.getHistory()) {
        if (rec.maintenanceId == target.maintenanceId) {
            database_.upsertMaintenanceRecord(rec);
            break;
        }
    }
    appendLogLine(QString("[MAINT] Resolved Fault #%1 on Elevator %2")
                      .arg(target.maintenanceId)
                      .arg(QChar(target.elevatorId)));
}

void MainWindow::onResolveFault() {
    triggerResolveLatestFault();
}

void MainWindow::onTestBankerSafeRequest() {
    const auto safeRes = maintenance_.requestMaintenanceResources(2, {1, 1, 0});
    if (safeRes.granted) {
        maintenance_.releaseMaintenanceResources(2, {1, 1, 0});
    }
    const auto unsafeRes = maintenance_.requestMaintenanceResources(1, {1, 0, 1});
    const QString msg = QString("Banker's Check -> Safe Request {1,1,0}: %1 (%2 ns) | "
                                "Unsafe Request {1,0,1}: %3 (%4 ns)")
                            .arg(safeRes.granted ? "GRANTED" : "DENIED")
                            .arg(safeRes.decisionTimeNs)
                            .arg(unsafeRes.granted ? "GRANTED" : "DENIED")
                            .arg(unsafeRes.decisionTimeNs);
    osAlgoResultLabel_->setText(msg);
    appendLogLine("[BANKER] " + msg);
}

void MainWindow::onTestDeadlockDetection() {
    const auto dl = maintenance_.runDeadlockDetection(
        {0, 0, 1},
        {"Task-DoorRepair", "Task-MotorOverhaul", "Task-SensorCalib"},
        {{1, 0, 0}, {0, 1, 0}, {0, 0, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, 0}});
    const QString msg = QString("Deadlock Detector -> Detected: %1 | Blocked Tasks: %2 (%3 ns)")
                            .arg(dl.deadlockDetected ? "YES" : "NO")
                            .arg(dl.blockedTaskLabels.size())
                            .arg(dl.detectionTimeNs);
    osAlgoResultLabel_->setText(msg);
    appendLogLine("[DEADLOCK] " + msg);
}

void MainWindow::stepSimulationTick() {
    onSimulationTick();
}

void MainWindow::onSimulationTick() {
    ++tickCounter_;
    const auto currSnaps = controller_.getAllSnapshots();

    for (std::size_t i = 0; i < config::kElevatorCount; ++i) {
        energyMonitor_.syncFromSnapshot(previousSnapshots_[i], currSnaps[i], 60);
    }
    previousSnapshots_ = currSnaps;

    dispatcher_.updateAllTelemetry(currSnaps);
    const auto assignedBatch = dispatcher_.dispatchAllAvailable();
    for (const auto& req : assignedBatch) {
        controller_.assignHallRequest(
            req.assignedElevator, req.requestId, req.floor, req.direction);
        database_.upsertHallRequest(req);
        appendLogLine(QString("[DISPATCH] Request #%1 (Floor %2 %3) -> Elevator %4")
                          .arg(req.requestId)
                          .arg(req.floor)
                          .arg(toString(req.direction))
                          .arg(QChar(req.assignedElevator)));
    }

    // Mark assigned requests completed when target car reaches pickup floor and opens doors
    for (const auto& req : dispatcher_.getRequestHistory()) {
        if (!req.completed && req.assignedElevator != '\0') {
            for (const auto& snap : currSnaps) {
                if (snap.elevatorId == req.assignedElevator &&
                    snap.currentFloor == req.floor &&
                    (snap.doorStatus == DoorStatus::OPEN ||
                     snap.doorStatus == DoorStatus::OPENING ||
                     snap.state == ElevatorOperationalState::IDLE)) {
                    if (dispatcher_.markRequestCompleted(req.requestId)) {
                        HallRequest doneReq = req;
                        doneReq.completed = true;
                        database_.upsertHallRequest(doneReq);
                    }
                }
            }
        }
    }

    std::array<bool, config::kElevatorCount> restrictedFlags = {
        maintenance_.isElevatorRestricted('A'),
        maintenance_.isElevatorRestricted('B'),
        maintenance_.isElevatorRestricted('C')
    };

    if (shaftWidget_ != nullptr) {
        shaftWidget_->setSnapshots(currSnaps, restrictedFlags);
    }
    refreshTelemetryTable(currSnaps);
    refreshEnergyTable();

    const auto stats = dispatcher_.getStatistics();
    statsBannerLabel_->setText(
        QString("Hall Requests -> Total: %1 | Pending: %2 | Active: %3 | Completed: %4 | "
                "Avg Wait: %5 ms | Building Est. Energy: %6 kWh")
            .arg(stats.totalReceived)
            .arg(stats.pendingCount)
            .arg(stats.assignedCount)
            .arg(stats.completedCount)
            .arg(stats.averageWaitingTimeMs, 0, 'f', 1)
            .arg(energyMonitor_.totalBuildingEstimatedEnergyKwh(), 0, 'f', 4));

    // Persist periodic telemetry & energy snapshots every 15 ticks (~900 ms)
    if (tickCounter_ % 15 == 0) {
        database_.logAllElevatorTelemetry(currSnaps);
        database_.logAllEnergyMetrics(energyMonitor_.getAllMetrics());
        uint64_t totalDist = 0;
        for (const auto& s : currSnaps) {
            totalDist += s.totalDistanceTravelled;
        }
        database_.logAlgorithmMetrics(stats, totalDist);
    }
}

void MainWindow::refreshTelemetryTable(
    const std::array<ElevatorSnapshot, config::kElevatorCount>& snaps) {
    if (telemetryTable_ == nullptr) {
        return;
    }
    for (int r = 0; r < static_cast<int>(config::kElevatorCount); ++r) {
        const auto& s = snaps[r];
        telemetryTable_->setItem(r, 0, new QTableWidgetItem(QString(QChar(s.elevatorId))));
        telemetryTable_->setItem(r, 1, new QTableWidgetItem(QString::number(s.currentFloor)));
        telemetryTable_->setItem(r, 2, new QTableWidgetItem(toString(s.currentDirection)));
        telemetryTable_->setItem(r, 3, new QTableWidgetItem(toString(s.state)));
        telemetryTable_->setItem(r, 4, new QTableWidgetItem(toString(s.doorStatus)));
        telemetryTable_->setItem(
            r, 5, new QTableWidgetItem(QString("%1/%2").arg(s.occupancy).arg(s.maxCapacity)));
        telemetryTable_->setItem(
            r, 6,
            new QTableWidgetItem(
                QString("%1 fl / %2 tr").arg(s.totalDistanceTravelled).arg(s.completedTrips)));
    }
}

void MainWindow::refreshEnergyTable() {
    if (energyTable_ == nullptr) {
        return;
    }
    const auto allEnergy = energyMonitor_.getAllMetrics();
    for (int r = 0; r < static_cast<int>(config::kElevatorCount); ++r) {
        const auto& m = allEnergy[r];
        energyTable_->setItem(r, 0, new QTableWidgetItem(QString(QChar(m.elevatorId))));
        energyTable_->setItem(
            r, 1, new QTableWidgetItem(QString::number(m.totalEstimatedEnergyKwh, 'f', 4)));
        energyTable_->setItem(
            r, 2, new QTableWidgetItem(QString::number(m.movingEnergyKwh, 'f', 4)));
        energyTable_->setItem(
            r, 3, new QTableWidgetItem(QString::number(m.doorEnergyKwh + m.idleEnergyKwh, 'f', 4)));
        energyTable_->setItem(r, 4, new QTableWidgetItem(QString::number(m.floorsTravelled)));
        energyTable_->setItem(
            r, 5, new QTableWidgetItem(QString::number(m.energyPerFloorKwh(), 'f', 4)));
    }
}

dispatcher::DispatcherStats MainWindow::currentDispatcherStats() const {
    return dispatcher_.getStatistics();
}

persistence::TableRowCounts MainWindow::currentDatabaseCounts() const {
    return database_.getTableRowCounts();
}

}  // namespace elevator::gui
