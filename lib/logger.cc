#include "vulkgraph/logger.hh"
#include "spdlog/common.h"
#include <spdlog/pattern_formatter.h>

#ifdef VULKGRAPH_WINDOW_BACKEND_ANDROID
#include <spdlog/sinks/android_sink.h>

#else
#include <spdlog/sinks/basic_file_sink.h>

#endif

#include <vector>

namespace vulkgraph {

std::shared_ptr<UiLogSink> Logger::ui_sink_;
std::shared_ptr<spdlog::logger> Logger::util_logger_;
std::shared_ptr<spdlog::logger> Logger::core_logger_;
std::shared_ptr<spdlog::logger> Logger::resource_logger_;
std::shared_ptr<spdlog::logger> Logger::pipeline_logger_;
std::shared_ptr<spdlog::logger> Logger::exec_logger_;
std::shared_ptr<spdlog::logger> Logger::scene_logger_;
std::shared_ptr<spdlog::logger> Logger::ui_logger_;
std::shared_ptr<spdlog::logger> Logger::ml_logger_;

void Logger::initialize() {
  static std::once_flag once;

  std::call_once(once, []() -> void {
    std::vector<spdlog::sink_ptr> sinks;

#ifdef VULKGRAPH_WINDOW_BACKEND_ANDROID
    sinks.push_back(
        std::make_shared<spdlog::sinks::android_sink_mt>("VulkGraph"));
#else

    auto console_formatter = std::make_unique<spdlog::pattern_formatter>();
    console_formatter->add_flag<Formatter>('*');
    console_formatter->set_pattern("%^%*%$ \033[2mlibvulkgraph::%n\033[0m %v");

    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_formatter(std::move(console_formatter));
    sinks.push_back(console_sink);

    auto file_sink =
        std::make_shared<spdlog::sinks::basic_file_sink_mt>("vulkgraph.log", true);
    file_sink->set_pattern("[%T] [%l] %n: %v");
    sinks.push_back(file_sink);
#endif

    ui_sink_ = std::make_shared<UiLogSink>(1000);
    ui_sink_->set_pattern(" %-5l %-16n %v");
    sinks.push_back(ui_sink_);

    util_logger_ =
        std::make_shared<spdlog::logger>("util ", sinks.begin(), sinks.end());
    core_logger_ =
        std::make_shared<spdlog::logger>("core ", sinks.begin(), sinks.end());
    resource_logger_ =
        std::make_shared<spdlog::logger>("res  ", sinks.begin(), sinks.end());
    pipeline_logger_ =
        std::make_shared<spdlog::logger>("pipe ", sinks.begin(), sinks.end());
    exec_logger_ =
        std::make_shared<spdlog::logger>("exec ", sinks.begin(), sinks.end());
    scene_logger_ =
        std::make_shared<spdlog::logger>("scene", sinks.begin(), sinks.end());
    ui_logger_ =
        std::make_shared<spdlog::logger>("ui   ", sinks.begin(), sinks.end());
    ml_logger_ =
        std::make_shared<spdlog::logger>("ml   ", sinks.begin(), sinks.end());
  });
}

void Logger::init(spdlog::level::level_enum log_level) {
  initialize();
  static std::mutex levelMutex;
  const std::scoped_lock lock(levelMutex);
  for (const auto &logger :
       {util_logger_, core_logger_, resource_logger_, pipeline_logger_,
        exec_logger_, scene_logger_, ui_logger_, ml_logger_}) {
    logger->set_level(log_level);
  }
}

void Logger::fail(spdlog::logger &logger, const std::string &message) {
  logger.log(spdlog::level::err,
             spdlog::string_view_t{message.data(), message.size()});
  throw std::runtime_error(message);
}

auto Logger::getUiSink() -> std::shared_ptr<UiLogSink> & {
  initialize();
  return ui_sink_;
}

auto Logger::getUtilLogger() -> std::shared_ptr<spdlog::logger> & {
  initialize();
  return util_logger_;
}

auto Logger::getCoreLogger() -> std::shared_ptr<spdlog::logger> & {
  initialize();
  return core_logger_;
}

auto Logger::getResourceLogger() -> std::shared_ptr<spdlog::logger> & {
  initialize();
  return resource_logger_;
}

auto Logger::getPipelineLogger() -> std::shared_ptr<spdlog::logger> & {
  initialize();
  return pipeline_logger_;
}

auto Logger::getExecLogger() -> std::shared_ptr<spdlog::logger> & {
  initialize();
  return exec_logger_;
}

auto Logger::getSceneLogger() -> std::shared_ptr<spdlog::logger> & {
  initialize();
  return scene_logger_;
}

auto Logger::getUiLogger() -> std::shared_ptr<spdlog::logger> & {
  initialize();
  return ui_logger_;
}

auto Logger::getMlLogger() -> std::shared_ptr<spdlog::logger> & {
  initialize();
  return ml_logger_;
}

} // namespace vulkgraph
