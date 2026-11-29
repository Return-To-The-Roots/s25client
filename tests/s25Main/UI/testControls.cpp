// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "RectOutput.h"
#include "controls/ctrlDeepening.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlPreviewMinimap.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "controls/ctrlTextDeepening.h"
#include "desktops/Desktop.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "helpers/mathFuncs.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "ogl/glFont.h"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/ArchivItem_Bitmap_Player.h"
#include "libsiedler2/ArchivItem_Font.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "libsiedler2/ArchivItem_Raw.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "rttr/test/random.hpp"
#include <boost/nowide/detail/utf.hpp>
#include <boost/test/unit_test.hpp>
#include <Loader.h>
#include <array>
#include <limits>
#include <numeric>

// LCOV_EXCL_START
static std::ostream& boost_test_print_type(std::ostream& stream, TableSortDir dir)
{
    return stream << static_cast<int>(dir);
}
// LCOV_EXCL_STOP

static std::unique_ptr<glFont> createMockFont(const std::vector<char32_t>& chars)
{
    libsiedler2::ArchivItem_Font s2Font;
    s2Font.setDx(5);
    s2Font.setDy(9);
    libsiedler2::ArchivItem_Bitmap_Player glyph;
    libsiedler2::PixelBufferBGRA buffer(5, 9);
    libsiedler2::ArchivItem_Palette pal;
    glyph.create(buffer, &pal);
    const auto maxEl = *std::max_element(chars.begin(), chars.end());
    s2Font.alloc(maxEl + 1u);
    for(const auto c : chars)
        s2Font.setC(c, glyph);
    return std::make_unique<glFont>(s2Font);
}

BOOST_AUTO_TEST_SUITE(Controls)

BOOST_FIXTURE_TEST_CASE(MouseOver, uiHelper::Fixture)
{
    const auto pos = rttr::test::randomPoint<DrawPoint>();
    const auto size = rttr::test::randomPoint<Extent>(10);
    const auto font = createMockFont({'H', 'e', 'l', 'o', '?'});
    ctrlTextButton bt(nullptr, 1, pos, size, TextureColor::Bricks, "Hello", font.get(), "");
    BOOST_TEST(bt.isMouseOver(pos));
    BOOST_TEST(!bt.isMouseOver(pos - DrawPoint(1, 0)));
    BOOST_TEST(!bt.isMouseOver(pos - DrawPoint(0, 1)));
    BOOST_TEST(bt.isMouseOver(pos + size / 2u));
    BOOST_TEST(bt.isMouseOver(pos + size - DrawPoint(1, 1)));
    BOOST_TEST(!bt.isMouseOver(pos + size));
    BOOST_TEST(!bt.isMouseOver(pos + size + DrawPoint(0, 1)));
    // Without argument asks the video driver for the mouse position
    uiHelper::getVideoDriver()->setMousePos(pos + size / 2u);
    BOOST_TEST(bt.isMouseOver());
    uiHelper::getVideoDriver()->setMousePos(pos + size * 2u);
    BOOST_TEST(!bt.isMouseOver());
}

BOOST_FIXTURE_TEST_CASE(ScrollPositionStaysInsideAChangedRangeOrPageSize, uiHelper::Fixture)
{
    Desktop dsk(nullptr);
    auto* bar = dsk.addScrollBar(1, DrawPoint(0, 0), Extent(20, 100), 20, TextureColor::Green1, 5);
    bar->setRange(20);
    bar->setScrollPos(15);
    BOOST_TEST_REQUIRE(bar->getScrollPos() == 15u);
    // Content shrinks while scrolled to the bottom: stay at the new bottom
    bar->setRange(8);
    BOOST_TEST(bar->getScrollPos() == 3u);
    BOOST_TEST(bar->isVisible());
    bar->setPageSize(7);
    BOOST_TEST(bar->getScrollPos() == 1u);
    bar->setRange(20);
    BOOST_TEST(bar->getScrollPos() == 1u);
    bar->setPageSize(30);
    BOOST_TEST(bar->getScrollPos() == 0u);
    BOOST_TEST(!bar->isVisible());
}

static void resizeMap(libsiedler2::ArchivItem_Map& glMap, const Extent& size)
{
    libsiedler2::ArchivItem_Map map;
    auto header = std::make_unique<libsiedler2::ArchivItem_Map_Header>();
    header->setWidth(size.x);
    header->setHeight(size.y);
    header->setNumPlayers(2);
    glMap.init(std::move(header));
}

BOOST_FIXTURE_TEST_CASE(PreviewMinimap, uiHelper::Fixture)
{
    DrawPoint pos(5, 12);
    Extent size(20, 10);
    ctrlPreviewMinimap mm(nullptr, 1, pos, size, nullptr);
    BOOST_TEST_REQUIRE(mm.getCurMapSize() == Extent::all(0));
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize() == Extent::all(4)); // Padding
    // Remove padding
    mm.setPadding(Extent::all(0));
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize() == Extent::all(0));
    libsiedler2::ArchivItem_Map map;
    resizeMap(map, size);
    mm.setMap(&map);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().x <= size.x); //-V807
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().y <= size.y);
    const Extent origBoundary = mm.getBoundaryRect().getSize();
    // Width smaller -> Don't go over width
    resizeMap(map, Extent(size.x / 2, size.y));
    mm.setMap(&map);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().x <= size.x);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().y == size.y);
    // Height smaller -> Don't go over height
    resizeMap(map, Extent(size.x, size.y / 2));
    mm.setMap(&map);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().x == size.x);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().y <= size.y);
    // Both smaller -> Stretch to original height
    resizeMap(map, size / 2u);
    mm.setMap(&map);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize() == origBoundary);
    // Width bigger -> Narrow map
    resizeMap(map, Extent(size.x * 2, size.y));
    mm.setMap(&map);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().x == size.x);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().y <= size.y);
    // Height bigger -> Narrow map in x
    resizeMap(map, Extent(size.x, size.y * 2));
    mm.setMap(&map);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().x <= size.x);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize().y == size.y);
    // Both bigger -> Stretch to original height
    resizeMap(map, size * 2u);
    mm.setMap(&map);
    BOOST_TEST_REQUIRE(mm.getBoundaryRect().getSize() == origBoundary);
}

BOOST_FIXTURE_TEST_CASE(EditShowsCorrectChars, uiHelper::Fixture)
{
    using utfDecoder = boost::nowide::detail::utf::utf_traits<char>;
    // Use a 1 Byte and a 2 Byte UTF8 "char"
    const auto chars = []() {
        std::vector<std::string> res;
        for(const auto* s : {u8"a", u8"b", u8"c", u8"\u0424", u8"\u041A", u8"\u043b"})
            res.push_back(reinterpret_cast<const char*>(s));
        return res;
    }();
    std::vector<char32_t> codepoints(chars.size() + 1);
    std::transform(chars.begin(), chars.end(), codepoints.begin(), [](const auto& c) {
        auto it = c.begin();
        return utfDecoder::decode_valid(it);
    });
    codepoints.back() = '?';
    const auto font = createMockFont(codepoints);
    ctrlEdit edt(nullptr, 0, DrawPoint(0, 0), Extent(90, 15), TextureColor::Green1, font.get());
    ctrlEdit edt2(nullptr, 0, DrawPoint(0, 0), Extent(90, 15), TextureColor::Green1, font.get());
    const ctrlBaseText* txt = edt.getCtrl<ctrlBaseText>(0);
    const ctrlBaseText* txt2 = edt2.getCtrl<ctrlBaseText>(0);
    BOOST_TEST_REQUIRE(txt);
    BOOST_TEST_REQUIRE(txt2);
    BOOST_TEST_REQUIRE(txt->getText() == "");
    // Width available for text excludes the border left&right and 1 "Dx" for new chars
    const auto allowedWidth = edt.getSize().x - ctrlDeepening::borderSize.x * 2;
    std::vector<std::string> curChars;
    // Add random chars and observe front chars beeing removed
    for(int i = 0; i < 30; i++)
    {
        curChars.push_back(chars[rttr::test::randomValue<size_t>(0u, chars.size() - 1)]);
        auto it = curChars.back().begin();
        const char32_t c = utfDecoder::decode_valid(it);
        std::string curText = std::accumulate(curChars.begin(), curChars.end(), std::string{});
        edt.setText(curText);
        // Activate
        MouseCoords mc(edt2.getPos());
        mc.ldown = true;
        edt2.msgLeftDown(mc);
        edt2.msgPaintAfter();
        edt2.msgKeyDown(KeyEvent(c));
        // Remove chars from front until in size
        auto itFirst = curChars.begin();
        while(font->getWidth(curText) > allowedWidth)
        {
            curText = std::accumulate(++itFirst, curChars.end(), std::string{});
        }
        BOOST_TEST_REQUIRE(txt->getText() == curText);
        BOOST_TEST_REQUIRE(txt2->getText() == curText);
    }
    // Check navigating of cursor
    MouseCoords mc(edt2.getPos());
    mc.ldown = true;
    edt.msgLeftDown(mc); // Activate
    edt.msgPaintAfter();
    int curCursorPos = curChars.size(); // Current cursor should be at end
    while(!curChars.empty())
    {
        int moveOffset = rttr::test::randomValue<int>(-curCursorPos - 1,
                                                      curChars.size() - curCursorPos + 1); //+-1 to check for "overrun"
        for(; moveOffset < 0; ++moveOffset, --curCursorPos)
            edt.msgKeyDown(KeyEvent(KeyType::Left));
        for(; moveOffset > 0; --moveOffset, ++curCursorPos)
            edt.msgKeyDown(KeyEvent(KeyType::Right));
        curCursorPos = helpers::clamp(curCursorPos, 0, static_cast<int>(curChars.size()));
        // Erase one char (currently only good way to check where the cursor is
        edt.msgKeyDown(KeyEvent(KeyType::Backspace));
        if(curCursorPos > 0)
        {
            curChars.erase(curChars.begin() + --curCursorPos);
        }
        const auto curText = std::accumulate(curChars.begin(), curChars.end(), std::string{});
        BOOST_TEST_REQUIRE(edt.getText() == curText);
    }
    // Check "movement" of text when using cursor
    // First create a text bigger than fit
    curChars.clear();
    std::string curText;
    do
    {
        curChars.push_back(chars[rttr::test::randomValue<size_t>(0u, chars.size() - 1)]);
        curText += curChars.back();
    } while(font->getWidth(curText) <= allowedWidth);
    edt.setText(curText);
    // Now cursor is at end and first "char" is not showing
    curCursorPos = curChars.size();
    const auto txtWithoutFirst = curText.substr(curChars.front().size());
    BOOST_TEST_REQUIRE(font->getWidth(txtWithoutFirst) <= allowedWidth); // Sanity check
    // At least 5 chars before cursor should be shown -> No change until curCursorPos <= 5
    do
    {
        BOOST_TEST_REQUIRE(txt->getText() == txtWithoutFirst);
        edt.msgKeyDown(KeyEvent(KeyType::Left));
        --curCursorPos;
    } while(curCursorPos > 5);
    while(curCursorPos-- >= 0)
    {
        BOOST_TEST_REQUIRE(txt->getText() == curText); // Trailing chars are removed by font rendering
        edt.msgKeyDown(KeyEvent(KeyType::Left));
    }
    // Moving fully right shows txt again
    curCursorPos = 0;
    while(static_cast<unsigned>(curCursorPos++) < curChars.size())
        edt.msgKeyDown(KeyEvent(KeyType::Right));
    BOOST_TEST_REQUIRE(txt->getText() == txtWithoutFirst);
}

BOOST_FIXTURE_TEST_CASE(EditFileNameOnlyFiltersInvalidChars, uiHelper::Fixture)
{
    const auto font = createMockFont(
      {'a', 'B', 'c', 'D', '1', '2', '3', '4', ' ', '-', '!', '<', '>', ':', '"', '/', '\\', '|', '?', '*'});
    ctrlEdit edt(nullptr, 0, DrawPoint(0, 0), Extent(200, 15), TextureColor::Green1, font.get());
    edt.setType(EditType::Filename);

    MouseCoords mc(edt.getPos());
    mc.ldown = true;
    edt.msgLeftDown(mc); // give focus

    for(char32_t c : {U'a', U'B', U'1', U'2', U' '}) // valid chars
        edt.msgKeyDown(KeyEvent(c));
    BOOST_TEST(edt.getText() == "aB12 "); // all accepted

    for(char32_t c : {U'c', U'<', U'D', U'>', U'-', U':', U'"', U'3', U'/', U'\\', U'4', U'|', U'?', U'!',
                      U'*'}) // mixed valid and invalid chars
        edt.msgKeyDown(KeyEvent(c));
    BOOST_TEST(edt.getText() == "aB12 cD-34!"); // only valid accepted

    edt.setText("a/B\\1");
    BOOST_TEST(edt.getText() == "aB1");
}

BOOST_FIXTURE_TEST_CASE(EditGetFileName, uiHelper::Fixture)
{
    const auto font = createMockFont({'?', '.', ' ', 'a', 'b', 'c', 'd', 'e', 'f', 'g',
                                      'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q',
                                      'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', static_cast<char32_t>(0xE9)});
    ctrlEdit edt(nullptr, 0, DrawPoint(0, 0), Extent(200, 15), TextureColor::Green1, font.get());
    edt.setType(EditType::Filename);

    edt.setText("");
    BOOST_TEST((edt.getFileName(".ini").status == FileNameStatus::Empty));

    edt.setText("   "); // whitespace only
    BOOST_TEST((edt.getFileName(".ini").status == FileNameStatus::Empty));

    // leading whitespace trimmed, trailing kept - not at the end of the filename
    edt.setText("  mypreset  ");
    auto r = edt.getFileName(".ini");
    BOOST_TEST((r.status == FileNameStatus::Valid));
    BOOST_TEST(r.name == "mypreset  .ini");

    // trailing space right before the extension round-trips
    edt.setText("abc ");
    r = edt.getFileName(".ini");
    BOOST_TEST((r.status == FileNameStatus::Valid));
    BOOST_TEST(r.name == "abc .ini");

    // valid name: extension appended
    edt.setText("mypreset");
    r = edt.getFileName(".ini");
    BOOST_TEST((r.status == FileNameStatus::Valid));
    BOOST_TEST(r.name == "mypreset.ini");

    // extension appended even when the input already ends in it
    edt.setText("mypreset.ini");
    r = edt.getFileName(".ini");
    BOOST_TEST((r.status == FileNameStatus::Valid));
    BOOST_TEST(r.name == "mypreset.ini.ini");

    // 125 chars × 2 bytes + ".ini" = 254 bytes - just fits isValidFileName's 255 byte limit
    const std::string twoByteChar = "\xC3\xA9"; // 2-byte UTF-8 char (U+00E9 'é')
    std::string justFitsName;
    for(int i = 0; i < 125; ++i)
        justFitsName += twoByteChar;
    edt.setText(justFitsName);
    r = edt.getFileName(".ini");
    BOOST_TEST((r.status == FileNameStatus::Valid));
    BOOST_TEST(r.name == justFitsName + ".ini");

    // With one more character the name is rejected
    const std::string oneOverName = justFitsName + twoByteChar;
    edt.setText(oneOverName);
    BOOST_TEST((edt.getFileName(".ini").status == FileNameStatus::Invalid));

    // no ext: name returned as-is without appending
    edt.setText("mypreset");
    r = edt.getFileName();
    BOOST_TEST((r.status == FileNameStatus::Valid));
    BOOST_TEST(r.name == "mypreset");

    // no ext: leading and trailing space trimmed
    edt.setText("  mypreset  ");
    r = edt.getFileName();
    BOOST_TEST((r.status == FileNameStatus::Valid));
    BOOST_TEST(r.name == "mypreset");
}

BOOST_FIXTURE_TEST_CASE(EditSpaceKeyDoesNotDuplicateChar, uiHelper::Fixture)
{
    const auto font = createMockFont({U' ', '?'}); // '?' is required as glFont's missing-glyph fallback
    ctrlEdit edt(nullptr, 0, DrawPoint(0, 0), Extent(200, 15), TextureColor::Green1, font.get());
    MouseCoords mc(edt.getPos());
    mc.ldown = true;
    edt.msgLeftDown(mc);

    // A real space press fires both of these on SDL2 (SDL_KEYDOWN+SDL_TEXTINPUT) and WinAPI
    // (WM_KEYDOWN+WM_CHAR) for one physical key press.
    edt.msgKeyDown(KeyEvent(KeyType::Space)); // OS "key down" event - must not insert anything
    edt.msgKeyDown(KeyEvent(U' '));           // OS "char/text-input" event - inserts the space
    BOOST_TEST(edt.getText() == " ");         // exactly one space, not two
}

BOOST_FIXTURE_TEST_CASE(EditMaxLengthTruncatesInput, uiHelper::Fixture)
{
    const auto font = createMockFont({'a', 'b', 'c', 'd', 'e', '?'}); // '?' is glFont's missing-glyph fallback
    ctrlEdit edt(nullptr, 0, DrawPoint(0, 0), Extent(200, 15), TextureColor::Green1, font.get(), 3 /*maxlength*/);
    MouseCoords mc(edt.getPos());
    mc.ldown = true;
    edt.msgLeftDown(mc);

    for(char32_t c : {U'a', U'b', U'c', U'd', U'e'}) // 5 chars typed, cap is 3
        edt.msgKeyDown(KeyEvent(c));
    BOOST_TEST(edt.getText() == "abc"); // input beyond maxLength is dropped

    edt.setText("abcde"); // input beyond maxLength is dropped
    BOOST_TEST(edt.getText() == "abc");
}

BOOST_AUTO_TEST_CASE(AdjustWidthForMaxChars_SetsCorrectSize)
{
    auto font = createMockFont({'?', 'a', 'z'});
    {
        ctrlTextDeepening txt(nullptr, 1, rttr::test::randomPoint<DrawPoint>(), rttr::test::randomPoint<Extent>(),
                              TextureColor::Green1, "foo", font.get(), COLOR_BLACK);
        const Extent sizeBefore = txt.getSize();
        // Don't assume size, so get size for 0 chars
        txt.resizeForMaxChars(0);
        const Extent sizeZero = txt.getSize();
        BOOST_TEST(sizeZero.y == sizeBefore.y);
        const auto numChars = rttr::test::randomValue(1u, 20u);
        txt.resizeForMaxChars(numChars);
        BOOST_TEST(txt.getSize() == Extent(sizeZero.x + numChars * font->getDx(), sizeBefore.y));
    }
    {
        ctrlTextButton txt(nullptr, 1, rttr::test::randomPoint<DrawPoint>(), rttr::test::randomPoint<Extent>(),
                           TextureColor::Green1, "foo", font.get(), "tooltip");
        const Extent sizeBefore = txt.getSize();
        // Don't assume size, so get size for 0 chars
        txt.resizeForMaxChars(0);
        const Extent sizeZero = txt.getSize();
        BOOST_TEST(sizeZero.y == sizeBefore.y);
        const auto numChars = rttr::test::randomValue(1u, 20u);
        txt.resizeForMaxChars(numChars);
        BOOST_TEST(txt.getSize() == Extent(sizeZero.x + numChars * font->getDx(), sizeBefore.y));
    }
}

BOOST_AUTO_TEST_CASE(TextControlWorks)
{
    auto font = createMockFont({'?', 'a', 'z'});
    const auto parentPos = rttr::test::randomPoint<DrawPoint>(-1000, 1000);
    Window parent(nullptr, 0, parentPos);
    const auto pos = rttr::test::randomPoint<DrawPoint>(-1000, 1000);
    const auto* testText = "a?z?a?z?a?z?a?z?a?z?";
    ctrlText text(&parent, 0, pos, testText, COLOR_YELLOW, FontStyle{}, font.get());

    // Test positioning
    BOOST_TEST(text.getPos() == pos);
    const auto origBoundaryRect = text.getBoundaryRect();
    BOOST_TEST(origBoundaryRect.getOrigin() == pos + parentPos);
    const auto fullTextWidth = font->getWidth(testText);
    BOOST_TEST(origBoundaryRect.getSize() == Extent(fullTextWidth, font->getHeight()));

    // Test alignment
    {
        const Position origSize(origBoundaryRect.getSize()); // Convert to signed type
        ctrlText textRight(&parent, 0, pos, testText, COLOR_YELLOW, FontStyle::RIGHT, font.get());
        BOOST_TEST(textRight.getBoundaryRect() == Rect::move(origBoundaryRect, Position(-origSize.x, 0)));
        ctrlText textCenter(&parent, 0, pos, testText, COLOR_YELLOW, FontStyle::CENTER, font.get());
        BOOST_TEST(textCenter.getBoundaryRect() == Rect::move(origBoundaryRect, Position(-origSize.x / 2, 0)));
        ctrlText textBottom(&parent, 0, pos, testText, COLOR_YELLOW, FontStyle::BOTTOM, font.get());
        BOOST_TEST(textBottom.getBoundaryRect() == Rect::move(origBoundaryRect, Position(0, -origSize.y)));
        ctrlText textVCenter(&parent, 0, pos, testText, COLOR_YELLOW, FontStyle::VCENTER, font.get());
        BOOST_TEST(textVCenter.getBoundaryRect() == Rect::move(origBoundaryRect, Position(0, -origSize.y / 2)));
        ctrlText textFullCenter(&parent, 0, pos, testText, COLOR_YELLOW, FontStyle::CENTER | FontStyle::VCENTER,
                                font.get());
        BOOST_TEST(textFullCenter.getBoundaryRect()
                   == Rect::move(origBoundaryRect, Position(-origSize.x / 2, -origSize.y / 2)));
        ctrlText textBottomRight(&parent, 0, pos, testText, COLOR_YELLOW, FontStyle::RIGHT | FontStyle::BOTTOM,
                                 font.get());
        BOOST_TEST(textBottomRight.getBoundaryRect()
                   == Rect::move(origBoundaryRect, Position(-origSize.x, -origSize.y)));
    }

    // Test maxWidth
    {
        text.setMaxWidth(fullTextWidth); // Limit width without actually limiting it
        BOOST_TEST(text.getBoundaryRect() == origBoundaryRect);
        // Limit width truncating the text
        const auto maxWidth = rttr::test::randomValue(font->getDx(), fullTextWidth - 1u);
        text.setMaxWidth(maxWidth);
        const auto newBoundaryRect = text.getBoundaryRect();
        BOOST_TEST(newBoundaryRect.getOrigin() == origBoundaryRect.getOrigin());
        // TODO: Test that with a maxWidth of x-1 the width matches that of the last few chars replaced by dots
        BOOST_TEST(newBoundaryRect.getSize().x <= maxWidth);
        BOOST_TEST(newBoundaryRect.getSize().y == origBoundaryRect.getSize().y);
    }
}

static std::vector<std::string> getRow(const ctrlTable& table, unsigned row)
{
    std::vector<std::string> values(table.getNumColumns());
    for(unsigned i = 0; i < table.getNumColumns(); i++)
        values[i] = table.getItemText(row, i);
    return values;
}

BOOST_AUTO_TEST_CASE(TableSorting)
{
    auto font = createMockFont({'?', 'a', 'z'});
    ctrlTable table(nullptr, 0, DrawPoint::all(0), Extent(400, 300), TextureColor::Green1, font.get(),
                    ctrlTable::Columns{{"String", 1, TableSortType::String},
                                       {"MapSize", 2, TableSortType::MapSize},
                                       {"Number", 3, TableSortType::Number},
                                       {"Date", 5, TableSortType::Date}});
    const std::vector<std::string> r1 = {"acc", "10x20", "1", "10.11.2000 - 10:12"};
    const std::vector<std::string> r2 = {"abc", "10x20", "2", "10.11.2000 - 10:14"};
    const std::vector<std::string> r3 = {"acd", "8x20", "5", "10.11.2000 - 11:12"};
    const std::vector<std::string> r4 = {"ccc", "10x30", "10", "09.11.2000 - 10:12"};
    const std::vector<std::string> r5 = {"zcc", "30x10", "13", "10.12.2000 - 10:12"};
    const std::vector<std::string> r6 = {"tts", "10x22", "42", "10.11.2001 - 10:12"};
    table.addRow(r1);
    table.addRow(r2);
    table.addRow(r3);
    table.addRow(r4);
    table.addRow(r5);
    table.addRow(r6);

    auto testRowsEqual = [&table](std::array<const std::vector<std::string>*, 6> rows) {
        for(unsigned i = 0; i < rows.size(); i++)
        {
            BOOST_TEST_CONTEXT("row " << i)
            {
                BOOST_TEST(getRow(table, i) == *rows[i], boost::test_tools::per_element());
            }
        }
    };

    table.sortRows(0, TableSortDir::Descending);
    BOOST_TEST(table.getSortColumn() == 0);
    BOOST_TEST(table.getSortDirection() == TableSortDir::Descending);
    BOOST_TEST_CONTEXT("String column") testRowsEqual({&r5, &r6, &r4, &r3, &r1, &r2});

    table.sortRows(1, TableSortDir::Ascending);
    BOOST_TEST(table.getSortColumn() == 1);
    BOOST_TEST(table.getSortDirection() == TableSortDir::Ascending);
    BOOST_TEST_CONTEXT("MapSize column") testRowsEqual({&r3, &r1, &r2, &r6, &r4, &r5});

    table.sortRows(2, TableSortDir::Descending);
    BOOST_TEST(table.getSortColumn() == 2);
    BOOST_TEST(table.getSortDirection() == TableSortDir::Descending);
    BOOST_TEST_CONTEXT("Number column") testRowsEqual({&r6, &r5, &r4, &r3, &r2, &r1});

    table.sortRows(3, TableSortDir::Ascending);
    BOOST_TEST(table.getSortColumn() == 3);
    BOOST_TEST(table.getSortDirection() == TableSortDir::Ascending);
    BOOST_TEST_CONTEXT("Date column") testRowsEqual({&r4, &r1, &r2, &r3, &r5, &r6});
    table.sortRows(3, TableSortDir::Descending);
    BOOST_TEST(table.getSortColumn() == 3);
    BOOST_TEST(table.getSortDirection() == TableSortDir::Descending);
    BOOST_TEST_CONTEXT("Date column") testRowsEqual({&r6, &r5, &r3, &r2, &r1, &r4});
}

BOOST_AUTO_TEST_SUITE_END()
