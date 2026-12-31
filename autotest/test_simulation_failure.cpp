#include "ninjaArmy.h"
#include "windninja.h"
#include <boost/test/unit_test.hpp>

namespace
{
class FailedRun : public ninja
{
public:
    bool simulate_wind() override
    {
        called = true;
        return false;
    }

    bool called = false;
};

class SingleRunArmy : public ninjaArmy
{
public:
    explicit SingleRunArmy(ninja *run)
    {
        ninjas.push_back(run);
    }
};
} // namespace

BOOST_AUTO_TEST_CASE(simulation_failure)
{
    auto *run = new FailedRun;
    SingleRunArmy army(run);
    auto *handle = reinterpret_cast<NinjaArmyH *>(static_cast<ninjaArmy *>(&army));
    const auto result = NinjaStartRuns(handle, 1, nullptr);
    BOOST_REQUIRE(run->called);
    BOOST_CHECK_EQUAL(result, NINJA_E_OTHER);
}
