#include "stencil_candidate.h"

#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <limits>
#include <vector>

namespace {
struct Matrix {
    int n;
    std::vector<int> rows, cols;
    std::vector<double> values;
};

// WindNinja numbers x fastest and stores only the upper triangle of
// the 27-point neighborhood. Visit neighbors directly even on long grids.
Matrix makeStencil(int nx = 5, int ny = 5, int nz = 5) {
  const int plane = nx * ny, n = plane * nz;
  Matrix m{n, std::vector<int>(n + 1), {}, {}};
  for (int i = 0; i < n; ++i) {
    const int x = i % nx, y = (i / nx) % ny, z = i / plane;
    const int diagonal = m.rows[i];
    m.cols.push_back(i);
    m.values.push_back(2.0);
    for (int k = z; k <= std::min(z + 1, nz - 1); ++k) {
      for (int r = std::max(y - 1, 0); r <= std::min(y + 1, ny - 1); ++r) {
        for (int c = std::max(x - 1, 0); c <= std::min(x + 1, nx - 1); ++c) {
          const int col = k * plane + r * nx + c;
          if (col > i) {
            m.cols.push_back(col);
            m.values.push_back(-0.01);
          }
        }
      }
    }
    m.rows[i + 1] = static_cast<int>(m.cols.size());
    m.values[diagonal] += 0.01 * (m.rows[i + 1] - diagonal - 1);
  }
  return m;
}

// Keep the stencil pattern for stride detection even for a diagonal system.
Matrix makeIdentityStencil() {
  auto m = makeStencil();
  for (int i = 0; i < m.n; ++i)
    for (int j = m.rows[i]; j < m.rows[i + 1]; ++j)
      m.values[j] = m.cols[j] == i ? 1.0 : 0.0;
  return m;
}

// A zero RHS and guess already satisfy Ax=b for any finite matrix.
// Invalid coefficients must be rejected before this can count as success.
void checkRejected(const Matrix& m) {
  const std::vector<double> rhs(m.n, 0.0);
  auto x = rhs;
  BOOST_CHECK(!windninja_row_lab::solve(
      m.n, 1, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
      x.data(), 1e-10, [] {}));
  BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(), x.end(), rhs.begin(), rhs.end());
}

void checkInvalidLayout(const Matrix& m) {
  BOOST_CHECK(!windninja_row_lab::supports(m.n, m.rows.data(), m.cols.data()));
  checkRejected(m);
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

double relativeError(const std::vector<double>& actual,
                     const std::vector<double>& expected) {
  double error = 0, norm = 0;
  for (std::size_t i = 0; i < actual.size(); ++i) {
    const double difference = actual[i] - expected[i];
    error += difference * difference;
    norm += expected[i] * expected[i];
  }
  return std::sqrt(error / norm);
}

// Independent serial CSR reference for PCG starting from zero. Scatter the
// forward solve in node order, then gather the backward solve in reverse.
// This uses neither stencil offsets nor the production wavefront schedule.
std::vector<double> firstStep(const Matrix& m, const std::vector<double>& b) {
  auto z = b;
  for (int i = 0; i < m.n; ++i) {
    const double y = z[i] / m.values[m.rows[i]];
    for (int j = m.rows[i] + 1; j < m.rows[i + 1]; ++j)
      z[m.cols[j]] -= m.values[j] * y;
  }
  for (int i = m.n - 1; i >= 0; --i) {
    for (int j = m.rows[i] + 1; j < m.rows[i + 1]; ++j)
      z[i] -= m.values[j] * z[m.cols[j]];
    z[i] /= m.values[m.rows[i]];
  }
  const auto az = multiply(m, z);
  const double alpha = std::inner_product(b.begin(), b.end(), z.begin(), 0.0) /
                       std::inner_product(z.begin(), z.end(), az.begin(), 0.0);
  for (double& value : z)
    value *= alpha;
  return z;
}
}

BOOST_AUTO_TEST_SUITE(stencil_candidate)

BOOST_AUTO_TEST_CASE(accepts_structured_upper_csr) {
    const auto m=makeStencil();
    BOOST_CHECK(windninja_row_lab::supports(m.n,m.rows.data(),m.cols.data()));
}

BOOST_AUTO_TEST_CASE(rejects_unsupported_edge_without_changing_solution) {
    auto m = makeStencil();
    m.cols.insert(m.cols.begin() + m.rows[1], m.n - 1);
    m.values.insert(m.values.begin() + m.rows[1], -0.01);
    for (int i = 1; i <= m.n; ++i)
        ++m.rows[i];
    BOOST_CHECK(!windninja_row_lab::supports(m.n,m.rows.data(),m.cols.data()));

    std::vector<double> rhs(m.n,1.0), x(m.n,0.25);
    const auto original=x;
    BOOST_CHECK(!windninja_row_lab::solve(m.n,100,m.rows.data(),m.cols.data(),
                                          m.values.data(),rhs.data(),x.data(),1e-8,[]{}));
    BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(),x.end(),original.begin(),original.end());
}

BOOST_AUTO_TEST_CASE(accepts_convergence_on_last_allowed_iteration) {
  const auto m = makeIdentityStencil();

  BOOST_REQUIRE(windninja_row_lab::supports(m.n, m.rows.data(), m.cols.data()));
  const std::vector<double> rhs(m.n, 1.0);
  std::vector<double> x(m.n, 0.0);
  const bool solved = windninja_row_lab::solve(
      m.n, 1, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
      x.data(), 1e-10, [] {});
  BOOST_REQUIRE(solved);
  BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(), x.end(), rhs.begin(), rhs.end());
}

BOOST_AUTO_TEST_CASE(iteration_exhaustion_preserves_guess_for_fallback) {
  const auto m = makeStencil();
  BOOST_REQUIRE(windninja_row_lab::supports(m.n, m.rows.data(), m.cols.data()));
  // One step is insufficient for this coupled system. The legacy solver
  // must be able to retry with the original nonzero initial guess.
  const std::vector<double> rhs(m.n, 1.0), original(m.n, 0.25);
  auto x = original;
  const bool solved = windninja_row_lab::solve(
      m.n, 1, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
      x.data(), 1e-10, [] {});
  BOOST_CHECK(!solved);
  BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(), x.end(), original.begin(),
                                original.end());
}

BOOST_AUTO_TEST_CASE(accepts_initial_solution_with_zero_iteration_budget) {
  const auto m = makeStencil();
  const std::vector<double> rhs(m.n, 0.0);
  auto x = rhs;
  BOOST_CHECK(windninja_row_lab::solve(
      m.n, 0, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
      x.data(), 1e-10, [] { BOOST_FAIL("Unexpected iteration"); }));
  BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(), x.end(), rhs.begin(), rhs.end());
}

BOOST_AUTO_TEST_CASE(negative_curvature_returns_false_for_fallback) {
  auto m = makeIdentityStencil();
  // An indefinite leading block [[1, 2], [2, 1]] with RHS [1, 1]
  // gives the first SSOR direction [3, -1] and p^T A p = -2.
  BOOST_REQUIRE_EQUAL(m.cols[1], 1);
  m.values[1] = 2.0;
  std::vector<double> rhs(m.n, 0.0);
  rhs[0] = rhs[1] = 1.0;
  const std::vector<double> original(m.n, 0.0);
  auto x = original;
  BOOST_CHECK(!windninja_row_lab::solve(
      m.n, 10, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
      x.data(), 1e-10, [] {}));
  BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(), x.end(), original.begin(),
                                original.end());
}

BOOST_AUTO_TEST_CASE(cancellation_after_one_step_preserves_guess) {
  struct Cancelled {};
  const auto m = makeStencil();
  const std::vector<double> rhs(m.n, 1.0), original(m.n, 0.25);
  auto x = original;
  int calls = 0;
  int completed = 0;
  auto report = [&](int step, double) { completed = step; };
  auto cancel = [&] {
    if (++calls == 2)
      throw Cancelled{};
  };
  BOOST_CHECK_THROW(windninja_row_lab::solve(
                        m.n, 10, m.rows.data(), m.cols.data(), m.values.data(),
                        rhs.data(), x.data(), 1e-10, cancel, report),
                    Cancelled);
  BOOST_CHECK_EQUAL(completed, 1);
  BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(), x.end(), original.begin(),
                                original.end());
}

BOOST_AUTO_TEST_CASE(reports_relative_residual_after_each_completed_step) {
  const auto m = makeStencil();
  const std::vector<double> rhs(m.n, 2.0);
  std::vector<double> x(m.n, 0.0);
  int started = 0, completed = 0;
  double last = -1.0;
  auto report = [&](int step, double residual) {
    ++completed;
    BOOST_CHECK_EQUAL(step, completed);
    BOOST_CHECK_EQUAL(step, started);
    BOOST_CHECK(std::isfinite(residual));
    BOOST_CHECK_GE(residual, 0.0);
    last = residual;
  };
  BOOST_REQUIRE(windninja_row_lab::solve(
      m.n, 100, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
      x.data(), 1e-10, [&] { ++started; }, report));
  BOOST_CHECK_GT(completed, 1);
  BOOST_CHECK_LE(last, 1e-10);

  // An already converged solution must not generate a fictitious step.
  const int before = completed;
  BOOST_REQUIRE(windninja_row_lab::solve(
      m.n, 0, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
      x.data(), 1e-10, [] {}, report));
  BOOST_CHECK_EQUAL(completed, before);
}

BOOST_AUTO_TEST_CASE(rejects_missing_diagonal) {
  auto m = makeStencil();
  BOOST_REQUIRE(windninja_row_lab::supports(m.n, m.rows.data(), m.cols.data()));
  // Remove only (0, 0), keeping the CSR offsets and interior strides valid.
  m.cols.erase(m.cols.begin());
  m.values.erase(m.values.begin());
  for (int i = 1; i <= m.n; ++i)
    --m.rows[i];

  checkInvalidLayout(m);
}

BOOST_AUTO_TEST_CASE(rejects_invalid_row_offsets) {
  auto m = makeStencil();
  m.rows[0] = 1;
  checkInvalidLayout(m);
  m.rows[0] = 0;
  for (int offset : {-1, 0, 15, std::numeric_limits<int>::max()}) {
    m.rows[1] = offset;
    checkInvalidLayout(m);
  }
  m = makeStencil();
  m.rows.back() = m.rows[m.n - 1] - 1;
  checkInvalidLayout(m);
}

BOOST_AUTO_TEST_CASE(rejects_invalid_columns_and_strides) {
  auto m = makeStencil();
  for (int col : {std::numeric_limits<int>::min(), 0, m.cols[2], m.n}) {
    m.cols[1] = col;
    checkInvalidLayout(m);
  }
  m = makeStencil();
  // An otherwise valid +1 offset cannot extend beyond the top corner.
  m.cols.push_back(m.n);
  m.values.push_back(-0.01);
  ++m.rows.back();
  checkInvalidLayout(m);

  m = makeStencil();
  int full = 0;
  while (full < m.n && m.rows[full + 1] - m.rows[full] != 14)
    ++full;
  BOOST_REQUIRE_LT(full, m.n);
  m.cols[m.rows[full] + 9] = full; // Zero plane stride.
  checkInvalidLayout(m);
}

BOOST_AUTO_TEST_CASE(rejects_invalid_diagonal_and_nonfinite_coefficients) {
  using Limits = std::numeric_limits<double>;
  auto m = makeStencil();
  for (double diagonal : {0.0, -1.0, Limits::quiet_NaN(), Limits::infinity()}) {
    m.values[0] = diagonal;
    checkRejected(m);
  }
  m.values[0] = 1.0;
  for (double value : {Limits::quiet_NaN(), -Limits::infinity()}) {
    m.values[1] = value;
    checkRejected(m);
  }
}

BOOST_AUTO_TEST_CASE(ssor_preserves_double_precision_range_and_significand) {
  auto m = makeIdentityStencil();
  // Exact powers of two put both the RHS and the inverse diagonal outside
  // float range. The third RHS also exercises low bits within float range.
  for (double scale : {0x1p-180, 0x1p180, 1.0}) {
    m.values[0] = scale;
    std::vector<double> rhs(m.n, 0.0), x(m.n, 0.0);
    rhs[0] = scale;
    rhs[1] = 1.0 + 0x1p-40;
    BOOST_REQUIRE(windninja_row_lab::solve(
        m.n, 1, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
        x.data(), 1e-14, [] {}));
    BOOST_CHECK_EQUAL(x[0], 1.0);
    BOOST_CHECK_EQUAL(x[1], rhs[1]);
  }
}

BOOST_AUTO_TEST_CASE(rejects_unrepresentable_double_preconditioner) {
  using Limits = std::numeric_limits<double>;
  auto m = makeIdentityStencil();
  m.values[0] = Limits::denorm_min(); // Reciprocal overflows.
  checkRejected(m);
  m.values[0] = 0.5;
  m.values[1] = Limits::max(); // Scaled coefficient overflows.
  checkRejected(m);
  m.values[0] = 4.0;
  m.values[1] = Limits::denorm_min(); // Scaled coefficient rounds to zero.
  checkRejected(m);
}

BOOST_AUTO_TEST_CASE(rejects_invalid_tolerance_and_unsafe_residual) {
  const auto m = makeIdentityStencil();
  const std::vector<double> original(m.n, 0.25);
  auto x = original;
  auto rhs = original;
  auto solve = [&](double tol) {
    return windninja_row_lab::solve(m.n, 1, m.rows.data(), m.cols.data(),
                                    m.values.data(), rhs.data(), x.data(), tol,
                                    [] {});
  };
  BOOST_CHECK(!solve(-1.0));
  BOOST_CHECK(!solve(std::numeric_limits<double>::quiet_NaN()));
  BOOST_CHECK(!solve(std::numeric_limits<double>::infinity()));
  rhs[0] = std::numeric_limits<double>::max();
  BOOST_CHECK(!solve(1e-10));
  rhs[0] = std::numeric_limits<double>::infinity();
  BOOST_CHECK(!solve(1e-10));
  BOOST_CHECK_EQUAL_COLLECTIONS(x.begin(), x.end(), original.begin(),
                                original.end());
}

BOOST_AUTO_TEST_CASE(underflowed_rhs_norm_is_not_exact_convergence) {
  const auto m = makeIdentityStencil();
  const std::vector<double> rhs(m.n, 1e-200);
  std::vector<double> x(m.n, 0.0);
  BOOST_CHECK(!windninja_row_lab::solve(
      m.n, 1, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
      x.data(), 1e-10, [] {}));
  BOOST_CHECK_EQUAL(x.front(), 0.0);
}

BOOST_AUTO_TEST_CASE(wavefront_matches_serial_first_step) {
  // Exercise both sides of the eight-row tile boundary, partial waves,
  // elongated grids and the normal twenty-layer mesh.
  struct Shape { int nx, ny, nz; };
  for (const auto grid : {Shape{3, 3, 3}, {9, 7, 4}, {9, 8, 4}, {9, 9, 4},
                          {65, 5, 9}, {5, 65, 9}, {17, 33, 20}}) {
    BOOST_TEST_CONTEXT(grid.nx << " x " << grid.ny << " x " << grid.nz) {
      auto m = makeStencil(grid.nx, grid.ny, grid.nz);
      std::vector<double> rhs(m.n);
      for (int i = 0; i < m.n; ++i) {
        rhs[i] = (i % 17) - 8.0;
        // Differentiate the directions while keeping diagonal dominance.
        for (int j = m.rows[i] + 1; j < m.rows[i + 1]; ++j)
          m.values[j] = 0.002 * (j % 11 - 5);
      }
      const auto expected = firstStep(m, rhs);
      for (int repeat = 0; repeat < 3; ++repeat) {
        std::vector<double> x(m.n, 0.0);
        BOOST_REQUIRE(windninja_row_lab::solve(
            m.n, 1, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
            x.data(), 0.1, [] {}));
        // Use the existing manufactured solution test's residual tolerance
        // for the two differently ordered floating-point calculations.
        BOOST_CHECK_SMALL(relativeError(x, expected), 1e-10);
      }
    }
  }
}

BOOST_AUTO_TEST_CASE(anisotropic_grid_with_windninja_boundaries) {
  constexpr int nx = 13, ny = 35, nz = 20, plane = nx * ny;
  auto m = makeStencil(nx, ny, nz);
  auto fixed = [](int i) {
    const int x = i % nx, y = (i / nx) % ny;
    return x == 0 || x == nx - 1 || y == 0 || y == ny - 1 ||
           i / plane == nz - 1;
  };
  // Weighted grid Laplacian with strong vertical coupling. Keep the full
  // CSR layout, including the zeros left by setBoundaryConditions().
  std::fill(m.values.begin(), m.values.end(), 0.0);
  std::vector<double> expected(m.n, 0.0);
  for (int i = 0; i < m.n; ++i) {
    if (!fixed(i))
      expected[i] = 1.0 + (i % 13) * 0.125;
    for (int j = m.rows[i] + 1; j < m.rows[i + 1]; ++j) {
      const int col = m.cols[j], offset = col - i;
      if (offset != 1 && offset != nx && offset != plane)
        continue;
      const double weight = offset == plane ? 64.0 : 1.0;
      m.values[m.rows[i]] += weight;
      m.values[m.rows[col]] += weight;
      if (!fixed(i) && !fixed(col))
        m.values[j] = -weight;
    }
    if (fixed(i))
      m.values[m.rows[i]] = 1.0;
  }

  const auto rhs = multiply(m, expected);
  std::vector<double> x(m.n, 0.0);
  int steps = 0;
  auto solve = [&](int limit) {
    return windninja_row_lab::solve(
        m.n, limit, m.rows.data(), m.cols.data(), m.values.data(), rhs.data(),
        x.data(), 1e-10, [&] { ++steps; });
  };
  // Exhaust a short budget, then retry from the same guess.
  BOOST_CHECK(!solve(10));
  BOOST_CHECK_EQUAL(steps, 10);
  BOOST_CHECK(std::all_of(x.begin(), x.end(), [](double v) { return v == 0; }));
  steps = 0;
  BOOST_REQUIRE(solve(500));
  BOOST_TEST_MESSAGE("Anisotropic solve completed in " << steps << " steps");
  BOOST_CHECK_SMALL(relativeError(multiply(m, x), rhs), 1e-10);
  BOOST_CHECK_SMALL(relativeError(x, expected), 1e-9);
  double boundaryError = 0;
  for (int i = 0; i < m.n; ++i)
    if (fixed(i))
      boundaryError = std::max(boundaryError, std::abs(x[i]));
  BOOST_CHECK_EQUAL(boundaryError, 0.0);
}

BOOST_AUTO_TEST_CASE(structured_solver_meets_residual_and_solution_checks) {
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
