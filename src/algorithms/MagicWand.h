#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace MagicWand {
struct Selection {
    std::size_t pixels = 0;
    // 像素格边界坐标，像素中心 (x,y) 对应方格 [x,x+1]×[y,y+1]。
    // 外轮廓逆时针、孔洞顺时针，避免把孔洞面积也算入选区。
    std::vector<std::vector<std::array<int, 2>>> contours;
};
Selection select(const std::vector<double> &values, int width, int height,
                 int seedX, int seedY, double tolerance);
} // namespace MagicWand
