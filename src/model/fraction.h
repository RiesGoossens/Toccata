#pragma once
#include <compare>
#include <cstdint>
#include <numeric>

namespace toccata {

// Exact musical time, measured in whole notes. A quarter note is 1/4.
class Fraction {
public:
    constexpr Fraction(int64_t num = 0, int64_t den = 1) : m_num(num), m_den(den)
    {
        if (m_den < 0) {
            m_num = -m_num;
            m_den = -m_den;
        }
        const int64_t g = std::gcd(m_num, m_den);
        if (g > 1) {
            m_num /= g;
            m_den /= g;
        }
    }

    constexpr int64_t num() const { return m_num; }
    constexpr int64_t den() const { return m_den; }
    constexpr double toDouble() const { return double(m_num) / double(m_den); }
    constexpr bool isMultipleOf(Fraction unit) const { return (*this / unit).m_den == 1; }

    friend constexpr Fraction operator+(Fraction a, Fraction b)
    {
        return {a.m_num * b.m_den + b.m_num * a.m_den, a.m_den * b.m_den};
    }
    friend constexpr Fraction operator-(Fraction a, Fraction b)
    {
        return {a.m_num * b.m_den - b.m_num * a.m_den, a.m_den * b.m_den};
    }
    friend constexpr Fraction operator*(Fraction a, Fraction b)
    {
        return {a.m_num * b.m_num, a.m_den * b.m_den};
    }
    friend constexpr Fraction operator/(Fraction a, Fraction b)
    {
        return {a.m_num * b.m_den, a.m_den * b.m_num};
    }
    constexpr Fraction& operator+=(Fraction o) { return *this = *this + o; }
    constexpr Fraction& operator-=(Fraction o) { return *this = *this - o; }

    friend constexpr bool operator==(Fraction, Fraction) = default;
    friend constexpr std::strong_ordering operator<=>(Fraction a, Fraction b)
    {
        return a.m_num * b.m_den <=> b.m_num * a.m_den;
    }

private:
    int64_t m_num;
    int64_t m_den;
};

} // namespace toccata
