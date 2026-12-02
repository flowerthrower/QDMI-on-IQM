// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once

#include "nlohmann/json.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <string_view>
#include <thread>
#include <utility>

namespace iqm_study_trace {

/// Return an existing public API path template, omitting host, parameters and
/// identifiers.
const char *endpointTemplate(std::string_view url) noexcept;

inline auto stream() noexcept -> std::FILE* {
  static auto* output = []() -> std::FILE* {
    const auto* path = std::getenv("QDMI_STUDY_TRACE");
    return path != nullptr && *path != '\0' ? std::fopen(path, "a") : nullptr;
  }();
  return output;
}

inline auto now() noexcept -> long long {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

inline auto handle(const void* pointer) noexcept -> unsigned long long {
  return reinterpret_cast<std::uintptr_t>(pointer);
}

inline auto providerTiming(std::string_view remoteId,
                           const nlohmann::json &response) -> nlohmann::json {
  nlohmann::json record{{"event", "provider_timing"},
                        {"start_ns", now()},
                        {"remote_id", remoteId},
                        {"status", response.at("status")},
                        {"timeline", nlohmann::json::array()}};
  const auto entries = response.find("timeline");
  if (entries != response.end() && entries->is_array()) {
    auto &timeline = record.at("timeline");
    for (const auto &entry : *entries) {
      const auto status = entry.find("status");
      const auto timestamp = entry.find("timestamp");
      if (status == entry.end() || !status->is_string() ||
          timestamp == entry.end() || !timestamp->is_string()) {
        continue;
      }
      nlohmann::json event{{"status", *status}, {"timestamp", *timestamp}};
      if (const auto source = entry.find("source");
          source != entry.end() && source->is_string()) {
        event["source"] = *source;
      }
      timeline.push_back(std::move(event));
    }
  }
  return record;
}

struct Arguments {
  char json[256];

  Arguments(std::initializer_list<std::pair<const char *, unsigned long long>>
                fields) noexcept {
    json[0] = '\0';
    if (stream() == nullptr) {
      return;
    }
    std::size_t used = 0;
    for (const auto &[name, value] : fields) {
      const auto n =
          std::snprintf(json + used, sizeof(json) - used, "%s\"%s\":%llu",
                        used == 0 ? ",\"arguments\":{" : ",", name, value);
      if (n < 0 || static_cast<std::size_t>(n) >= sizeof(json) - used - 1) {
        json[0] = '\0';
        return;
      }
      used += static_cast<std::size_t>(n);
    }
    if (used != 0) {
      json[used++] = '}';
      json[used] = '\0';
    }
  }
};

class Span {
public:
  explicit Span(const char *event, const void *session = nullptr,
                const void *job = nullptr, std::ptrdiff_t programIndex = -1,
                const char *arguments = "") noexcept
      : output_(stream()), event_(event), session_(handle(session)),
        job_(handle(job)), programIndex_(programIndex), arguments_(arguments),
        start_(output_ != nullptr ? now() : 0) {}
  Span(const Span&) = delete;
  auto operator=(const Span&) -> Span& = delete;
  ~Span() { finish(); }

  void finish(long long value = 0, std::string_view requestUrl = {}) noexcept {
    if (output_ != nullptr) {
      const auto end = now();
      char detail[128];
      if (!requestUrl.empty()) {
        std::snprintf(detail, sizeof(detail), ",\"endpoint\":\"%s\"",
                      endpointTemplate(requestUrl));
      }
      std::fprintf(output_,
                   "{\"event\":\"%s\",\"start_ns\":%lld,\"end_ns\":%lld,"
                   "\"thread\":%zu,\"session\":%llu,\"job\":%llu,"
                   "\"program_index\":%td,\"value\":%lld%s}\n",
                   event_, start_, end,
                   std::hash<std::thread::id>{}(std::this_thread::get_id()),
                   session_, job_, programIndex_, value,
                   requestUrl.empty() ? arguments_ : detail);
      output_ = nullptr;
    }
  }

private:
  std::FILE* output_;
  const char* event_;
  unsigned long long session_;
  unsigned long long job_;
  std::ptrdiff_t programIndex_;
  const char *arguments_;
  long long start_;
};

inline void accepted(const void* session, const void* job,
                     std::string_view remote_id) noexcept {
  if (auto* output = stream(); output != nullptr && !remote_id.empty() &&
      remote_id.find_first_not_of(
          "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_:./") ==
          std::string_view::npos) {
    std::fprintf(output,
                 "{\"event\":\"accepted\",\"start_ns\":%lld,\"session\":%llu,"
                 "\"job\":%llu,\"remote_id\":\"%.*s\"}\n",
                 now(), handle(session), handle(job),
                 static_cast<int>(remote_id.size()), remote_id.data());
  }
}

} // namespace iqm_study_trace
