#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

// Keys: 0-9 . + - * / = % n (change sign) C (clear) \b (delete a digit).
// Multiplication and division bind tighter than addition: 2+3*4= gives 14.
class CalculatorCore {
public:
    void press(char k) {
        if (k == 'C') { *this = CalculatorCore{}; return; }
        if (error_) {
            if ((k < '0' || k > '9') && k != '.') return;
            *this = CalculatorCore{};
        }
        if ((k >= '0' && k <= '9') || k == '.') digit(k);
        else if (k == '\b') { if (typing_) { entry_.pop_back(); if (entry_.empty() || entry_ == "-") entry_ = "0"; } }
        else if (k == 'n') show(-value());
        else if (k == '%') show(value() / 100.0);
        else if (k == '+' || k == '-' || k == '*' || k == '/') op(k);
        else if (k == '=') equals();
    }
    std::string display() const {
        if (error_) return "Error";
        if (typing_) return entry_;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.10g", shown_ == 0.0 ? 0.0 : shown_);
        return buf;
    }
    char pending() const { return fresh_ ? (mul_op_ ? mul_op_ : add_op_) : 0; }

private:
    double value() const { return typing_ ? std::strtod(entry_.c_str(), nullptr) : shown_; }
    void show(double v) {
        typing_ = false;
        shown_ = v;
        fresh_ = false;
        if (!std::isfinite(v)) error_ = true;
    }
    void digit(char k) {
        if (!typing_) { entry_ = "0"; typing_ = true; }
        fresh_ = false;
        if (k == '.' && entry_.find('.') != std::string::npos) return;
        if (entry_.size() >= 15) return;
        if (entry_ == "0" && k != '.') entry_ = k;
        else entry_ += k;
    }
    static double apply(char o, double a, double b) { return o == '+' ? a + b : o == '-' ? a - b : o == '*' ? a * b : a / b; }
    void op(char k) {
        if (fresh_) { // the operator was just pressed: change it
            const double v = shown_;
            if (mul_op_) { mul_op_ = 0; }
            else if (add_op_) { add_op_ = 0; }
            fresh_ = false;
            typing_ = false;
            shown_ = v;
        }
        double v = value();
        if (mul_op_) { v = apply(mul_op_, mul_acc_, v); mul_op_ = 0; }
        if (k == '*' || k == '/') { mul_acc_ = v; mul_op_ = k; }
        else {
            if (add_op_) v = apply(add_op_, add_acc_, v);
            add_acc_ = v;
            add_op_ = k;
        }
        show(v);
        fresh_ = true;
        last_op_ = 0;
    }
    void equals() {
        double v = value();
        if (!mul_op_ && !add_op_) {
            if (last_op_) show(apply(last_op_, v, last_arg_));
            return;
        }
        last_op_ = mul_op_ ? mul_op_ : add_op_;
        last_arg_ = v;
        if (mul_op_) v = apply(mul_op_, mul_acc_, v);
        if (add_op_) v = apply(add_op_, add_acc_, v);
        mul_op_ = add_op_ = 0;
        show(v);
    }

    std::string entry_ = "0";
    double shown_ = 0, add_acc_ = 0, mul_acc_ = 0, last_arg_ = 0;
    char add_op_ = 0, mul_op_ = 0, last_op_ = 0;
    bool typing_ = false, fresh_ = false, error_ = false;
};
