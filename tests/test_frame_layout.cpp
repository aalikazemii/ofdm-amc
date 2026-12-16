// Unit tests for the resource-grid layout and PN9 pilots. Spec: sections 3.2, 8, 9.4.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "ofdm/phy/frame_layout.hpp"

namespace ofdm {
namespace {

OfdmParams defaultParams() {
    OfdmParams p;
    return p;
}

OfdmParams demoParams() {
    OfdmParams p;
    p.nFft = 64;
    p.nActiveSubcarriers = 52;
    p.nCp = 16;
    p.pilotSpacing = 4;
    return p;
}

std::string bitString(const Bits& bits) {
    std::string s;
    s.reserve(bits.size());
    for (const auto b : bits) s.push_back(b ? '1' : '0');
    return s;
}

TEST(FrameLayout, DefaultCounts) {
    const FrameLayout layout(defaultParams());
    EXPECT_EQ(layout.nFft(), 256);
    EXPECT_EQ(layout.nActive(), 200);
    EXPECT_EQ(layout.nSymbols(), 14);
    EXPECT_EQ(layout.cpLen(), 18);
    EXPECT_EQ(static_cast<int>(layout.pilotPositions().size()), 25);
    EXPECT_EQ(static_cast<int>(layout.dataPositions().size()), 175);
    EXPECT_EQ(static_cast<int>(layout.nullBins().size()), 56);
    EXPECT_EQ(layout.dataRePerSymbol(), 175);
    EXPECT_EQ(layout.dataRePerFrame(), 2450);
    EXPECT_EQ(layout.samplesPerSymbol(), 274);
    EXPECT_EQ(layout.samplesPerFrame(), 3836);
}

TEST(FrameLayout, DefaultSetsAreDisjointAndComplete) {
    const FrameLayout layout(defaultParams());

    // Active bins and null bins partition [0, N).
    std::vector<int> counted(256, 0);
    for (const int b : layout.activeBins()) ++counted[static_cast<std::size_t>(b)];
    for (const int b : layout.nullBins()) ++counted[static_cast<std::size_t>(b)];
    for (const int c : counted) EXPECT_EQ(c, 1);
    EXPECT_EQ(std::count(layout.activeBins().begin(), layout.activeBins().end(), 0), 0);
    EXPECT_EQ(std::count(layout.logicalIndex().begin(), layout.logicalIndex().end(), 0), 0);

    // Pilot and data positions partition [0, K).
    std::vector<int> pos(200, 0);
    for (const int a : layout.pilotPositions()) ++pos[static_cast<std::size_t>(a)];
    for (const int a : layout.dataPositions()) ++pos[static_cast<std::size_t>(a)];
    for (const int c : pos) EXPECT_EQ(c, 1);
    EXPECT_TRUE(std::is_sorted(layout.dataPositions().begin(), layout.dataPositions().end()));
    EXPECT_TRUE(std::is_sorted(layout.nullBins().begin(), layout.nullBins().end()));
}

TEST(FrameLayout, DefaultGoldenValues) {
    const FrameLayout layout(defaultParams());
    const auto& bins = layout.activeBins();
    const auto& logical = layout.logicalIndex();
    ASSERT_EQ(bins.size(), 200u);
    EXPECT_EQ(bins[0], 156);
    EXPECT_EQ(bins[1], 157);
    EXPECT_EQ(bins[2], 158);
    EXPECT_EQ(bins[98], 254);
    EXPECT_EQ(bins[99], 255);
    EXPECT_EQ(bins[100], 1);
    EXPECT_EQ(bins[101], 2);
    EXPECT_EQ(bins[197], 98);
    EXPECT_EQ(bins[198], 99);
    EXPECT_EQ(bins[199], 100);

    EXPECT_EQ(logical[0], -100);
    EXPECT_EQ(logical[99], -1);
    EXPECT_EQ(logical[100], 1);
    EXPECT_EQ(logical[199], 100);

    ASSERT_EQ(layout.pilotPositions().size(), 25u);
    for (std::size_t i = 0; i < layout.pilotPositions().size(); ++i) {
        EXPECT_EQ(layout.pilotPositions()[i], static_cast<int>(8 * i));
    }
    const int firstData[9] = {1, 2, 3, 4, 5, 6, 7, 9, 10};
    for (int i = 0; i < 9; ++i) {
        EXPECT_EQ(layout.dataPositions()[static_cast<std::size_t>(i)], firstData[i]);
    }

    ASSERT_EQ(layout.nullBins().size(), 56u);
    EXPECT_EQ(layout.nullBins()[0], 0);
    EXPECT_EQ(layout.nullBins()[1], 101);
    EXPECT_EQ(layout.nullBins()[2], 102);
    EXPECT_EQ(layout.nullBins()[53], 153);
    EXPECT_EQ(layout.nullBins()[54], 154);
    EXPECT_EQ(layout.nullBins()[55], 155);
}

TEST(FrameLayout, DemoCounts) {
    const FrameLayout layout(demoParams());
    EXPECT_EQ(layout.nFft(), 64);
    EXPECT_EQ(layout.nActive(), 52);
    EXPECT_EQ(static_cast<int>(layout.pilotPositions().size()), 13);
    EXPECT_EQ(static_cast<int>(layout.dataPositions().size()), 39);
    EXPECT_EQ(static_cast<int>(layout.nullBins().size()), 12);
}

TEST(Pn9, GoldenSequence) {
    const Bits bits = pn9(64);
    ASSERT_EQ(bits.size(), 64u);
    EXPECT_EQ(bitString(bits), "0000111101110000101100110110111101000011100110000100100010101110");
}

TEST(Pn9, PeriodAndWeight) {
    const Bits bits = pn9(511);
    ASSERT_EQ(bits.size(), 511u);
    const auto ones = std::count(bits.begin(), bits.end(), static_cast<std::uint8_t>(1));
    EXPECT_EQ(ones, 256);
}

TEST(Pilots, GoldenFirstEight) {
    const FrameLayout layout(defaultParams());
    const CVec& pilots = layout.pilotSymbols();
    ASSERT_EQ(pilots.size(), 25u);
    const double sq2 = std::sqrt(2.0);
    const double expectedRe[8] = {1, 1, -1, -1, 1, -1, 1, 1};
    const double expectedIm[8] = {1, 1, -1, -1, -1, -1, 1, 1};
    for (std::size_t j = 0; j < 8; ++j) {
        EXPECT_NEAR(pilots[j].real() * sq2, expectedRe[j], 1e-12) << "j=" << j;
        EXPECT_NEAR(pilots[j].imag() * sq2, expectedIm[j], 1e-12) << "j=" << j;
    }
    for (const auto& c : pilots) {
        EXPECT_NEAR(std::norm(c), 1.0, 1e-15);
    }
}

}  // namespace
}  // namespace ofdm
