/**
 * SPDX-License-Identifier: Apache-2.0
 */

#include <gtest/gtest.h>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "../../../src/aws-cpp-sdk-core/source/QDMIStudyTrace.h"

namespace {
TEST(QDMIStudyTraceTest, FlushesCompleteLinesAcrossRetries) {
  const std::unique_ptr<std::FILE, int (*)(std::FILE*)> output(std::tmpfile(), &std::fclose);
  ASSERT_NE(output, nullptr);
  constexpr int records = 300;
  std::string expected =
      R"({"event":"curl_easy_perform","start_ns":1,"end_ns":3,"thread":)" + std::to_string(QDMIStudyTrace::Thread()) + ",\"value\":0}\n";
  {
    const QDMIStudyTrace::FlushOnExit request(output.get());
    QDMIStudyTrace::WriteSpan(output.get(), "curl_easy_perform", 1, 3, 0);
    EXPECT_EQ(std::ftell(output.get()), 0);
    for (int i = 0; i < records; ++i) {
      QDMIStudyTrace::FlushOnExit::Write(output.get(), "{\"attempt\":%d}\n", i);
      expected += "{\"attempt\":" + std::to_string(i) + "}\n";
    }
  }
  ASSERT_EQ(std::fseek(output.get(), 0, SEEK_SET), 0);
  std::vector<char> actual(expected.size());
  ASSERT_EQ(std::fread(actual.data(), 1, actual.size(), output.get()), expected.size());
  EXPECT_EQ(std::string(actual.data(), actual.size()), expected);
  EXPECT_EQ(std::fgetc(output.get()), EOF);
}
}  // namespace
