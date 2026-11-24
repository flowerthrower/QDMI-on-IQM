// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string_view>
#include <thread>

namespace iqm_study_trace {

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

class Span {
public:
  explicit Span(const char *event, const void *session = nullptr,
                const void *job = nullptr, std::ptrdiff_t programIndex = -1) noexcept
      : output_(stream()), event_(event), session_(handle(session)),
        job_(handle(job)), programIndex_(programIndex),
        start_(output_ != nullptr ? now() : 0) {}
  Span(const Span&) = delete;
  auto operator=(const Span&) -> Span& = delete;
  ~Span() { finish(); }

  void finish(long long value = 0) noexcept {
    if (output_ != nullptr) {
      const auto end = now();
      std::fprintf(output_,
                   "{\"event\":\"%s\",\"start_ns\":%lld,\"end_ns\":%lld,"
                   "\"thread\":%zu,\"session\":%llu,\"job\":%llu,"
                   "\"program_index\":%td,\"value\":%lld}\n",
                   event_, start_, end,
                   std::hash<std::thread::id>{}(std::this_thread::get_id()),
                   session_, job_, programIndex_, value);
      output_ = nullptr;
    }
  }

private:
  std::FILE* output_;
  const char* event_;
  unsigned long long session_;
  unsigned long long job_;
  std::ptrdiff_t programIndex_;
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
