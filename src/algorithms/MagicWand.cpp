#include "MagicWand.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace MagicWand {
Selection select(const std::vector<double> &values, int width, int height,
                 int seedX, int seedY, double tolerance) {
    if (width <= 0 || height <= 0 || std::size_t(width) * height != values.size() ||
        values.size() > 4 * 1024 * 1024 || seedX < 0 || seedX >= width || seedY < 0 || seedY >= height ||
        !std::isfinite(tolerance) || tolerance < 0)
        throw std::runtime_error("Invalid magic wand input");
    const int seed = seedY * width + seedX;
    const double reference = values[seed];
    if (!std::isfinite(reference)) throw std::runtime_error("Seed intensity is not finite");
    std::vector<unsigned char> mask(values.size(), 0);
    std::vector<int> queue{seed};
    mask[seed] = 1;
    auto visit = [&](int index) {
        if (mask[index]) return;
        const bool accepted = std::isfinite(values[index]) && std::abs(values[index] - reference) <= tolerance;
        mask[index] = accepted ? 1 : 2;
        if (accepted) queue.push_back(index);
    };
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const int index = queue[i], x = index % width, y = index / width;
        if (x > 0) visit(index - 1);
        if (x + 1 < width) visit(index + 1);
        if (y > 0) visit(index - width);
        if (y + 1 < height) visit(index + width);
    }
    Selection result;
    result.pixels = queue.size();
    // 每个格点用四位记录有向边；仅保留选区与背景之间的边，复杂度为 O(像素数)。
    const int stride = width + 1;
    std::vector<unsigned char> edges(std::size_t(stride) * (height + 1), 0);
    auto selected = [&](int x, int y) {
        return x >= 0 && x < width && y >= 0 && y < height && mask[y * width + x] == 1;
    };
    for (int index : queue) {
        const int x = index % width, y = index / width;
        if (!selected(x, y - 1)) edges[y * stride + x] |= 1;             // 向右
        if (!selected(x + 1, y)) edges[y * stride + x + 1] |= 2;         // 向上
        if (!selected(x, y + 1)) edges[(y + 1) * stride + x + 1] |= 4;   // 向左
        if (!selected(x - 1, y)) edges[(y + 1) * stride + x] |= 8;       // 向下
    }
    const int offsets[] = {1, stride, -1, -stride};
    for (int start = 0; start < int(edges.size()); ++start) {
        while (edges[start]) {
            std::vector<std::array<int, 2>> contour;
            int direction = 0;
            while (!(edges[start] & (1 << direction))) ++direction;
            int vertex = start;
            do {
                contour.push_back({vertex % stride, vertex / stride});
                edges[vertex] &= static_cast<unsigned char>(~(1 << direction));
                vertex += offsets[direction];
                if (vertex == start) break;
                bool found = false;
                // 对角接触时优先左转，避免轮廓跨越未选中的像素。
                for (int turn : {1, 0, 3, 2}) {
                    const int next = (direction + turn) % 4;
                    if (edges[vertex] & (1 << next)) { direction = next; found = true; break; }
                }
                if (!found) throw std::runtime_error("Magic wand boundary is not closed");
            } while (true);
            std::vector<std::array<int, 2>> simplified;
            for (std::size_t i = 0; i < contour.size(); ++i) {
                const auto &a = contour[(i + contour.size() - 1) % contour.size()];
                const auto &b = contour[i], &c = contour[(i + 1) % contour.size()];
                if ((b[0] - a[0]) * (c[1] - b[1]) != (b[1] - a[1]) * (c[0] - b[0]))
                    simplified.push_back(b);
            }
            result.contours.push_back(std::move(simplified));
        }
    }
    return result;
}
} // namespace MagicWand
