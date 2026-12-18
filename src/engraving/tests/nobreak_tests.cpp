/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <gtest/gtest.h>

#include "engraving/compat/scoreaccess.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"

#include "engraving/editing/editdata.h"
#include "engraving/editing/editpagelocks.h"
#include "engraving/editing/editsystemlocks.h"
#include "engraving/editing/transaction/transaction.h"

using namespace mu::engraving;
using namespace muse;

// "Keep measures on the same system" replaces a line or page break, but a section break or a lock always wins:
// adding a no-break where one of them breaks the system is refused
class Engraving_NoBreakTests : public ::testing::Test
{
protected:
    static constexpr int NUM_MEASURES = 12;

    void SetUp() override
    {
        m_score.reset(compat::ScoreAccess::createMasterScoreWithBaseStyle(nullptr));
        Part* part = new Part(m_score.get());
        m_score->appendPart(part);
        m_score->appendStaff(Factory::createStaff(part));
        ASSERT_TRUE(edit([&](Transaction&) {
            m_score->appendMeasures(NUM_MEASURES);
        }));
    }

    Measure* measure(int number) const
    {
        return m_score->crMeasure(number - 1);
    }

    Ret edit(const std::function<void(Transaction&)>& func)
    {
        return m_score->transactionManager()->transaction(TranslatableString::untranslatable("No-break tests"), func);
    }

    Ret setSectionBreak(int measureNumber)
    {
        return edit([&](Transaction&) {
            measure(measureNumber)->undoSetBreak(true, LayoutBreakType::SECTION);
        });
    }

    Ret lockSystem(int first, int last)
    {
        return edit([&](Transaction& tx) {
            EditSystemLocks::undoAddSystemLock(tx, new RangeLock(measure(first), measure(last)));
        });
    }

    Ret lockPage(int first, int last)
    {
        return edit([&](Transaction& tx) {
            EditPageLocks::undoAddPageLock(tx, new RangeLock(measure(first), measure(last)));
        });
    }

    // As from the palette or the shortcut: on every selected measure but the last, or on the one selected measure
    Ret toggleNoBreak(int first, int last)
    {
        m_score->select(measure(first), SelectType::RANGE);
        m_score->select(measure(last), SelectType::RANGE);
        return edit([&](Transaction&) {
            m_score->cmdToggleLayoutBreak(LayoutBreakType::NOBREAK);
        });
    }

    // As when dragged from the palette
    Ret dropNoBreak(int measureNumber)
    {
        return edit([&](Transaction& tx) {
            LayoutBreak* noBreak = Factory::createLayoutBreak(m_score->dummy());
            noBreak->setLayoutBreakType(LayoutBreakType::NOBREAK);
            EditData dropData(nullptr);
            dropData.dropElement = noBreak;
            dropData.track = 0;
            measure(measureNumber)->drop(tx, dropData);
        });
    }

    std::vector<int> measuresWithNoBreak() const
    {
        std::vector<int> numbers;
        for (int number = 1; number <= NUM_MEASURES; ++number) {
            if (measure(number)->noBreak()) {
                numbers.push_back(number);
            }
        }
        return numbers;
    }

    std::unique_ptr<MasterScore> m_score;
};

TEST_F(Engraving_NoBreakTests, sectionBreakRefusesNoBreak)
{
    //! [GIVEN] A section break after bar 4
    ASSERT_TRUE(setSectionBreak(4));

    //! [WHEN] Adding a no-break to bar 4
    ASSERT_TRUE(toggleNoBreak(4, 4));

    //! [THEN] The section break stays, and there's no no-break
    EXPECT_TRUE(measure(4)->sectionBreak());
    EXPECT_FALSE(measure(4)->noBreak());
}

TEST_F(Engraving_NoBreakTests, systemLockEndRefusesNoBreak)
{
    //! [GIVEN] Bars 5-8 locked into a system
    ASSERT_TRUE(lockSystem(5, 8));

    //! [WHEN] Adding a no-break to bar 8
    ASSERT_TRUE(toggleNoBreak(8, 8));

    //! [THEN] There's no no-break
    EXPECT_FALSE(measure(8)->noBreak());
}

TEST_F(Engraving_NoBreakTests, systemLockStartRefusesNoBreakBefore)
{
    //! [GIVEN] Bars 5-8 locked into a system
    ASSERT_TRUE(lockSystem(5, 8));

    //! [WHEN] Adding a no-break to bar 4
    ASSERT_TRUE(toggleNoBreak(4, 4));

    //! [THEN] There's no no-break
    EXPECT_FALSE(measure(4)->noBreak());
}

TEST_F(Engraving_NoBreakTests, systemLockAllowsNoBreakInside)
{
    //! [GIVEN] Bars 5-8 locked into a system
    ASSERT_TRUE(lockSystem(5, 8));

    //! [WHEN] Adding a no-break to bar 6, to keep bars 6 and 7 together once the lock is lifted
    ASSERT_TRUE(toggleNoBreak(6, 6));

    //! [THEN] Bar 6 has a no-break
    EXPECT_TRUE(measure(6)->noBreak());
}

TEST_F(Engraving_NoBreakTests, pageLockEndRefusesNoBreak)
{
    //! [GIVEN] Bars 5-8 locked into a page
    ASSERT_TRUE(lockPage(5, 8));

    //! [WHEN] Adding a no-break to bar 8
    ASSERT_TRUE(toggleNoBreak(8, 8));

    //! [THEN] There's no no-break
    EXPECT_FALSE(measure(8)->noBreak());
}

TEST_F(Engraving_NoBreakTests, pageLockStartRefusesNoBreakBefore)
{
    //! [GIVEN] Bars 5-8 locked into a page
    ASSERT_TRUE(lockPage(5, 8));

    //! [WHEN] Adding a no-break to bar 4
    ASSERT_TRUE(toggleNoBreak(4, 4));

    //! [THEN] There's no no-break
    EXPECT_FALSE(measure(4)->noBreak());
}

TEST_F(Engraving_NoBreakTests, rangeSkipsMeasuresThatRefuseNoBreak)
{
    //! [GIVEN] A section break after bar 4
    ASSERT_TRUE(setSectionBreak(4));

    //! [WHEN] Adding no-breaks to bars 1-8
    ASSERT_TRUE(toggleNoBreak(1, 8));

    //! [THEN] Bars 1-3 and 5-7 have no-breaks, and bar 4 keeps its section break
    EXPECT_EQ(measuresWithNoBreak(), std::vector<int>({ 1, 2, 3, 5, 6, 7 }));
    EXPECT_TRUE(measure(4)->sectionBreak());
}

TEST_F(Engraving_NoBreakTests, rangeRemovesNoBreaksAroundRefusingMeasure)
{
    //! [GIVEN] A section break after bar 4, and no-breaks on bars 1-3 and 5-7
    ASSERT_TRUE(setSectionBreak(4));
    ASSERT_TRUE(toggleNoBreak(1, 8));

    //! [WHEN] Toggling the no-breaks on bars 1-8 again
    ASSERT_TRUE(toggleNoBreak(1, 8));

    //! [THEN] They're removed, and bar 4 keeps its section break
    EXPECT_TRUE(measuresWithNoBreak().empty());
    EXPECT_TRUE(measure(4)->sectionBreak());
}

TEST_F(Engraving_NoBreakTests, dropRefusesNoBreakOnSectionBreak)
{
    //! [GIVEN] A section break after bar 4
    ASSERT_TRUE(setSectionBreak(4));

    //! [WHEN] Dragging a no-break to bar 4
    ASSERT_TRUE(dropNoBreak(4));

    //! [THEN] The section break stays, and there's no no-break
    EXPECT_TRUE(measure(4)->sectionBreak());
    EXPECT_FALSE(measure(4)->noBreak());
}

TEST_F(Engraving_NoBreakTests, dropRefusesNoBreakBeforeSystemLock)
{
    //! [GIVEN] Bars 5-8 locked into a system
    ASSERT_TRUE(lockSystem(5, 8));

    //! [WHEN] Dragging a no-break to bar 4
    ASSERT_TRUE(dropNoBreak(4));

    //! [THEN] There's no no-break
    EXPECT_FALSE(measure(4)->noBreak());
}
