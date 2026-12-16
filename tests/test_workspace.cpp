// Unit tests for the pre-allocated Workspace buffers. Spec: sections 5.5, 8.
#include <gtest/gtest.h>

#include <cstddef>

#include "ofdm/core/workspace.hpp"

namespace ofdm {
namespace {

TEST(Workspace, DefaultLayoutSizes) {
    const FrameLayout layout(OfdmParams{});
    Workspace ws(layout);

    EXPECT_EQ(ws.txBits().size(), 14700u);
    EXPECT_EQ(ws.rxBits().size(), 14700u);
    EXPECT_EQ(ws.dataSymbols().size(), 2450u);
    EXPECT_EQ(ws.txGrid().size(), 3584u);
    EXPECT_EQ(ws.txTime().size(), 3836u);
    EXPECT_EQ(ws.rxTime().size(), 3836u);
    EXPECT_EQ(ws.rxGrid().size(), 3584u);
    EXPECT_EQ(ws.channelEstimate().size(), 2800u);
    EXPECT_EQ(ws.equalized().size(), 2450u);
    EXPECT_EQ(ws.postSnr().size(), 2450u);
    EXPECT_EQ(ws.fftScratch().size(), 256u);
}

TEST(Workspace, PointersAreStable) {
    const FrameLayout layout(OfdmParams{});
    Workspace ws(layout);

    const auto* txBits = ws.txBits().data();
    const auto* rxBits = ws.rxBits().data();
    const auto* dataSyms = ws.dataSymbols().data();
    const auto* txGrid = ws.txGrid().data();
    const auto* txTime = ws.txTime().data();
    const auto* rxTime = ws.rxTime().data();
    const auto* rxGrid = ws.rxGrid().data();
    const auto* hEst = ws.channelEstimate().data();
    const auto* equalized = ws.equalized().data();
    const auto* postSnr = ws.postSnr().data();
    const auto* scratch = ws.fftScratch().data();

    EXPECT_EQ(ws.txBits().data(), txBits);
    EXPECT_EQ(ws.rxBits().data(), rxBits);
    EXPECT_EQ(ws.dataSymbols().data(), dataSyms);
    EXPECT_EQ(ws.txGrid().data(), txGrid);
    EXPECT_EQ(ws.txTime().data(), txTime);
    EXPECT_EQ(ws.rxTime().data(), rxTime);
    EXPECT_EQ(ws.rxGrid().data(), rxGrid);
    EXPECT_EQ(ws.channelEstimate().data(), hEst);
    EXPECT_EQ(ws.equalized().data(), equalized);
    EXPECT_EQ(ws.postSnr().data(), postSnr);
    EXPECT_EQ(ws.fftScratch().data(), scratch);
}

}  // namespace
}  // namespace ofdm
