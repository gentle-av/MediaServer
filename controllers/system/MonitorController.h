#pragma once

#include <html-server/app/App.h>
#include <html-server/controllers/RestController.h>
#include <html-server/templates/HttpResponse.h>
#include <memory>
class Profiler;

class MonitorController : public RestController<App> {
public:
  explicit MonitorController(App &app,
                             std::shared_ptr<Profiler> profiler = nullptr);
  ~MonitorController() override = default;
  void init(std::shared_ptr<Profiler> profiler);

protected:
  void register_all_routes() override;

private:
  StringHttpResponse handleTurnOffMonitor(const StringHttpRequest &req);
  std::shared_ptr<Profiler> profiler;
};
