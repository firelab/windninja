#include "stencil_candidate.h"

#include <boost/test/unit_test.hpp>
#include <cmath>
#include <vector>

#ifdef _OPENMP
#include <omp.h>
#endif

namespace {
struct Matrix {
    int n;
    std::vector<int> rows, cols;
    std::vector<double> values;
};

Matrix makeStencil(bool addUnsupportedEdge=false) {
    constexpr int nx=5, ny=5, nz=5;
    constexpr int n=nx*ny*nz, plane=nx*ny;
    Matrix m{n,std::vector<int>(n+1),{}, {}};
    for(int i=0;i<n;++i) {
        m.rows[i]=static_cast<int>(m.cols.size());
        const int x=i%nx, y=(i/nx)%ny, z=i/plane;
        std::vector<int> neighbors;
        for(int j=i;j<n;++j) {
            if(std::abs(j%nx-x)>1 || std::abs((j/nx)%ny-y)>1 ||
               std::abs(j/plane-z)>1) continue;
            if(j==i) continue;
            neighbors.push_back(j);
        }
        m.cols.push_back(i);
        m.values.push_back(2.0+0.01*neighbors.size());
        for(int j:neighbors) {
            m.cols.push_back(j);
            m.values.push_back(-0.01);
        }
        if(addUnsupportedEdge && i==0) {
            m.cols.push_back(n-1);
            m.values.push_back(-0.01);
        }
    }
    m.rows[n]=static_cast<int>(m.cols.size());
    return m;
}

std::vector<double> multiply(const Matrix& m,const std::vector<double>& x) {
    std::vector<double> y(m.n,0.);
    for(int i=0;i<m.n;++i) {
        for(int j=m.rows[i];j<m.rows[i+1];++j) {
            const int col=m.cols[j];
            y[i]+=m.values[j]*x[col];
            if(col!=i) y[col]+=m.values[j]*x[i];
        }
    }
    return y;
}
}

BOOST_AUTO_TEST_SUITE(stencil_candidate)

BOOST_AUTO_TEST_CASE(accepts_structured_upper_csr) {
    const auto m=makeStencil();
    BOOST_CHECK(windninja_row_lab::supports(m.n,m.rows.data(),m.cols.data()));
}

BOOST_AUTO_TEST_CASE(rejects_unsupported_edge_without_changing_solution) {
    const auto m=makeStencil(true);
    BOOST_CHECK(!windninja_row_lab::supports(m.n,m.rows.data(),m.cols.data()));

    std::vector<double> rhs(m.n,1.0), x(m.n,0.25);
    const auto original=x;
    BOOST_CHECK(!windninja_row_lab::solve(m.n,100,m.rows.data(),m.cols.data(),
                                          m.values.data(),rhs.data(),x.data(),1e-8,[]{}));
    BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(),x.end(),original.begin(),original.end());
}

BOOST_AUTO_TEST_CASE(structured_solver_meets_residual_and_solution_checks) {
#ifdef _OPENMP
    omp_set_num_threads(2);
#endif
    const auto m=makeStencil();
    BOOST_REQUIRE(windninja_row_lab::supports(m.n,m.rows.data(),m.cols.data()));
    std::vector<double> expected(m.n);
    for(int i=0;i<m.n;++i) expected[i]=1.+(i%11)*0.1;
    const auto rhs=multiply(m,expected);
    std::vector<double> x(m.n,0.);
    BOOST_REQUIRE(windninja_row_lab::solve(m.n,500,m.rows.data(),m.cols.data(),
                                           m.values.data(),rhs.data(),x.data(),1e-10,[]{}));

    const auto applied=multiply(m,x);
    double residual2=0., rhs2=0., error2=0., expected2=0.;
    for(int i=0;i<m.n;++i) {
        residual2+=(rhs[i]-applied[i])*(rhs[i]-applied[i]);
        rhs2+=rhs[i]*rhs[i];
        error2+=(expected[i]-x[i])*(expected[i]-x[i]);
        expected2+=expected[i]*expected[i];
    }
    BOOST_CHECK_SMALL(std::sqrt(residual2/rhs2),1e-10);
    BOOST_CHECK_SMALL(std::sqrt(error2/expected2),1e-9);
}

BOOST_AUTO_TEST_SUITE_END()
