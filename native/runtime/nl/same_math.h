// Sines and tangents that come out the same, to the last bit, on every computer: two copies in step (step.h) may run on
// other systems, whose math libraries round these differently, and what the port writes into the game's memory must not
// differ. Plain double arithmetic only (the program is built with -ffp-contract=off).
#pragma once
namespace SameMath {
inline double Sin(double x) {   // any angle of a few turns
    constexpr double Turn = 6.283185307179586476925;
    x -= Turn * static_cast<double>(static_cast<long long>(x / Turn));
    if (x > Turn / 2) x -= Turn;
    if (x < -Turn / 2) x += Turn;
    const double q = x * x;
    double term = x, sum = x;
    for (int n = 1; n < 14; ++n) {
        term *= -q / static_cast<double>((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}
inline double Tan(double x) { return Sin(x) / Sin(x + 1.570796326794896619231); }   // |x| below a quarter turn
inline double Root(double v) {   // the square root of v >= 1
    double r = v;
    for (int n = 0; n < 60; ++n) r = 0.5 * (r + v / r);
    return r;
}
inline double Atan(double x) {
    if (x < 0) return -Atan(-x);
    if (x > 1) return 1.570796326794896619231 - Atan(1 / x);
    double k = 1;
    for (int n = 0; n < 3; ++n) {   // half the angle, three times
        x = x / (1 + Root(1 + x * x));
        k *= 2;
    }
    const double q = x * x;
    double power = x, sum = x;
    for (int n = 1; n < 14; ++n) {
        power *= -q;
        sum += power / static_cast<double>(2 * n + 1);
    }
    return k * sum;
}
/// A field of view (radians) whose tangent is k times that of fov.
inline float Widened(float fov, float k) { return static_cast<float>(2 * Atan(Tan(static_cast<double>(fov) * 0.5) * static_cast<double>(k))); }
}  // namespace SameMath
