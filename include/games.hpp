#pragma once
#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace brians::ipados {

// Paddle, ball and bricks on a 100 x 75 field.
class BricksGame {
public:
    static constexpr float kW = 100.0f, kH = 75.0f, kPaddleY = 70.0f, kPaddleHalf = 8.0f, kBall = 1.2f;
    static constexpr int kCols = 10, kRowsMax = 6;
    BricksGame() { reset(); }
    void reset();
    void launch();
    void set_paddle(float x);
    void step(float dt);

    [[nodiscard]] float paddle() const { return paddle_; }
    [[nodiscard]] float ball_x() const { return bx_; }
    [[nodiscard]] float ball_y() const { return by_; }
    [[nodiscard]] int score() const { return score_; }
    [[nodiscard]] int lives() const { return lives_; }
    [[nodiscard]] int level() const { return level_; }
    [[nodiscard]] bool waiting() const { return waiting_; }
    [[nodiscard]] bool over() const { return lives_ <= 0; }
    [[nodiscard]] bool brick(int col, int row) const { return bricks_[static_cast<size_t>(row * kCols + col)]; }
    [[nodiscard]] int bricks_left() const;
    static constexpr float brick_w() { return kW / kCols; }
    static constexpr float brick_h() { return 4.0f; }
    static constexpr float brick_top() { return 8.0f; }

private:
    void substep(float dt);
    void fill_level();
    void park_ball();
    std::array<bool, kCols * kRowsMax> bricks_{};
    float paddle_ = 50, bx_ = 50, by_ = 60, vx_ = 0, vy_ = 0;
    int score_ = 0, lives_ = 3, level_ = 1;
    bool waiting_ = true;
};

// Slide the board; equal tiles that meet add together.
class TilesGame {
public:
    explicit TilesGame(uint32_t seed = std::random_device{}()) : rng_(seed) { reset(); }
    void reset();
    // dx, dy is one of (-1,0) (1,0) (0,-1) (0,1). False when nothing moved.
    bool slide(int dx, int dy);
    [[nodiscard]] int at(int col, int row) const { return grid_[static_cast<size_t>(row * 4 + col)]; }
    void set_for_test(const std::array<int, 16>& g) { grid_ = g; }
    [[nodiscard]] int score() const { return score_; }
    [[nodiscard]] bool stuck() const;

private:
    void spawn();
    std::array<int, 16> grid_{};
    int score_ = 0;
    std::mt19937 rng_;
};

} // namespace brians::ipados
