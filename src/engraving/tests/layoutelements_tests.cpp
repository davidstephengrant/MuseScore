/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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
#include "engraving/dom/bracket.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/instrumentname.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/page.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/system.h"
#include "engraving/dom/tuplet.h"
#include "engraving/dom/note.h"
#include "engraving/dom/part.h"
#include "engraving/editing/editstaffbrackets.h"
#include "engraving/editing/transaction/transaction.h"

#include "utils/scorerw.h"

#include "log.h"

using namespace mu::engraving;

static const muse::io::path_t ALL_ELEMENTS_DATA_DIR("all_elements_data/");

class Engraving_LayoutElementsTests : public ::testing::Test
{
public:
    void tstLayoutAll(String file);
    std::unique_ptr<MasterScore> createGroupedScore();
    const Bracket* groupBracket(const MasterScore* score);
};

//---------------------------------------------------------
//   isLayoutDone
//    For use with Score::scanElements in tstLayoutAll
//    sets data (treated as bool*) to false if element is
//    not laid out, otherwise doesn't change the value of
//    data.
//---------------------------------------------------------

static void isLayoutDone(bool* result, EngravingItem* e)
{
    if (e->isTuplet()) {
        Tuplet* t = toTuplet(e);
        if (!t->hasBracket() || !t->number()) {
            // in this case tuplet will not have valid bbox.
            // TODO: how to check this case?
            return;
        }
    }
    if (e->isTimeSig()) {
        const Staff* st = e->staff();
        if (!st->staffType(e->tick())->genTimesig()) {
            // Some staff types require not to have a time
            // signature displayed. This is a valid exception.
            return;
        }
    }
    if (e->isRest() && toRest(e)->shouldNotBeDrawn()) {
        // another valid exception
        return;
    }
    if (e->isTimeTickAnchor()) {
        // not expected to be laid out
        return;
    }
    if (e->isLyricsLineSegment() && toLyricsLineSegment(e)->lyricsLine()->isEndMelisma()) {
        // Melisma line may be omitted if too short
        return;
    }
    if (e->isLayoutBreak() || e->isSystemLockIndicator() /*TODO: || e->isStaffVisibilityIndicator()*/) {
        return;
    }

    // If layout of element is done it (usually?) has a valid
    // bounding box (bbox).
    if (e->visible() && !e->ldata()->bbox().isValid()) {
        (*result) = false;
        // Print some info about the element to make test more useful...
        if (Measure* m = e->findMeasure()) {
            LOGD("Layout of %s is not done (page %zu, measure %d)", e->typeName(), m->system()->page()->pageNumber() + 1,
                 m->measureNumber() + 1);
        } else {
            LOGD("Layout of %s is not done", e->typeName());
        }
    }
}

//---------------------------------------------------------
//   tstLayoutAll
//    Test that all elements in the score are laid out
//---------------------------------------------------------

void Engraving_LayoutElementsTests::tstLayoutAll(String file)
{
    MasterScore* score = ScoreRW::readScore(ALL_ELEMENTS_DATA_DIR + file);
    // readScore should also do layout of the score

    for (LayoutMode mode : { LayoutMode::PAGE }) {
        score->setLayoutMode(mode);
        bool layoutDone = true;
        for (Score* s : score->scoreList()) {
            s->scanElements([&](EngravingItem* item) { isLayoutDone(&layoutDone, item); });
            EXPECT_TRUE(layoutDone);
        }
    }
}

TEST_F(Engraving_LayoutElementsTests, tstLayoutElements)
{
    tstLayoutAll(u"layout_elements.mscx");
}

TEST_F(Engraving_LayoutElementsTests, tstLayoutTablature)
{
    tstLayoutAll(u"layout_elements_tab.mscx");
}

TEST_F(Engraving_LayoutElementsTests, tstLayoutMoonlight)
{
    tstLayoutAll(u"moonlight.mscx");
}

// FIXME goldberg.mscx does not pass the test because of some
// TimeSig and Clef elements. Need to check it later!
TEST_F(Engraving_LayoutElementsTests, DISABLED_tstLayoutGoldberg)
{
    tstLayoutAll(u"goldberg.mscx");
}

TEST_F(Engraving_LayoutElementsTests, tstLayoutCrossStaffArp)
{
    MasterScore* score = ScoreRW::readScore(ALL_ELEMENTS_DATA_DIR + "cross_staff_arp.mscx");
    ASSERT_TRUE(score);

    // the y-position where the bottom staff is
    double staff1yPre = score->systems().front()->staves().at(1)->y();

    // re-layout the score
    score->update();
    score->doLayout();

    // the bottom staff should not have moved
    double staff1yPost = score->systems().front()->staves().at(1)->y();
    EXPECT_FLOAT_EQ(staff1yPre, staff1yPost);

    delete score;
}

TEST_F(Engraving_LayoutElementsTests, instrumentNameFollowsFirstSystemIndentation)
{
    // [GIVEN] An instrument whose name is shown, on a first system indented further than the name needs
    std::unique_ptr<MasterScore> score(compat::ScoreAccess::createMasterScoreWithBaseStyle(nullptr));
    Part* part = new Part(score.get());
    score->appendPart(part);
    score->appendStaff(Factory::createStaff(part));
    part->setPlainLongName(u"Fl");
    score->appendMeasures(1);
    score->transactionManager()->transaction(TranslatableString::untranslatable("Layout elements tests"), [&](Transaction&) {
        score->undoChangeStyleVal(Sid::hideInstrumentNameIfOneInstrument, false);
        score->undoChangeStyleVal(Sid::firstSystemIndentationValue, Spatium(10.0));
    });
    const InstrumentName* name = score->systems().front()->staff(0)->name(InstrumentNameRole::PART);
    ASSERT_TRUE(name);
    const double x = name->x();

    // [WHEN] The indentation grows by 10sp
    score->transactionManager()->transaction(TranslatableString::untranslatable("Layout elements tests"), [&](Transaction&) {
        score->undoChangeStyleVal(Sid::firstSystemIndentationValue, Spatium(20.0));
    });

    // [THEN] The name moves with the system
    name = score->systems().front()->staff(0)->name(InstrumentNameRole::PART);
    ASSERT_TRUE(name);
    EXPECT_DOUBLE_EQ(name->x() - x, 10.0 * score->style().spatium());
}

// Two instruments with names, in a group bracket
std::unique_ptr<MasterScore> Engraving_LayoutElementsTests::createGroupedScore()
{
    std::unique_ptr<MasterScore> score(compat::ScoreAccess::createMasterScoreWithBaseStyle(nullptr));
    for (const char16_t* longName : { u"Fl", u"Ob" }) {
        Part* part = new Part(score.get());
        score->appendPart(part);
        score->appendStaff(Factory::createStaff(part));
        part->setPlainLongName(longName);
    }
    score->appendMeasures(1);
    score->transactionManager()->transaction(TranslatableString::untranslatable("Layout elements tests"), [&](Transaction&) {
        EditStaffBrackets::undoAddBracket(score.get(), score->staff(0), 0, BracketType::GROUP, 2);
    });
    return score;
}

const Bracket* Engraving_LayoutElementsTests::groupBracket(const MasterScore* score)
{
    for (const Bracket* b : score->systems().front()->brackets()) {
        if (b->bracketType() == BracketType::GROUP) {
            return b;
        }
    }
    return nullptr;
}

TEST_F(Engraving_LayoutElementsTests, groupBracketKeepsItsRoomWithoutNames)
{
    // [GIVEN] A group bracket
    std::unique_ptr<MasterScore> score = createGroupedScore();

    // [WHEN] No instrument names are shown, on a system that isn't indented
    score->transactionManager()->transaction(TranslatableString::untranslatable("Layout elements tests"), [&](Transaction&) {
        score->undoChangeStyleVal(Sid::firstSystemInstNameVisibility, int(InstrumentLabelVisibility::HIDE));
        score->undoChangeStyleVal(Sid::enableIndentationOnFirstSystem, false);
    });

    // [THEN] The group bracket still ends before the staves start
    const Bracket* bracket = groupBracket(score.get());
    ASSERT_TRUE(bracket);
    EXPECT_LE(bracket->x() + bracket->ldata()->bbox().right(), score->systems().front()->leftMargin());
}

TEST_F(Engraving_LayoutElementsTests, groupBracketFollowsFirstSystemIndentation)
{
    // [GIVEN] A group bracket on a first system indented further than the names need
    std::unique_ptr<MasterScore> score = createGroupedScore();
    score->transactionManager()->transaction(TranslatableString::untranslatable("Layout elements tests"), [&](Transaction&) {
        score->undoChangeStyleVal(Sid::firstSystemIndentationValue, Spatium(15.0));
    });
    const Bracket* bracket = groupBracket(score.get());
    ASSERT_TRUE(bracket);
    const double x = bracket->x();

    // [WHEN] The indentation grows by 10sp
    score->transactionManager()->transaction(TranslatableString::untranslatable("Layout elements tests"), [&](Transaction&) {
        score->undoChangeStyleVal(Sid::firstSystemIndentationValue, Spatium(25.0));
    });

    // [THEN] The group bracket moves with the system, as the names do
    bracket = groupBracket(score.get());
    ASSERT_TRUE(bracket);
    EXPECT_DOUBLE_EQ(bracket->x() - x, 10.0 * score->style().spatium());
}
