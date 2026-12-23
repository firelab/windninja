#include "stencil_candidate.h"
#include <span>
#include <limits>
#include <optional>
#include <vector>
#include <cmath>
#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>

namespace windninja_row_lab {
namespace {
struct InvalidCoefficient final {};
struct Input {
    int n,maxits;
    std::span<const int> rows,cols;
    std::span<const double> a,b,x;
};
using V = std::vector<double>;

struct Grid {
    int nx, ny, nz;
    int plane() const { return nx * ny; }
    int size() const { return plane() * nz; }
    std::array<int, 14> offsets() const {
        int p = plane();
        return {0, 1, nx-1, nx, nx+1, p-nx-1, p-nx, p-nx+1, p-1, p, p+1, p+nx-1, p+nx, p+nx+1};
    }
};

// Validate offsets before using them to index columns. A full interior row
// supplies the two strides, but every row must contain its own diagonal.
std::optional<Grid> validatedGrid(int n, const int* rows, const int* cols) noexcept {
  if (n <= 0 || !rows || !cols || rows[0] != 0)
    return std::nullopt;

  int full = -1;
  for (int i = 0; i < n; ++i) {
    if (rows[i + 1] <= rows[i] || rows[i + 1] - rows[i] > 14)
      return std::nullopt;
    if (full < 0 && rows[i + 1] - rows[i] == 14)
      full = i;
  }
  if (full < 0)
    return std::nullopt;

  const int nextRow = cols[rows[full] + 3];
  const int above = cols[rows[full] + 9];
  if (nextRow <= full || above <= full || nextRow >= n || above >= n)
    return std::nullopt;
  const int nx = nextRow - full, plane = above - full;
  if (nx < 3 || plane % nx || plane / nx < 3 || n % plane)
    return std::nullopt;
  // Padded stencil indices, including i + offset, must fit in int.
  if (plane >= (std::numeric_limits<int>::max() - n) - nx)
    return std::nullopt;

  const Grid g{nx, plane / nx, n / plane};
  const auto offsets = g.offsets();
  for (int i = 0; i < n; ++i) {
    if (cols[rows[i]] != i)
      return std::nullopt;
    const int x = i % nx, y = (i % plane) / nx;
    const bool edge = x == 0 || x == nx - 1 || y == 0 || y == g.ny - 1;
    int k = 1;
    for (int j = rows[i] + 1; j < rows[i + 1]; ++j) {
      const int col = cols[j];
      if (col <= cols[j - 1] || col >= n)
        return std::nullopt;
      while (k < 14 && offsets[k] < col - i)
        ++k;
      if (k == 14 || offsets[k] != col - i)
        return std::nullopt;
      if (edge && (std::abs(x - col % nx) > 1 ||
                   std::abs(y - (col % plane) / nx) > 1 ||
                   col / plane - i / plane > 1))
        return std::nullopt;
    }
  }
  return g;
}

struct Operator {
    Grid g;
    int n, pad;
    std::array<int,14> off;
    std::unique_ptr<double[]> a; // direction-major upper triangle
    explicit Operator(Grid grid,bool clear=true)
        :g(grid),n(g.size()),pad(g.plane()+g.nx+1),off(g.offsets()),
         a(std::make_unique_for_overwrite<double[]>((std::size_t)14*(n+pad))) {
        if(clear) std::fill_n(a.get(),(std::size_t)14*(n+pad),0.0);
    }
    Operator(Grid grid, const Input& f) : Operator(grid, false) {
        for(int k=0;k<14;++k) std::fill_n(dir(k)-pad,pad,0.0);
        int invalid=0;
#ifdef _OPENMP
#pragma omp parallel for schedule(static) reduction(|:invalid)
#endif
        for (int i=0; i<n; ++i) {
            int k=0;
            for (int j = f.rows[i]; j < f.rows[i+1]; ++j) {
                const int d = f.cols[j] - i;
                while (off[k] < d)
                    dir(k++)[i] = 0.0;
                if (!std::isfinite(f.a[j]) || (d == 0 && f.a[j] <= 0))
                    invalid = 1;
                dir(k++)[i] = f.a[j];
            }
            while(k<14) dir(k++)[i]=0.0;
        }
        if(invalid) throw InvalidCoefficient{};
    }
    double* dir(int d) { return a.get()+(std::size_t)d*(n+pad)+pad; }
    const double* dir(int d) const { return a.get()+(std::size_t)d*(n+pad)+pad; }
    V padded() const { return V((std::size_t)n+2*pad); }
    // Split interior and edge work so the compiler can vectorize across rows.
    double apply(const double *x, double *y, bool dot=false) const {
        double pq=0;
        const double *a0=dir(0);
        std::array<const double*,14> upper,lower,coeff,mirror;
        for (int k=1;k<14;++k) {
            upper[k]=x+off[k]; lower[k]=x-off[k]; coeff[k]=dir(k);
            mirror[k]=coeff[k]-off[k];
        }
#if defined(_OPENMP) && _OPENMP >= 201307
#pragma omp parallel for simd reduction(+:pq) schedule(static)
#elif defined(_OPENMP)
#pragma omp parallel for reduction(+:pq) schedule(static)
#endif
        for(int i=0;i<n;++i) {
            double sum=a0[i]*x[i];
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 8
#pragma GCC unroll 13
#endif
            for(int k=1;k<14;++k)
                sum+=coeff[k][i]*upper[k][i];
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 8
#pragma GCC unroll 13
#endif
            for(int k=13;k>=1;--k)
                sum+=mirror[k][i]*lower[k][i];
            y[i]=sum;
            if(dot) pq+=sum*x[i];
        }
        return pq;
    }
};

struct WavefrontSSOR {
    struct Tile { int y,z; };
    const Operator& a;
    std::unique_ptr<double[]> coeff;
    V inverse;
    std::vector<std::vector<Tile>> waves;
    int by,bz;
    WavefrontSSOR(const Operator& op, int ysize, int zsize)
        : a(op), coeff(std::make_unique_for_overwrite<double[]>(
                     std::size_t{13} * (a.n + a.pad))),
          inverse(a.n), by(ysize), bz(zsize) {
        auto g=a.g;
        int sy=(g.ny+g.nz-2)/by, sz=(g.nz-1)/bz;
        waves.resize(sy+sz+1);
        for(int j=0;j<=sy;++j)
            for(int k=0;k<=sz;++k) waves[j+k].push_back({j*by,k*bz});
        int invalid = 0;
#ifdef _OPENMP
#pragma omp parallel for schedule(static) reduction(|:invalid)
#endif
        for (int i = 0; i < a.n; ++i) {
            const double inv = 1.0 / a.dir(0)[i];
            if (!std::isfinite(inv) || inv == 0)
                invalid = 1;
            else
                inverse[i] = inv;
        }
        if (invalid) throw InvalidCoefficient{};
#ifdef _OPENMP
#pragma omp parallel for schedule(static) reduction(|:invalid)
#endif
        for(int d=1;d<14;++d) {
            double *dst=coeff.get()+(std::size_t)(d-1)*(a.n+a.pad)+a.pad;
            const double *src=a.dir(d);
            std::fill_n(dst-a.pad,a.pad,0.0);
#if defined(_OPENMP) && _OPENMP >= 201307
#pragma omp simd reduction(|:invalid)
#endif
            for (int i = 0; i < a.n; ++i) {
                const double scaled = src[i] * inverse[i];
                if (!std::isfinite(scaled) || (scaled == 0 && src[i] != 0))
                    invalid = 1;
                else
                    dst[i] = scaled;
            }
        }
        if (invalid) throw InvalidCoefficient{};
    }

    template<bool rev,bool edge>
    void external(const double* r,double* z,int row,
                  int dim,const std::array<const double*,14>& c) const {
        const double *inv=inverse.data();
        std::array<const double*,14> x;
        for(int d=2;d<14;++d) x[d]=z+(rev ? a.off[d] : -a.off[d]);
        auto partial=[&](int i) {
            double s=rev ? z[i]*inv[i] : r[i];
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 8
#pragma GCC unroll 12
#endif
            for(int d=13;d>=2;--d) {
                if constexpr(edge) { if(c[d][i]==0.0) continue; }
                s-=c[d][i]*x[d][i];
            }
            return s;
        };
        z[row]=partial(row);
#if defined(_OPENMP) && _OPENMP >= 201307
#pragma omp simd
#endif
        for(int i=row+1;i<row+dim-1;++i) z[i]=partial(i);
        z[row+dim-1]=partial(row+dim-1);
    }
    template<bool rev>
    void rows(Tile tile,const double* r,double* z,const std::array<const double*,14>& c) const {
        auto g=a.g;
        int endZ=std::min(g.nz,tile.z+bz);
        for(int k=tile.z;k<endZ;++k) {
            int layer=rev ? endZ-1-(k-tile.z) : k;
            int firstY=std::max(0,tile.y-layer),endY=std::min(g.ny,tile.y+by-layer);
            for(int j=firstY;j<endY;++j) {
                int y=rev ? endY-1-(j-firstY) : j;
                int row=layer*g.plane()+y*g.nx;
                if(y>0 && y<g.ny-1) {
                    // Handle endpoints separately to avoid horizontal wrap.
                    for(int i : {row,row+g.nx-1}) {
                        double v=rev ? z[i]*inverse[i] : r[i];
                        for(int d=13;d>=2;--d) if(c[d][i]!=0.) v-=c[d][i]*z[i+(rev ? a.off[d] : -a.off[d])];
                        z[i]=v;
                    }
                    const double* inv=inverse.data();
                    std::array<const double*,14> x;
                    for(int d=2;d<14;++d) x[d]=z+(rev ? a.off[d] : -a.off[d]);
#if defined(_OPENMP) && _OPENMP >= 201307
#pragma omp simd
#endif
                    for(int i=row+1;i<row+g.nx-1;++i) {
                        double v=rev ? z[i]*inv[i] : r[i];
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 8
#pragma GCC unroll 12
#endif
                        for(int d=13;d>=2;--d) v-=c[d][i]*x[d][i];
                        z[i]=v;
                    }
                } else external<rev,true>(r,z,row,g.nx,c);
                if constexpr(rev)
                    for(int i=row+g.nx-2;i>=row;--i) z[i]-=c[1][i]*z[i+1];
                else
                    for(int i=row+1;i<row+g.nx;++i) z[i]-=c[1][i]*z[i-1];
            }
        }
    }
    // Both sweeps use CG's padded double vector directly. The zero halo
    // remains untouched across iterations.
    void apply(const double* r, double* z) const {
        std::array<const double*,14> c,ct;
        for(int d=1;d<14;++d) {
            c[d]=coeff.get()+(std::size_t)(d-1)*(a.n+a.pad)+a.pad;
            ct[d]=c[d]-a.off[d];
        }
#ifdef _OPENMP
#pragma omp parallel
#endif
        {
            for(const auto& wave:waves) {
#ifdef _OPENMP
#pragma omp for schedule(static)
#endif
                for(int j=0;j<(int)wave.size();++j) rows<false>(wave[j],r,z,ct);
            }
            for(int w=(int)waves.size()-1;w>=0;--w) {
                const auto& wave=waves[w];
#ifdef _OPENMP
#pragma omp for schedule(static)
#endif
                for(int j=0;j<(int)wave.size();++j) rows<true>(wave[j],r,z,c);
            }
        }
    }
};

bool cg(const Input& f, const Operator& a, const WavefrontSSOR& m, double* solution,
        double tol, const std::function<void()>& cancel,
        const IterationCallback& report) {
    auto pp=a.padded(),xx=a.padded(),zz=a.padded();
    double *p=pp.data()+a.pad,*x=xx.data()+a.pad,*z=zz.data()+a.pad;
    const int n=f.n;
    V r(n),q(n);
    std::copy(f.x.begin(),f.x.end(),x);
    a.apply(x,r.data());
    double bb=0,rr=0;
    // Distinguish exact zero from a squared norm that underflowed.
    int nonzeroRhs = 0, nonzeroResidual = 0;
#if defined(_OPENMP) && _OPENMP >= 201307
#pragma omp parallel for simd reduction(+:bb,rr) reduction(|:nonzeroRhs,nonzeroResidual) schedule(static)
#elif defined(_OPENMP)
#pragma omp parallel for reduction(+:bb,rr) reduction(|:nonzeroRhs,nonzeroResidual) schedule(static)
#endif
    for(int i=0;i<n;++i) {
        nonzeroRhs |= f.b[i] != 0;
        bb+=f.b[i]*f.b[i];
        r[i]=f.b[i]-r[i];
        rr+=r[i]*r[i];
        nonzeroResidual |= r[i] != 0;
    }
    const double target=tol*tol*(bb>0 ? bb : 1);
    // Underflow of a nonzero RHS norm must not select the zero-RHS rule.
    if ((bb == 0 && nonzeroRhs) || !std::isfinite(bb) ||
        !std::isfinite(target) || !std::isfinite(rr))
        return false;
    double prev=1;
    int k=0;
    while(rr>target && k<f.maxits) {
        cancel();
        m.apply(r.data(),z);
        double rho=0;
#if defined(_OPENMP) && _OPENMP >= 201307
#pragma omp parallel for simd reduction(+:rho) schedule(static)
#elif defined(_OPENMP)
#pragma omp parallel for reduction(+:rho) schedule(static)
#endif
        for(int i=0;i<n;++i) rho+=r[i]*z[i];
        if (!std::isfinite(rho) || rho <= 0) return false;
        const double beta=k>0 ? rho/prev : 0.;
        if (!std::isfinite(beta)) return false;
#if defined(_OPENMP) && _OPENMP >= 201307
#pragma omp parallel for simd schedule(static)
#elif defined(_OPENMP)
#pragma omp parallel for schedule(static)
#endif
        for(int i=0;i<n;++i) p[i]=z[i]+beta*p[i];
        const double pq=a.apply(p,q.data(),true);
        if (!std::isfinite(pq) || pq <= 0) return false;
        const double alpha=rho/pq;
        if (!std::isfinite(alpha)) return false;
        rr=0;
        nonzeroResidual = 0;
#if defined(_OPENMP) && _OPENMP >= 201307
#pragma omp parallel for simd reduction(+:rr) reduction(|:nonzeroResidual) schedule(static)
#elif defined(_OPENMP)
#pragma omp parallel for reduction(+:rr) reduction(|:nonzeroResidual) schedule(static)
#endif
        for(int i=0;i<n;++i) {
            x[i]+=alpha*p[i];
            r[i]-=alpha*q[i];
            rr+=r[i]*r[i];
            nonzeroResidual |= r[i] != 0;
        }
        if (!std::isfinite(rr)) return false;
        prev=rho;
        ++k;
        if (report)
            report(k, std::sqrt(rr) / (bb > 0 ? std::sqrt(bb) : 1.0));
    }
    // The last permitted step can converge. Keep the original guess for
    // legacy CG unless the residual meets the stopping criterion.
    if (rr > target || (rr == 0 && nonzeroResidual)) return false;
    std::copy_n(x, n, solution);
    return true;
}


} // namespace

bool supports(int n,const int* rows,const int* cols) noexcept {
    return validatedGrid(n, rows, cols).has_value();
}

bool solve(int n,int maxits,const int* rows,const int* cols,const double* a,const double* b,
           double* x,double tolerance,const std::function<void()>& cancel,
           const IterationCallback& report) {
    if (!a || !b || !x || maxits < 0 || !std::isfinite(tolerance) || tolerance < 0)
        return false;
    const auto grid = validatedGrid(n, rows, cols);
    if (!grid) return false;
    try {
        const auto count = static_cast<std::size_t>(n);
        const auto nnz = static_cast<std::size_t>(rows[n]);
        Input f{n, maxits, {rows, count + 1}, {cols, nnz},
                {a, nnz}, {b, count}, {x, count}};
        Operator op(*grid, f);
        WavefrontSSOR precond(op, 8, 1);
        return cg(f, op, precond, x, tolerance, cancel, report);
    } catch (const InvalidCoefficient&) {
        return false;
    }
}
}
