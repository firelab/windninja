#pragma once
#include <functional>

namespace windninja_row_lab {
// Layout only. Callers supply n+1 row offsets and rows[n] column indices.
// solve validates the same layout and checks coefficients before iteration.
bool supports(int n,const int* rows,const int* cols) noexcept;
// Called on the solving thread after each completed step with the iteration
// number and relative residual. The caller owns progress across retries.
using IterationCallback = std::function<void(int, double)>;

// Only convergence updates x. Unsupported layouts, iteration exhaustion and
// numerical breakdown return false for retry. Cancellation propagates.
bool solve(int n,int maxits,const int* rows,const int* cols,const double* a,const double* b,
           double* x,double tolerance,const std::function<void()>& cancel,
           const IterationCallback& report = {});
}
