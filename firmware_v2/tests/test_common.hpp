#ifndef TEST_COMMON_HPP
#define TEST_COMMON_HPP

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(expr)                                                            \
  do                                                                           \
  {                                                                            \
    if (!(expr))                                                               \
    {                                                                          \
      std::fprintf(stderr, "FAIL: %s (%s:%d)\n", #expr, __FILE__, __LINE__);   \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

#define CHECK_NEAR(actual, expected, eps)                                      \
  do                                                                           \
  {                                                                          \
    const float a_ = (actual);                                                 \
    const float e_ = (expected);                                               \
    if (!std::isfinite(a_) || std::fabsf(a_ - e_) > (eps))                     \
    {                                                                          \
      std::fprintf(stderr,                                                     \
                   "FAIL: %s == %.6f, expected %.6f +/- %.6f (%s:%d)\n",       \
                   #actual, static_cast<double>(a_), static_cast<double>(e_),  \
                   static_cast<double>(eps), __FILE__, __LINE__);              \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

#define CHECK_STR_EQ(actual, expected)                                         \
  do                                                                           \
  {                                                                          \
    const char* a_ = (actual);                                                 \
    const char* e_ = (expected);                                               \
    if (a_ == nullptr || e_ == nullptr || std::strcmp(a_, e_) != 0)            \
    {                                                                          \
      std::fprintf(stderr, "FAIL: '%s' != '%s' (%s:%d)\n",                     \
                   a_ ? a_ : "(null)", e_ ? e_ : "(null)", __FILE__,           \
                   __LINE__);                                                  \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

#endif /* TEST_COMMON_HPP */
