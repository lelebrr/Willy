#include "RFIDModule.h"
#include "../core/advanced_logger.h"

RFIDModule::RFIDModule(std::shared_ptr<SystemModel> model,
                       std::shared_ptr<SystemView> view)
    : model_(model), view_(view), active_(false), initialized_(false) {}

bool RFIDModule::init() {
  if (initialized_)
    return true;

  AdvancedLogger::log(LogModule::RFID, LogLevel::INFO,
                      "Initializing RFID module...");

  initialized_ = true;
  active_ = true;

  AdvancedLogger::log(LogModule::RFID, LogLevel::INFO,
                      "RFID module initialized");
  return true;
}

void RFIDModule::deinit() {
  if (!initialized_)
    return;

  AdvancedLogger::log(LogModule::RFID, LogLevel::INFO,
                      "Deinitializing RFID module...");

  active_ = false;
  initialized_ = false;

  AdvancedLogger::log(LogModule::RFID, LogLevel::INFO,
                      "RFID module deinitialized");
}

// The RFID tools run from their own menus, nothing to do in the background
void RFIDModule::process() {}

bool RFIDModule::executeCommand(const String &, JsonDocument &) {
  return false; // no remote commands
}
