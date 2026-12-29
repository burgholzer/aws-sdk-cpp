/**
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <aws/core/VersionConfig.h>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <thread>

namespace QDMIStudyTrace {
inline auto Now() noexcept -> long long {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline auto Thread() noexcept -> size_t { return std::hash<std::thread::id>{}(std::this_thread::get_id()); }

inline auto Stream() noexcept -> std::FILE* {
  static std::FILE* file = []() -> std::FILE* {
    const char* path = std::getenv("QDMI_STUDY_AWS_SDK_TRACE");
    std::FILE* output = path && *path ? std::fopen(path, "a") : nullptr;
    if (output) {
      std::setvbuf(output, nullptr, _IOLBF, BUFSIZ);
      const auto now = Now();
      std::fprintf(output,
                   "{\"event\":\"aws_sdk_trace_version\",\"build\":\"aws-sdk-cpp/" AWS_SDK_VERSION_STRING " curl timing v3\","
                   "\"value\":1,\"start_ns\":%lld,\"end_ns\":%lld,\"thread\":%zu}\n",
                   now, now, Thread());
    }
    return output;
  }();
  return file;
}

// Keep complete lines together even if independent SDK copies append to the same file.
class FlushOnExit {
 public:
  explicit FlushOnExit(std::FILE* output = Stream()) noexcept : m_previous(Current()), m_output(output) { Current() = this; }
  FlushOnExit(const FlushOnExit&) = delete;
  auto operator=(const FlushOnExit&) -> FlushOnExit& = delete;
  ~FlushOnExit() {
    Flush();
    Current() = m_previous;
  }

  template <typename... Args>
  static void Write(std::FILE* output, const char* format, Args... args) noexcept {
    const auto* batch = Current();
    if (batch && batch->m_output == output) {
      const auto remaining = batch->m_buffer.size() - batch->m_size;
      const int length = std::snprintf(batch->m_buffer.data() + batch->m_size, remaining, format, args...);
      const auto bytes = static_cast<size_t>(length);
      if (length >= 0 && bytes < remaining) {
        batch->m_size += bytes;
        return;
      }
      // A retry can exceed the batch. Publish the preceding lines before writing this one.
      batch->Flush();
    }
    std::fprintf(output, format, args...);
  }

 private:
  static auto Current() noexcept -> const FlushOnExit*& {
    static thread_local const FlushOnExit* current = nullptr;
    return current;
  }

  void Flush() const noexcept {
    if (m_size != 0) {
      std::fwrite(m_buffer.data(), 1, m_size, m_output);
      m_size = 0;
    }
  }

  const FlushOnExit* const m_previous;
  std::FILE* const m_output;
  static constexpr size_t CAPACITY = 2048;
  mutable std::array<char, CAPACITY> m_buffer;
  mutable size_t m_size = 0;
};

inline void WriteSpan(std::FILE* output, const char* event, long long start, long long end, long long value) noexcept {
  FlushOnExit::Write(output, "{\"event\":\"%s\",\"start_ns\":%lld,\"end_ns\":%lld,\"thread\":%zu,\"value\":%lld}\n", event, start, end,
                     Thread(), value);
}

class Span {
 public:
  explicit Span(const char* event, long long initialValue = 0) noexcept
      : m_value(initialValue), m_output(Stream()), m_event(event), m_start(m_output ? Now() : 0) {}
  Span(const Span&) = delete;
  auto operator=(const Span&) -> Span& = delete;
  ~Span() {
    if (m_output) {
      WriteSpan(m_output, m_event, m_start, Now(), m_value);
    }
  }

  void SetValue(long long result) noexcept { m_value = result; }

 private:
  long long m_value;
  std::FILE* m_output;
  const char* m_event;
  long long m_start;
};
}  // namespace QDMIStudyTrace
