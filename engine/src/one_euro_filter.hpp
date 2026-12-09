#pragma once

#include <cmath>

class OneEuroFilter {
public:
    OneEuroFilter(double min_cutoff = 1.2, double beta = 0.04, double d_cutoff = 1.0)
        : min_cutoff_(min_cutoff), beta_(beta), d_cutoff_(d_cutoff) {}

    void reset() { initialized_ = false; }

    double filter(double x, double dt) {
        if (!initialized_) {
            initialized_ = true;
            x_prev_ = x;
            dx_prev_ = 0.0;
            return x;
        }

        if (dt <= 1e-6) dt = 1.0 / 60.0;

        double dx = (x - x_prev_) / dt;
        double edx = low_pass(dx, dx_prev_, alpha(dt, d_cutoff_));
        double cutoff = min_cutoff_ + beta_ * std::abs(edx);
        double result = low_pass(x, x_prev_, alpha(dt, cutoff));

        x_prev_ = result;
        dx_prev_ = edx;
        return result;
    }

private:
    static double alpha(double dt, double cutoff) {
        double tau = 1.0 / (2.0 * M_PI * cutoff);
        return 1.0 / (1.0 + tau / dt);
    }

    static double low_pass(double x, double prev, double a) {
        return a * x + (1.0 - a) * prev;
    }

    double min_cutoff_;
    double beta_;
    double d_cutoff_;
    bool initialized_ = false;
    double x_prev_ = 0.0;
    double dx_prev_ = 0.0;
};
