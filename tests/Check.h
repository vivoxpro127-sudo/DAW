// A very small test helper: each TEST runs, prints one line, and failures are counted.
#pragma once
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

struct Test { const char* name; std::function<void()> run; };
std::vector<Test>& tests();
extern int failures;
struct AddTest { AddTest(const char* n, std::function<void()> f) { tests().push_back({ n, std::move(f) }); } };
#define JOIN2(a, b) a##b
#define JOIN(a, b) JOIN2(a, b)
#define TEST(name) static void JOIN(test_, __LINE__)(); static AddTest JOIN(add_, __LINE__)(name, JOIN(test_, __LINE__)); static void JOIN(test_, __LINE__)()

template <class... A> void fail(const char* file, int line, const char* f, A... a) { failures++; std::printf("    FAILED %s:%d  ", std::filesystem::path(file).filename().string().c_str(), line); std::printf(f, a...); std::printf("\n"); }
#define CHECK(x) do { if (!(x)) fail(__FILE__, __LINE__, "%s", #x); } while (0)
#define CHECK_NEAR(a, b, tolerance) do { const double a_ = (a), b_ = (b); if (!(std::abs(a_ - b_) <= (tolerance))) fail(__FILE__, __LINE__, "%s is %.6g, expected %.6g within %.3g", #a, a_, b_, (double) (tolerance)); } while (0)
#define CHECK_SAME(a, b) do { const std::string a_ = (a), b_ = (b); if (a_ != b_) fail(__FILE__, __LINE__, "%s is \"%s\", expected \"%s\"", #a, a_.c_str(), b_.c_str()); } while (0)

std::string readText(const std::filesystem::path&);
double toDb(double ratio);
