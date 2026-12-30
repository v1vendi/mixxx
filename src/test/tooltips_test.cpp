#include "skin/legacy/tooltips.h"

#include <gtest/gtest.h>

#include <QString>

namespace {

class TooltipsTest : public ::testing::Test {
  protected:
    const Tooltips m_tooltips;
};

TEST_F(TooltipsTest, EntireTooltip) {
    const QString tooltip = m_tooltips.tooltipForId("pfl");
    EXPECT_TRUE(tooltip.startsWith("Headphone\n"));
    EXPECT_TRUE(tooltip.endsWith("\n"));
}

TEST_F(TooltipsTest, UnknownIdIsEmpty) {
    EXPECT_EQ(QString(), m_tooltips.tooltipForId(""));
    EXPECT_EQ(QString(), m_tooltips.tooltipForId("no_such_id"));
    EXPECT_EQ(QString(), m_tooltips.tooltipForId("no_such_id,play,start"));
    EXPECT_EQ(QString(), m_tooltips.tooltipForId("left_right_click"));
    EXPECT_EQ(QString(), m_tooltips.tooltipForId("left_right_click,"));
    EXPECT_EQ(QString(), m_tooltips.tooltipForId("left_right_click,no_such_id"));
}

TEST_F(TooltipsTest, ComposedFromDescriptions) {
    EXPECT_EQ(QString("Play/Pause\n"
                      "Left-click: Toggles playing or pausing the track.\n"),
            m_tooltips.tooltipForId("left_right_click,play"));
    EXPECT_EQ(QString("Play/Pause\n"
                      "Left-click: Toggles playing or pausing the track.\n"
                      "Right-click: Jumps to the beginning of the track.\n"),
            m_tooltips.tooltipForId("left_right_click,play,start"));
}

TEST_F(TooltipsTest, FallsBackToEntireTooltip) {
    // Left and right control
    EXPECT_EQ(m_tooltips.tooltipForId("rate_temp_up_rate_temp_up_small"),
            m_tooltips.tooltipForId("left_right_click,rate_temp_up,rate_temp_up_small"));
    // One of the controls has a description, but not both
    EXPECT_EQ(m_tooltips.tooltipForId("back_start"),
            m_tooltips.tooltipForId("left_right_click,back,start"));
    // Left control only
    EXPECT_EQ(m_tooltips.tooltipForId("pfl"),
            m_tooltips.tooltipForId("left_right_click,pfl"));
    EXPECT_EQ(m_tooltips.tooltipForId("reverse"),
            m_tooltips.tooltipForId("left_right_click,reverse,reverseroll"));
}

} // namespace
