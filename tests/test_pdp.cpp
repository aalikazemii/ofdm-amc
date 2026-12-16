// Unit tests for the power-delay profiles and portable J0. Spec: sections 3.4, 8, 9.5.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "ofdm/channel/pdp.hpp"

namespace ofdm {
namespace {

constexpr double kFs = 3.84e6;

void expectProfile(const std::string& name, const std::vector<int>& delays, const std::vector<double>& powers) {
    const PowerDelayProfile pdp = samplePdp3gpp(name, kFs);
    ASSERT_EQ(pdp.delays, delays) << name;
    ASSERT_EQ(pdp.powers.size(), powers.size()) << name;
    double total = 0.0;
    for (std::size_t i = 0; i < powers.size(); ++i) {
        EXPECT_NEAR(pdp.powers[i], powers[i], 1e-14) << name << " tap " << i;
        total += pdp.powers[i];
    }
    EXPECT_NEAR(total, 1.0, 1e-14) << name;
    EXPECT_EQ(pdp.maxDelay(), delays.back()) << name;
}

TEST(Pdp, EpaGolden) {
    expectProfile("EPA", {0, 1, 2},
                  {0.9912052364639174, 0.006122287926592284, 0.0026724756094903507});
}

TEST(Pdp, EvaGolden) {
    expectProfile("EVA", {0, 1, 3, 4, 7, 10},
                  {0.4119574763568824, 0.4900991241668845, 0.029674151410333225, 0.04812583838783615,
                   0.015218726361072807, 0.004924683316990884});
}

TEST(Pdp, EtuGolden) {
    expectProfile("ETU", {0, 1, 2, 6, 9, 19},
                  {0.37234566903718186, 0.3125036164816059, 0.15625180824080295, 0.07831141152146706,
                   0.04941116025608047, 0.0311763344628618});
}

TEST(Pdp, ExponentialGolden) {
    const PowerDelayProfile pdp = exponentialPdp(5, 1.5);
    const std::vector<int> delays = {0, 1, 2, 3, 4};
    const std::vector<double> powers = {0.5045833852976505, 0.25906174799123205, 0.13300673630520576,
                                        0.06828793536574641, 0.03506019504016537};
    ASSERT_EQ(pdp.delays, delays);
    ASSERT_EQ(pdp.powers.size(), powers.size());
    double total = 0.0;
    for (std::size_t i = 0; i < powers.size(); ++i) {
        EXPECT_NEAR(pdp.powers[i], powers[i], 1e-14) << "tap " << i;
        total += pdp.powers[i];
    }
    EXPECT_NEAR(total, 1.0, 1e-14);
    EXPECT_EQ(pdp.maxDelay(), 4);
}

TEST(Bessel, ReferenceValues) {
    EXPECT_NEAR(besselJ0(0.0), 1.0, 1e-13);
    EXPECT_LT(std::abs(besselJ0(2.404825557695773)), 1e-13);
    EXPECT_NEAR(besselJ0(1.0), 0.7651976865579666, 1e-13);
    EXPECT_NEAR(besselJ0(10.0), -0.2459357644513483, 1e-13);
}

TEST(Bessel, DopplerCorrelation) {
    const double tFrame = 14.0 * 274.0 / 3.84e6;
    EXPECT_NEAR(rhoFromDoppler(5.0, tFrame), 0.9997537888205759, 1e-12);
    EXPECT_NEAR(rhoFromDoppler(70.0, tFrame), 0.9523187909404301, 1e-12);
    EXPECT_NEAR(rhoFromDoppler(300.0, tFrame), 0.2917059672777706, 1e-12);
}

}  // namespace
}  // namespace ofdm
