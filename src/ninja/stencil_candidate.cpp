#include "stencil_candidate.h"
#include <span>
#include <stdexcept>
#include <vector>
#include <cmath>
#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <memory>
#include <omp.h>
#include <set>
#include <string>

namespace windninja_row_lab {
namespace {
struct UnsupportedLayout final {};
struct Input {
    int n,maxits;
    std::span<const int> rows,cols;
    std::span<const double> a,b,x;
};
using Clock = std::chrono::steady_clock;
using V = std::vector<double>;

struct Grid {
    int nx, ny, nz;
    int plane() const { return nx * ny; }
    int size() const { return plane() * nz; }
    std::array<int, 14> offsets() const {
        int p = plane();
        return {0, 1, nx-1, nx, nx+1, p-nx-1, p-nx, p-nx+1, p-1, p, p+1, p+nx-1, p+nx, p+nx+1};
    }
    static Grid from(const Input& f) {
        // Infer the two strides from an interior row, then validate every edge
        // against the inferred offsets when loading the coefficients.
        for (int i = 0; i < f.n; ++i) {
            if (f.rows[i+1] - f.rows[i] != 14) continue;
            int nx = f.cols[f.rows[i]+3]-i;
            int p = f.cols[f.rows[i]+9]-i;
            if (nx < 3 || p % nx || f.n % p || p / nx < 3)
                throw UnsupportedLayout{};
            return {nx,p/nx,f.n/p};
        }
        throw UnsupportedLayout{};
    }
};

struct Operator {
    Grid g;
    int n, pad;
    std::array<int,14> off;
    std::unique_ptr<double[]> a; // direction-major upper triangle
    explicit Operator(Grid grid,bool clear=true)
        :g(grid),n(g.size()),pad(g.plane()+g.nx+1),off(g.offsets()),
         a(std::make_unique_for_overwrite<double[]>((size_t)14*(n+pad))) {
        if(clear) std::fill_n(a.get(),(size_t)14*(n+pad),0.0);
    }
    explicit Operator(const Input& f) : Operator(Grid::from(f),false) {
        for(int k=0;k<14;++k) std::fill_n(dir(k)-pad,pad,0.0);
        int invalid=0;
#pragma omp parallel for schedule(static) reduction(|:invalid)
        for (int i=0; i<n; ++i) {
            int k=0;
            const int ix=i%g.nx, iy=(i/g.nx)%g.ny;
            const bool edge=ix==0 || ix==g.nx-1 || iy==0 || iy==g.ny-1;
            for (int j=f.rows[i]; j<f.rows[i+1]; ++j) {
                int d=f.cols[j]-i;
                while(k<14 && off[k]<d) {
                    dir(k)[i]=0.0;
                    ++k;
                }
                if(k==14 || off[k]!=d || (edge && (std::abs(ix-f.cols[j]%g.nx)>1 ||
                    std::abs(iy-(f.cols[j]/g.nx)%g.ny)>1 ||
                    std::abs(i/g.plane()-f.cols[j]/g.plane())>1))) {
                    invalid=1;
                    break;
                }
                dir(k++)[i]=f.a[j];
            }
            while(k<14) dir(k++)[i]=0.0;
        }
        if(invalid) throw UnsupportedLayout{};
    }
    double* dir(int d) { return a.get()+(size_t)d*(n+pad)+pad; }
    const double* dir(int d) const { return a.get()+(size_t)d*(n+pad)+pad; }
    V padded() const { return V((size_t)n+2*pad); }
    // Split interior and edge work so the compiler can vectorize across rows.
    double apply(const double *x, double *y, bool dot=false) const {
        double pq=0;
        const double *a0=dir(0);
        std::array<const double*,14> upper,lower,coeff,mirror;
        for (int k=1;k<14;++k) {
            upper[k]=x+off[k]; lower[k]=x-off[k]; coeff[k]=dir(k);
            mirror[k]=coeff[k]-off[k];
        }
#pragma omp parallel for simd reduction(+:pq) schedule(static)
        for(int i=0;i<n;++i) {
            double sum=a0[i]*x[i];
#pragma GCC unroll 13
            for(int k=1;k<14;++k)
                sum+=coeff[k][i]*upper[k][i];
#pragma GCC unroll 13
            for(int k=13;k>=1;--k)
                sum+=mirror[k][i]*lower[k][i];
            y[i]=sum;
            if(dot) pq+=sum*x[i];
        }
        return pq;
    }
};

template<class T>
struct RowWaveMixed {
    struct Tile { int y,z; };
    const Operator& a;
    std::unique_ptr<T[]> coeff;
    std::vector<T> work;
    std::vector<T> inverse;
    std::vector<std::vector<Tile>> waves;
    int by,bz;
    RowWaveMixed(const Operator& op,int ysize,int zsize):a(op),
       coeff(std::make_unique_for_overwrite<T[]>((size_t)13*(a.n+a.pad))),work((size_t)a.n+2*a.pad),inverse(a.n),by(ysize),bz(zsize) {
        auto g=a.g;
        int sy=(g.ny+g.nz-2)/by, sz=(g.nz-1)/bz;
        waves.resize(sy+sz+1);
        for(int j=0;j<=sy;++j)
            for(int k=0;k<=sz;++k) waves[j+k].push_back({j*by,k*bz});
#pragma omp parallel for schedule(static)
        for(int i=0;i<a.n;++i) inverse[i]=1./a.dir(0)[i];
#pragma omp parallel for schedule(static)
        for(int d=1;d<14;++d) {
            T *dst=coeff.get()+(size_t)(d-1)*(a.n+a.pad)+a.pad;
            const double *src=a.dir(d);
            std::fill_n(dst-a.pad,a.pad,0.0);
#pragma omp simd
            for(int i=0;i<a.n;++i) dst[i]=src[i]*inverse[i];
        }
    }
    template<bool rev,bool edge>
    void external(const double* __restrict r,T* __restrict z,int row,
                  int dim,const std::array<const T*,14>& c) const {
        const T *inv=inverse.data();
        std::array<const T*,14> x;
        for(int d=2;d<14;++d) x[d]=z+(rev ? a.off[d] : -a.off[d]);
        auto partial=[&](int i) {
            T s=rev ? z[i]*inv[i] : (T)r[i];
#pragma GCC unroll 12
            for(int d=13;d>=2;--d) {
                if constexpr(edge) { if(c[d][i]==0.0) continue; }
                s-=c[d][i]*x[d][i];
            }
            return s;
        };
        z[row]=partial(row);
#pragma omp simd
        for(int i=row+1;i<row+dim-1;++i) z[i]=partial(i);
        z[row+dim-1]=partial(row+dim-1);
    }
    template<bool rev>
    void rows(Tile tile,const double* r,T* z,const std::array<const T*,14>& c) const {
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
                        T v=rev ? z[i]*inverse[i] : (T)r[i];
                        for(int d=13;d>=2;--d) if(c[d][i]!=0.) v-=c[d][i]*z[i+(rev ? a.off[d] : -a.off[d])];
                        z[i]=v;
                    }
                    const T* inv=inverse.data();
                    std::array<const T*,14> x;
                    for(int d=2;d<14;++d) x[d]=z+(rev ? a.off[d] : -a.off[d]);
#pragma omp simd
                    for(int i=row+1;i<row+g.nx-1;++i) {
                        T v=rev ? z[i]*inv[i] : (T)r[i];
#pragma GCC unroll 12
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
    void apply(const double* r,double* out) {
        T* z=work.data()+a.pad;
        std::array<const T*,14> c,ct;
        for(int d=1;d<14;++d) {
            c[d]=coeff.get()+(size_t)(d-1)*(a.n+a.pad)+a.pad;
            ct[d]=c[d]-a.off[d];
        }
#pragma omp parallel
        {
            for(const auto& wave:waves) {
#pragma omp for schedule(static)
                for(int j=0;j<(int)wave.size();++j) rows<false>(wave[j],r,z,ct);
            }
            for(int w=(int)waves.size()-1;w>=0;--w) {
                const auto& wave=waves[w];
#pragma omp for schedule(static)
                for(int j=0;j<(int)wave.size();++j) rows<true>(wave[j],r,z,c);
            }
#pragma omp for simd schedule(static)
            for(int i=0;i<a.n;++i) out[i]=z[i];
        }
    }
};

template<class Prec>
int cg(const Input& f,const Operator& a,Prec& m,V& solution,double tol,const std::function<void()>& cancel) {
    auto pp=a.padded(),xx=a.padded(),zz=a.padded();
    double *p=pp.data()+a.pad,*x=xx.data()+a.pad,*z=zz.data()+a.pad;
    const int n=f.n;
    V r(n),q(n);
    std::copy(f.x.begin(),f.x.end(),x);
    a.apply(x,r.data());
    double bb=0,rr=0;
#pragma omp parallel for simd reduction(+:bb,rr) schedule(static)
    for(int i=0;i<n;++i) {
        bb+=f.b[i]*f.b[i];
        r[i]=f.b[i]-r[i];
        rr+=r[i]*r[i];
    }
    double target=tol*tol*(bb>0 ? bb : 1);
    double prev=1;
    int k=0;
    while(rr>target && k<f.maxits) {
        cancel();
        m.apply(r.data(),z);
        double rho=0;
#pragma omp parallel for simd reduction(+:rho) schedule(static)
        for(int i=0;i<n;++i) rho+=r[i]*z[i];
        if(!(rho>0)) throw std::runtime_error("Nonpositive preconditioned dot");
        const double beta=k>0 ? rho/prev : 0.;
#pragma omp parallel for simd schedule(static)
        for(int i=0;i<n;++i) p[i]=z[i]+beta*p[i];
        const double pq=a.apply(p,q.data(),true);
        if(!(pq>0)) throw std::runtime_error("Nonpositive curvature");
        const double alpha=rho/pq;
        rr=0;
#pragma omp parallel for simd reduction(+:rr) schedule(static)
        for(int i=0;i<n;++i) {
            x[i]+=alpha*p[i];
            r[i]-=alpha*q[i];
            rr+=r[i]*r[i];
        }
        prev=rho;
        ++k;
    }
    if(!std::isfinite(rr) || rr>target) throw std::runtime_error("Structured CG residual failed");
    solution.assign(x,x+n);
    return k;
}


} // namespace

bool supports(int n,const int* rows,const int* cols) noexcept {
    if(n<=0 || !rows || !cols) return false;
    int nx=0,p=0;
    for(int i=0;i<n;++i) {
        if(rows[i+1]-rows[i]!=14) continue;
        nx=cols[rows[i]+3]-i;
        p=cols[rows[i]+9]-i;
        break;
    }
    if(nx<3 || p<=0 || p%nx || n%p || p/nx<3) return false;
    const Grid g{nx,p/nx,n/p};
    const auto off=g.offsets();
    for(int i=0;i<n;++i) {
        int k=0;
        const int ix=i%nx,iy=(i/nx)%g.ny;
        const bool edge=ix==0 || ix==nx-1 || iy==0 || iy==g.ny-1;
        for(int j=rows[i];j<rows[i+1];++j) {
            const int d=cols[j]-i;
            while(k<14 && off[k]<d) ++k;
            if(k==14 || off[k]!=d || (edge &&
                (std::abs(ix-cols[j]%nx)>1 || std::abs(iy-(cols[j]/nx)%g.ny)>1 ||
                 std::abs(i/p-cols[j]/p)>1))) return false;
            ++k;
        }
    }
    return true;
}

bool solve(int n,int maxits,const int* rows,const int* cols,const double* a,const double* b,
           double* x,double tolerance,const std::function<void()>& cancel) {
    try {
    Input f{n,maxits,{rows,(size_t)n+1},{cols,(size_t)rows[n]},
            {a,(size_t)rows[n]},{b,(size_t)n},{x,(size_t)n}};
    Operator op(f);
    // Accumulate CG and apply the original operator in double precision,
    // while the preconditioner's coefficients and temporary work use float.
    RowWaveMixed<float> precond(op,8,1);
    V solution;
    const int iterations=cg(f,op,precond,solution,tolerance,cancel);
    if(iterations>=maxits) return false;
    std::copy_n(solution.data(),n,x);
    return true;
    } catch(const UnsupportedLayout&) {
        return false;
    }
}
}
