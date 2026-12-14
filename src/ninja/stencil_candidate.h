#pragma once
#include <functional>

namespace windninja_row_lab {
bool supports(int n,const int* rows,const int* cols) noexcept;
bool solve(int n,int maxits,const int* rows,const int* cols,const double* a,const double* b,
           double* x,double tolerance,const std::function<void()>& cancel);
}
