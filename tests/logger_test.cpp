#include <gtest/gtest.h>

#include <limits>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "waferguard/logger.hpp"

using namespace waferguard;

TEST(Logger, WritesTypedFields) {
    std::ostringstream out;
    Logger logger(out);
    logger.log(LogLevel::Warning, "test", {{"text", "a"}, {"number", 1.5}, {"flag", true}});
    EXPECT_NE(out.str().find(
                  R"("level":"warning","event":"test","text":"a","number":1.5,"flag":true})"),
              std::string::npos);
}

TEST(Logger, EscapesTextAndNonFiniteNumbers) {
    EXPECT_EQ(json_quote("a\"b\\c\n\x01"), R"("a\"b\\c\n\u0001")");
    EXPECT_EQ(LogField("v", std::numeric_limits<double>::quiet_NaN()).json_value, "null");
    EXPECT_EQ(LogField("v", std::numeric_limits<double>::infinity()).json_value, "null");
}

TEST(Logger, ConcurrentLinesDoNotInterleave) {
    constexpr int kThreads = 8;
    constexpr int kLines = 200;
    std::ostringstream out;
    Logger logger(out);
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&] {
            for (int i = 0; i < kLines; ++i) logger.log(LogLevel::Info, "e", {{"k", "v"}});
        });
    }
    for (auto& t : threads) t.join();

    std::istringstream in(out.str());
    const std::string tail = R"(,"level":"info","event":"e","k":"v"})";
    int count = 0;
    for (std::string line; std::getline(in, line); ++count) {
        ASSERT_EQ(line.rfind("{\"ts\":\"", 0), 0u) << line;
        ASSERT_EQ(line.find(tail), line.size() - tail.size()) << line;
    }
    EXPECT_EQ(count, kThreads * kLines);
}
