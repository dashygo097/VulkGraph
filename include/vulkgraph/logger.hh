#pragma once

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <spdlog/pattern_formatter.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace vulkgraph {

struct LogMessage {
  std::string text;
  spdlog::level::level_enum level;
};

class UiLogSink : public spdlog::sinks::base_sink<std::mutex> {
public:
  explicit UiLogSink(size_t max_messages = 1000)
      : max_messages_(max_messages) {}
  ~UiLogSink() override = default;

  auto getMessages() -> std::vector<LogMessage> {
    std::scoped_lock<std::mutex> lock(this->mutex_);
    return messages_;
  }

  auto count(spdlog::level::level_enum minimum) -> size_t {
    std::scoped_lock<std::mutex> lock(this->mutex_);
    return static_cast<size_t>(
        std::count_if(messages_.begin(), messages_.end(),
                      [minimum](const LogMessage &message) {
                        return message.level >= minimum;
                      }));
  }

  void clear() {
    std::scoped_lock<std::mutex> lock(this->mutex_);
    messages_.clear();
  }

protected:
  void sink_it_(const spdlog::details::log_msg &msg) override {
    spdlog::memory_buf_t formatted;
    this->formatter_->format(msg, formatted);

    std::string text(formatted.data(), formatted.size());
    if (!text.empty() && text.back() == '\n') {
      text.pop_back();
    }

    if (messages_.size() >= max_messages_) {
      messages_.erase(messages_.begin());
    }
    messages_.push_back({std::move(text), msg.level});
  }

  void flush_() override {}

private:
  size_t max_messages_;
  std::vector<LogMessage> messages_;
};

class Formatter : public spdlog::custom_flag_formatter {
public:
  void format(const spdlog::details::log_msg &msg, const std::tm &,
              spdlog::memory_buf_t &dest) override {
    std::string_view level_name;
    switch (msg.level) {
    case spdlog::level::trace:
      level_name = " TRACE";
      break;
    case spdlog::level::debug:
      level_name = " DEBUG";
      break;
    case spdlog::level::info:
      level_name = " INFO ";
      break;
    case spdlog::level::warn:
      level_name = " WARN ";
      break;
    case spdlog::level::err:
      level_name = " ERROR";
      break;
    case spdlog::level::critical:
      level_name = " CRIT ";
      break;
    default:
      level_name = " UNKN ";
      break;
    }

    dest.append(level_name.data(), level_name.data() + level_name.size());
  }

  [[nodiscard]] auto clone() const
      -> std::unique_ptr<spdlog::custom_flag_formatter> override {
    return std::make_unique<Formatter>();
  }
};

class Logger {
public:
  static void init(spdlog::level::level_enum log_level = spdlog::level::info);

  [[noreturn]] static void fail(spdlog::logger &logger,
                                const std::string &message);

  static auto getUiSink() -> std::shared_ptr<UiLogSink> &;
  static auto getUtilLogger() -> std::shared_ptr<spdlog::logger> &;
  static auto getCoreLogger() -> std::shared_ptr<spdlog::logger> &;
  static auto getResourceLogger() -> std::shared_ptr<spdlog::logger> &;
  static auto getPipelineLogger() -> std::shared_ptr<spdlog::logger> &;
  static auto getExecLogger() -> std::shared_ptr<spdlog::logger> &;
  static auto getSceneLogger() -> std::shared_ptr<spdlog::logger> &;
  static auto getUiLogger() -> std::shared_ptr<spdlog::logger> &;
  static auto getMlLogger() -> std::shared_ptr<spdlog::logger> &;

private:
  static void initialize();

  static std::shared_ptr<UiLogSink> ui_sink_;
  static std::shared_ptr<spdlog::logger> util_logger_;
  static std::shared_ptr<spdlog::logger> core_logger_;
  static std::shared_ptr<spdlog::logger> resource_logger_;
  static std::shared_ptr<spdlog::logger> pipeline_logger_;
  static std::shared_ptr<spdlog::logger> exec_logger_;
  static std::shared_ptr<spdlog::logger> scene_logger_;
  static std::shared_ptr<spdlog::logger> ui_logger_;
  static std::shared_ptr<spdlog::logger> ml_logger_;
};

} // namespace vulkgraph

#define VULKGRAPH_UTIL_TRACE(...)                                              \
  ::vulkgraph::Logger::getUtilLogger()->trace(__VA_ARGS__);
#define VULKGRAPH_UTIL_DEBUG(...)                                              \
  ::vulkgraph::Logger::getUtilLogger()->debug(__VA_ARGS__);
#define VULKGRAPH_UTIL_INFO(...)                                               \
  ::vulkgraph::Logger::getUtilLogger()->info(__VA_ARGS__);
#define VULKGRAPH_UTIL_WARN(...)                                               \
  ::vulkgraph::Logger::getUtilLogger()->warn(__VA_ARGS__);
#define VULKGRAPH_UTIL_CRIT(...)                                               \
  ::vulkgraph::Logger::getUtilLogger()->critical(__VA_ARGS__);
#define VULKGRAPH_UTIL_ERROR(...)                                              \
  ::vulkgraph::Logger::fail(*::vulkgraph::Logger::getUtilLogger(),             \
                            fmt::format(__VA_ARGS__));

#define VULKGRAPH_CORE_TRACE(...)                                              \
  ::vulkgraph::Logger::getCoreLogger()->trace(__VA_ARGS__);
#define VULKGRAPH_CORE_DEBUG(...)                                              \
  ::vulkgraph::Logger::getCoreLogger()->debug(__VA_ARGS__);
#define VULKGRAPH_CORE_INFO(...)                                               \
  ::vulkgraph::Logger::getCoreLogger()->info(__VA_ARGS__);
#define VULKGRAPH_CORE_WARN(...)                                               \
  ::vulkgraph::Logger::getCoreLogger()->warn(__VA_ARGS__);
#define VULKGRAPH_CORE_CRIT(...)                                               \
  ::vulkgraph::Logger::getCoreLogger()->critical(__VA_ARGS__);
#define VULKGRAPH_CORE_ERROR(...)                                              \
  ::vulkgraph::Logger::fail(*::vulkgraph::Logger::getCoreLogger(),             \
                            fmt::format(__VA_ARGS__));

#define VULKGRAPH_RES_TRACE(...)                                               \
  ::vulkgraph::Logger::getResourceLogger()->trace(__VA_ARGS__);
#define VULKGRAPH_RES_DEBUG(...)                                               \
  ::vulkgraph::Logger::getResourceLogger()->debug(__VA_ARGS__);
#define VULKGRAPH_RES_INFO(...)                                                \
  ::vulkgraph::Logger::getResourceLogger()->info(__VA_ARGS__);
#define VULKGRAPH_RES_WARN(...)                                                \
  ::vulkgraph::Logger::getResourceLogger()->warn(__VA_ARGS__);
#define VULKGRAPH_RES_CRIT(...)                                                \
  ::vulkgraph::Logger::getResourceLogger()->critical(__VA_ARGS__);
#define VULKGRAPH_RES_ERROR(...)                                               \
  ::vulkgraph::Logger::fail(*::vulkgraph::Logger::getResourceLogger(),         \
                            fmt::format(__VA_ARGS__));

#define VULKGRAPH_PIPE_TRACE(...)                                              \
  ::vulkgraph::Logger::getPipelineLogger()->trace(__VA_ARGS__);
#define VULKGRAPH_PIPE_DEBUG(...)                                              \
  ::vulkgraph::Logger::getPipelineLogger()->debug(__VA_ARGS__);
#define VULKGRAPH_PIPE_INFO(...)                                               \
  ::vulkgraph::Logger::getPipelineLogger()->info(__VA_ARGS__);
#define VULKGRAPH_PIPE_WARN(...)                                               \
  ::vulkgraph::Logger::getPipelineLogger()->warn(__VA_ARGS__);
#define VULKGRAPH_PIPE_CRIT(...)                                               \
  ::vulkgraph::Logger::getPipelineLogger()->critical(__VA_ARGS__);
#define VULKGRAPH_PIPE_ERROR(...)                                              \
  ::vulkgraph::Logger::fail(*::vulkgraph::Logger::getPipelineLogger(),         \
                            fmt::format(__VA_ARGS__));

#define VULKGRAPH_EXEC_TRACE(...)                                              \
  ::vulkgraph::Logger::getExecLogger()->trace(__VA_ARGS__);
#define VULKGRAPH_EXEC_DEBUG(...)                                              \
  ::vulkgraph::Logger::getExecLogger()->debug(__VA_ARGS__);
#define VULKGRAPH_EXEC_INFO(...)                                               \
  ::vulkgraph::Logger::getExecLogger()->info(__VA_ARGS__);
#define VULKGRAPH_EXEC_WARN(...)                                               \
  ::vulkgraph::Logger::getExecLogger()->warn(__VA_ARGS__);
#define VULKGRAPH_EXEC_CRIT(...)                                               \
  ::vulkgraph::Logger::getExecLogger()->critical(__VA_ARGS__);
#define VULKGRAPH_EXEC_ERROR(...)                                              \
  ::vulkgraph::Logger::fail(*::vulkgraph::Logger::getExecLogger(),             \
                            fmt::format(__VA_ARGS__));

#define VULKGRAPH_SCENE_TRACE(...)                                             \
  ::vulkgraph::Logger::getSceneLogger()->trace(__VA_ARGS__);
#define VULKGRAPH_SCENE_DEBUG(...)                                             \
  ::vulkgraph::Logger::getSceneLogger()->debug(__VA_ARGS__);
#define VULKGRAPH_SCENE_INFO(...)                                              \
  ::vulkgraph::Logger::getSceneLogger()->info(__VA_ARGS__);
#define VULKGRAPH_SCENE_WARN(...)                                              \
  ::vulkgraph::Logger::getSceneLogger()->warn(__VA_ARGS__);
#define VULKGRAPH_SCENE_CRIT(...)                                              \
  ::vulkgraph::Logger::getSceneLogger()->critical(__VA_ARGS__);
#define VULKGRAPH_SCENE_ERROR(...)                                             \
  ::vulkgraph::Logger::fail(*::vulkgraph::Logger::getSceneLogger(),            \
                            fmt::format(__VA_ARGS__));

#define VULKGRAPH_UI_TRACE(...)                                                \
  ::vulkgraph::Logger::getUiLogger()->trace(__VA_ARGS__);
#define VULKGRAPH_UI_DEBUG(...)                                                \
  ::vulkgraph::Logger::getUiLogger()->debug(__VA_ARGS__);
#define VULKGRAPH_UI_INFO(...)                                                 \
  ::vulkgraph::Logger::getUiLogger()->info(__VA_ARGS__);
#define VULKGRAPH_UI_WARN(...)                                                 \
  ::vulkgraph::Logger::getUiLogger()->warn(__VA_ARGS__);
#define VULKGRAPH_UI_CRIT(...)                                                 \
  ::vulkgraph::Logger::getUiLogger()->critical(__VA_ARGS__);
#define VULKGRAPH_UI_ERROR(...)                                                \
  ::vulkgraph::Logger::fail(*::vulkgraph::Logger::getUiLogger(),               \
                            fmt::format(__VA_ARGS__));

#define VULKGRAPH_ML_TRACE(...)                                                \
  ::vulkgraph::Logger::getMlLogger()->trace(__VA_ARGS__);
#define VULKGRAPH_ML_DEBUG(...)                                                \
  ::vulkgraph::Logger::getMlLogger()->debug(__VA_ARGS__);
#define VULKGRAPH_ML_INFO(...)                                                 \
  ::vulkgraph::Logger::getMlLogger()->info(__VA_ARGS__);
#define VULKGRAPH_ML_WARN(...)                                                 \
  ::vulkgraph::Logger::getMlLogger()->warn(__VA_ARGS__);
#define VULKGRAPH_ML_CRIT(...)                                                 \
  ::vulkgraph::Logger::getMlLogger()->critical(__VA_ARGS__);
#define VULKGRAPH_ML_ERROR(...)                                                \
  ::vulkgraph::Logger::fail(*::vulkgraph::Logger::getMlLogger(),               \
                            fmt::format(__VA_ARGS__));
