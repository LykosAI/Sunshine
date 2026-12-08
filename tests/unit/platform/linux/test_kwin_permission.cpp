/**
 * @file tests/unit/platform/linux/test_kwin_permission.cpp
 * @brief Test which KWin permission desktop files grant Sunshine its Wayland interfaces.
 */
#ifdef SUNSHINE_BUILD_WAYLAND

  // standard includes
  #include <filesystem>
  #include <fstream>
  #include <string>

  // lib includes
  #include <gtest/gtest.h>

  // local includes
  #include "src/platform/linux/kwin_permission.h"

namespace {
  class KWinPermissionTest: public ::testing::Test {
  protected:
    void SetUp() override {
      dir = std::filesystem::temp_directory_path() / (std::string {"sunshine-kwin-permission-"} + ::testing::UnitTest::GetInstance()->current_test_info()->name());
      std::filesystem::create_directories(dir);
    }

    void TearDown() override {
      std::filesystem::remove_all(dir);
    }

    std::filesystem::path write(const std::string &exec, const std::string &interfaces) {
      const auto path = dir / "dev.lizardbyte.app.Sunshine.kwin1.desktop";
      std::ofstream file(path);
      file << "[Desktop Entry]\nExec=" << exec << "\nX-KDE-Wayland-Interfaces=" << interfaces << "\nType=Application\n";
      return path;
    }

    std::filesystem::path dir;
  };
}  // namespace

TEST_F(KWinPermissionTest, GrantsWhenEveryInterfaceIsListedForThisExecutable) {
  EXPECT_TRUE(kwin::desktop_file_grants(write("/opt/sunshine", "org_kde_kwin_fake_input,zkde_screencast_unstable_v1"), "/opt/sunshine"));
}

TEST_F(KWinPermissionTest, RejectsAFileWrittenBeforeFakeInputWasListed) {
  EXPECT_FALSE(kwin::desktop_file_grants(write("/opt/sunshine", "zkde_screencast_unstable_v1"), "/opt/sunshine"));
}

TEST_F(KWinPermissionTest, RejectsAnotherExecutable) {
  EXPECT_FALSE(kwin::desktop_file_grants(write("/usr/bin/sunshine", std::string {kwin::wayland_interfaces}), "/opt/sunshine"));
}

#endif
