#include "games.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <array>

namespace brians::ipados {

void BricksGame::reset() {
    score_ = 0;
    lives_ = 3;
    level_ = 1;
    paddle_ = kW / 2;
    fill_level();
    park_ball();
}

void BricksGame::fill_level() {
    const int rows = std::min(kRowsMax, 3 + level_);
    for (int i = 0; i < kCols * kRowsMax; ++i) bricks_[static_cast<size_t>(i)] = i < rows * kCols;
}

void BricksGame::park_ball() {
    waiting_ = true;
    vx_ = vy_ = 0;
    bx_ = paddle_;
    by_ = kPaddleY - kBall - 0.1f;
}

void BricksGame::launch() {
    if (!waiting_ || over()) return;
    waiting_ = false;
    const float speed = 42.0f + 5.0f * static_cast<float>(std::min(level_, 8));
    vx_ = speed * 0.45f;
    vy_ = -speed * 0.89f;
}

void BricksGame::set_paddle(float x) {
    if (!std::isfinite(x)) return;
    paddle_ = std::clamp(x, kPaddleHalf, kW - kPaddleHalf);
    if (waiting_) bx_ = paddle_;
}

int BricksGame::bricks_left() const {
    return static_cast<int>(std::count(bricks_.begin(), bricks_.end(), true));
}

void BricksGame::step(float dt) {
    // Small steps so a slow frame cannot carry the ball through a brick.
    dt = std::clamp(dt, 0.0f, 0.1f);
    while (dt > 0 && !waiting_ && !over()) {
        const float h = std::min(dt, 1.0f / 240.0f);
        substep(h);
        dt -= h;
    }
}

void BricksGame::substep(float dt) {
    bx_ += vx_ * dt;
    by_ += vy_ * dt;
    if (bx_ < kBall) { bx_ = kBall; vx_ = std::fabs(vx_); }
    if (bx_ > kW - kBall) { bx_ = kW - kBall; vx_ = -std::fabs(vx_); }
    if (by_ < kBall) { by_ = kBall; vy_ = std::fabs(vy_); }

    if (vy_ > 0 && by_ + kBall >= kPaddleY && by_ < kPaddleY + 1.5f && std::fabs(bx_ - paddle_) <= kPaddleHalf + kBall) {
        const float speed = std::hypot(vx_, vy_);
        const float angle = std::clamp((bx_ - paddle_) / kPaddleHalf, -1.0f, 1.0f) * 1.05f; // up to 60 degrees off vertical
        vx_ = speed * std::sin(angle);
        vy_ = -speed * std::cos(angle);
        by_ = kPaddleY - kBall;
    }
    if (by_ > kH + 2) {
        --lives_;
        park_ball();
        return;
    }

    for (int r = 0; r < kRowsMax; ++r) {
        for (int c = 0; c < kCols; ++c) {
            auto& b = bricks_[static_cast<size_t>(r * kCols + c)];
            if (!b) continue;
            const float x0 = static_cast<float>(c) * brick_w(), y0 = brick_top() + static_cast<float>(r) * brick_h();
            const float nx = std::clamp(bx_, x0, x0 + brick_w()), ny = std::clamp(by_, y0, y0 + brick_h());
            if (std::hypot(bx_ - nx, by_ - ny) > kBall) continue;
            b = false;
            score_ += 10 * level_;
            if (std::fabs(bx_ - nx) > std::fabs(by_ - ny)) vx_ = std::copysign(vx_, bx_ - nx);
            else vy_ = std::copysign(vy_, by_ - ny == 0.0f ? -vy_ : by_ - ny);
            if (bricks_left() == 0) {
                ++level_;
                fill_level();
                park_ball();
            }
            return; // one brick per substep
        }
    }
}

void TilesGame::reset() {
    grid_.fill(0);
    score_ = 0;
    spawn();
    spawn();
}

void TilesGame::spawn() {
    std::vector<size_t> free;
    for (size_t i = 0; i < grid_.size(); ++i) if (grid_[i] == 0) free.push_back(i);
    if (free.empty()) return;
    grid_[free[rng_() % free.size()]] = rng_() % 10 == 0 ? 4 : 2;
}

bool TilesGame::slide(int dx, int dy) {
    if (std::abs(dx) + std::abs(dy) != 1) return false;
    bool moved = false;
    for (int lane = 0; lane < 4; ++lane) {
        std::array<size_t, 4> idx{};
        for (int k = 0; k < 4; ++k) {
            const int along = (dx > 0 || dy > 0) ? 3 - k : k; // k = 0 is the wall being slid toward
            idx[static_cast<size_t>(k)] = static_cast<size_t>(dx != 0 ? lane * 4 + along : along * 4 + lane);
        }
        std::vector<int> out;
        bool can_merge = false;
        for (size_t i : idx) {
            if (grid_[i] == 0) continue;
            if (can_merge && out.back() == grid_[i]) {
                out.back() *= 2;
                score_ += out.back();
                can_merge = false;
            } else {
                out.push_back(grid_[i]);
                can_merge = true;
            }
        }
        out.resize(4, 0);
        for (size_t k = 0; k < 4; ++k) {
            if (grid_[idx[k]] != out[k]) moved = true;
            grid_[idx[k]] = out[k];
        }
    }
    if (moved) spawn();
    return moved;
}

bool TilesGame::stuck() const {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (at(c, r) == 0) return false;
            if (c < 3 && at(c, r) == at(c + 1, r)) return false;
            if (r < 3 && at(c, r) == at(c, r + 1)) return false;
        }
    }
    return true;
}

} // namespace brians::ipados
