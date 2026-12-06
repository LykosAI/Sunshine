/**
 * @file src/platform/linux/kwingrab.h
 * @brief Declarations for KWin output ordering.
 */
#pragma once

// standard includes
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace kwin {
  /**
   * @brief KWin screencast output name and geometry.
   */
  struct output_parameter_t {
    std::string name;  ///< KWin output name.
    int width = 0;  ///< Output width in pixels.
    int height = 0;  ///< Output height in pixels.
    int pos_x = 0;  ///< Output X position in the compositor layout.
    int pos_y = 0;  ///< Output Y position in the compositor layout.
    std::size_t order = SIZE_MAX;  ///< Position in KDE's output order; set by sort_outputs().
  };

  /**
   * @brief Sort outputs into KDE's output order.
   *
   * Outputs named in `kde_order` come first, in that order; the rest follow. Ties break by
   * position, then by name, so the result does not depend on the input order.
   *
   * @param outputs Outputs to sort; each one's `order` is updated.
   * @param kde_order Output names from `kde_output_order_v1`, primary first.
   */
  void sort_outputs(std::vector<std::shared_ptr<output_parameter_t>> &outputs, const std::vector<std::string> &kde_order);
}  // namespace kwin
