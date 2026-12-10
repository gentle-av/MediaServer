#include "MonitorController.h"
#include "profilers/Profiler.h"
#include "services/system/MonitorService.h"

MonitorController::MonitorController(App &app,
                                     std::shared_ptr<Profiler> profiler)
    : RestController<App>(app), profiler(profiler) {}

void MonitorController::init(std::shared_ptr<Profiler> profiler) {
  this->profiler = profiler;
}

void MonitorController::register_all_routes() {
  app_.post("/api/monitor/turn_off",
            [this](const StringHttpRequest &req) -> StringHttpResponse {
              return handleTurnOffMonitor(req);
            });
}

StringHttpResponse
MonitorController::handleTurnOffMonitor(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    MonitorService service;
    if (service.turnOff()) {
      nlohmann::json response;
      response["success"] = true;
      response["message"] = "Monitor turned off successfully";
      response["action"] = "turn_off";
      res.setJsonContent(response.dump());
      res.setStatus(200);
    } else {
      nlohmann::json response;
      response["success"] = false;
      response["error"] = "Failed to execution ddcutil command for turning off";
      res.setJsonContent(response.dump());
      res.setStatus(500);
    }
  } catch (const std::exception &e) {
    nlohmann::json response;
    response["success"] = false;
    response["error"] = e.what();
    res.setJsonContent(response.dump());
    res.setStatus(500);
  }
  return res;
}
