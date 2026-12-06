/**
 * @file tests/unit/platform/linux/test_kwingrab.cpp
 * @brief Test KWin output ordering.
 */
#ifdef SUNSHINE_BUILD_KWIN
  // test includes
  #include "../../../tests_common.h"

  // standard includes
  #include <algorithm>
  #include <memory>
  #include <string>
  #include <vector>

  // local includes
  #include <src/platform/linux/kwingrab.h>

namespace {
  std::shared_ptr<kwin::output_parameter_t> output(const std::string &name, const int x, const int y) {
    return std::make_shared<kwin::output_parameter_t>(kwin::output_parameter_t {.name = name, .pos_x = x, .pos_y = y});
  }

  std::vector<std::string> names(const std::vector<std::shared_ptr<kwin::output_parameter_t>> &outputs) {
    std::vector<std::string> result;
    for (const auto &o : outputs) {
      result.emplace_back(o->name);
    }
    return result;
  }
}  // namespace

TEST(KwinSortOutputsTest, FollowsKdeOrderOverPosition) {
  // The primary (KDE order 0) sits right of and below the others, which used to sort it later.
  std::vector outputs {output("DP-2", 0, 0), output("HDMI-A-2", 1271, 1137), output("DP-3", 3920, 0)};
  kwin::sort_outputs(outputs, {"HDMI-A-2", "DP-2", "DP-3"});
  EXPECT_EQ(names(outputs), (std::vector<std::string> {"HDMI-A-2", "DP-2", "DP-3"}));
}

TEST(KwinSortOutputsTest, ResultDoesNotDependOnInputOrder) {
  std::vector outputs {output("HDMI-A-2", 1271, 1137), output("DP-2", 0, 0), output("DP-3", 3920, 0), output("Virtual-1", 0, 0), output("Virtual-2", 0, 0)};
  const std::vector<std::string> kde_order {"HDMI-A-2", "DP-2", "DP-3"};
  const std::vector<std::string> expected {"HDMI-A-2", "DP-2", "DP-3", "Virtual-1", "Virtual-2"};

  std::ranges::sort(outputs, {}, [](const auto &o) {
    return o->name;
  });
  do {
    auto sorted = outputs;
    kwin::sort_outputs(sorted, kde_order);
    ASSERT_EQ(names(sorted), expected);
  } while (std::ranges::next_permutation(outputs, {}, [](const auto &o) {
             return o->name;
           }).found);
}

TEST(KwinSortOutputsTest, UnorderedOutputsFollowByPosition) {
  std::vector outputs {output("B", 100, 0), output("A", 0, 50), output("C", 0, 0)};
  kwin::sort_outputs(outputs, {});
  EXPECT_EQ(names(outputs), (std::vector<std::string> {"C", "A", "B"}));
}
#endif
