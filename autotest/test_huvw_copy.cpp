#include "ninja.h"
#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_CASE(huvw_copy)
{
    ninja original;
    original.input.huvwSuffix = "_vectors";
    original.input.huvwOutFlag = true;
    original.input.huvw0OutFlag = false;

    ninja diurnal(original);
    BOOST_CHECK(diurnal.pHuvwDS == nullptr);
    BOOST_CHECK(diurnal.pHuvw0DS == nullptr);
    BOOST_CHECK(diurnal.input.huvwOutFlag);
    BOOST_CHECK(!diurnal.input.huvw0OutFlag);
    BOOST_CHECK_EQUAL(diurnal.input.huvwSuffix, "_vectors");

    original.input.huvwSuffix = "_initial";
    original.input.huvwOutFlag = false;
    original.input.huvw0OutFlag = true;
    diurnal = original;
    BOOST_CHECK(!diurnal.input.huvwOutFlag);
    BOOST_CHECK(diurnal.input.huvw0OutFlag);
    BOOST_CHECK_EQUAL(diurnal.input.huvwSuffix, "_initial");
}
