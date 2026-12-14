// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PageGameLobby.h"
#include "Loader.h"
#include "Window.h"
#include "controls/ctrlBaseImage.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlMinimap.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "desktops/dskGameLobby.h"
#include "helpers/EnumRange.h"
#include "ogl/glFont.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchLayout.h"
#include "gameData/MaxPlayers.h"
#include "gameData/NationConsts.h"
#include <algorithm>
#include <mygettext/mygettext.h>
#include <vector>

namespace touch {

namespace {
    // IDs of dskGameLobby (dskGameLobby.cpp, enum CtrlIds). A test checks that the controls exist.
    constexpr unsigned idStartGame = 0;
    constexpr unsigned idReturn = 1;
    constexpr unsigned idLockTeams = 2;
    constexpr unsigned idSharedView = 3;
    constexpr unsigned idRandomSpawn = 4;
    constexpr unsigned idAddonsText = 5;
    constexpr unsigned idSettings = 6;
    constexpr unsigned idColPastPlayer = 7;
    constexpr unsigned idColSwap = 8;
    constexpr unsigned idColName = 9;
    constexpr unsigned idColRace = 10;
    constexpr unsigned idColColor = 11;
    constexpr unsigned idColTeam = 12;
    constexpr unsigned idColReady = 13;
    constexpr unsigned idColPing = 14;
    constexpr unsigned idGameName = 15;
    constexpr unsigned idExplorationText = 16;
    constexpr unsigned idExploration = 17;
    constexpr unsigned idGoodsText = 18;
    constexpr unsigned idGoods = 19;
    constexpr unsigned idGoalsText = 20;
    constexpr unsigned idGoals = 21;
    constexpr unsigned idSpeedText = 22;
    constexpr unsigned idSpeed = 23;
    constexpr unsigned idNoPreview = 24;
    constexpr unsigned idMapName = 25;
    constexpr unsigned idMiniMap = 26;
    // Controls inside of the group of a player
    constexpr unsigned idPlayerState = 27;
    constexpr unsigned idNation = 28;
    constexpr unsigned idPortrait = 29;
    constexpr unsigned idColor = 30;
    constexpr unsigned idTeam = 31;
    constexpr unsigned idReady = 32;
    constexpr unsigned idPing = 33;
    constexpr unsigned idMove = 34;
    constexpr unsigned idChatGame = 42;
    constexpr unsigned idChatLobby = 43;
    constexpr unsigned idChatEdit = 44;
    constexpr unsigned idChatTabs = 45;
    constexpr unsigned idChatTabGame = 46;
    constexpr unsigned idChatTabLobby = 47;
    constexpr unsigned idGroupFirst = 48;
    constexpr unsigned idSwapFirst = idGroupFirst + MAX_PLAYERS;

    // Measures of the page (all in GUI pixels). The shared ones (margins, gaps) are in PageTools.h.
    /// The right column (map, options) is at least / at most this wide
    constexpr int rightColumnMin = 300;
    constexpr int rightColumnMax = 420;
    /// Share of the width that the right column gets
    constexpr float rightColumnShare = 0.35f;
    /// A player card needs at least this width
    constexpr int cardMinWidth = 340;
    /// Distance between two cards (more than the distance of the lines inside of a card, so the cards stay apart)
    constexpr int cardGap = 16;
    /// Widths of the columns (rows) and of the fields of the second line (cards). A column is wider if its header or
    /// its texts need more room.
    constexpr int nationWidth = 110;
    constexpr int colorWidth = 48;
    constexpr int teamWidth = 64;
    constexpr int readyWidth = 48;
    constexpr int pingWidth = 64;
    constexpr int swapWidth = 48;
    constexpr int moveWidth = 180;
    /// The name column is at least this wide in rows (wider if the longest name needs more)
    constexpr int nameMinWidth = 160;
    /// The portrait button is the portrait (as in the classic screen) plus this border on every side, at least this
    /// wide
    constexpr int portraitBorder = 2;
    constexpr int portraitMinWidth = 40;
    /// Smallest width of a field of a card that is squeezed (the minimum for fingers)
    constexpr int cardFieldMinWidth = 40;
    /// Largest side of the map preview
    constexpr int minimapMaxSide = 260;
    /// The chat is at least this high
    constexpr int chatMinHeight = 160;
    /// A game with a chat always shows at least this many lines of messages (and the input line); the list grows with
    /// the free room up to chatMaxHeight
    constexpr int chatMinLines = 3;
    /// In the single column layout (portrait) the chat is only as small as two lines when the room is short
    constexpr int chatMinLinesNarrow = 2;
    constexpr int chatMaxHeight = 360;
    /// The scrolling areas of a game with a chat (players, map and options) show at least this much of their content
    constexpr int minScrollArea = 100;
    /// A footer button is at most this wide
    constexpr unsigned footerButtonMaxWidth = 260;

    // There is no stretching: the players, the map and the options keep their compact measures as in the classic
    // screen (only the touch minimum for fingers on the controls), whatever room there is. What is left stays empty.

    /// The button between the players and the chat that shows the map and the options instead of the players (narrow
    /// layout with little room)
    constexpr unsigned idOptionsToggle = 0xF0F7;

    enum class Mode
    {
        /// One line per player with column headers, map and options on the right
        Rows,
        /// One line per player with column headers, map and options below them (too narrow for a column next to them)
        RowsStacked,
        /// Cards below each other, map and options on the right
        CardsTwoColumns,
        /// Cards, then the map and the options, then the chat, all below each other
        OneColumn
    };

    /// The controls of one player slot (a pointer is null if the slot does not have the control)
    struct Slot
    {
        ctrlGroup* group = nullptr;
        Window* state = nullptr;
        Window* nation = nullptr;
        Window* portrait = nullptr;
        Window* color = nullptr;
        Window* team = nullptr;
        Window* ready = nullptr;
        Window* ping = nullptr;
        Window* move = nullptr;
        /// The button that swaps the slot with another one (a control of the desktop, not of the group)
        Window* swap = nullptr;
        /// Only slots with a player have more than the name
        bool used() const { return portrait != nullptr; }
        bool pingShown() const { return ping && ping->isVisible(); }
    };

    Extent ext(const int w, const int h)
    {
        return Extent(static_cast<unsigned>(std::max(1, w)), static_cast<unsigned>(std::max(1, h)));
    }

    void setPos(Window& wnd, const DrawPoint& pos)
    {
        if(wnd.getPos() != pos)
            wnd.setPos(pos);
    }

    int fontWidth(const std::string& text) { return static_cast<int>(textWidth(*NormalFont, text)); }

    /// Widths of fields next to each other (gaps not included): the preferred ones if they fit, else squeezed to
    /// between their minimum and their preferred width
    std::vector<int> fitWidths(const std::vector<int>& preferred, const std::vector<int>& minimum, const int available)
    {
        int sumPreferred = 0, sumMinimum = 0;
        for(std::size_t i = 0; i < preferred.size(); ++i)
        {
            sumPreferred += preferred[i];
            sumMinimum += minimum[i];
        }
        if(sumPreferred <= available)
            return preferred;
        const int spread = sumPreferred - sumMinimum;
        const int room = std::clamp(available - sumMinimum, 0, spread);
        std::vector<int> widths(preferred.size());
        for(std::size_t i = 0; i < preferred.size(); ++i)
            widths[i] = minimum[i] + (spread > 0 ? (preferred[i] - minimum[i]) * room / spread : 0);
        return widths;
    }

    /// Everything that the placement of the three modes needs to know
    struct Context
    {
        Desktop& dsk;
        std::vector<Slot> slots;
        int h = 0;
        int lineHeight = 0;
        /// Size of the portrait button: the portrait at its original size and the border of the button, at least the
        /// touch minimum wide and as high as the other controls (the same everywhere, so it is not out of line)
        int portraitW = 0, portraitH = 0;
        /// Width that the longest name needs (with its button), for the name column of rows
        int nameNeeded = 0;
        bool hasSwap = false, hasReady = false, hasPing = false, hasMove = false;
        /// Does a player have the control (the cards of all players have their fields at the same places)
        bool anyUsed = false, anyReady = false, anyPing = false;
        int nationW = nationWidth, colorW = colorWidth, teamW = teamWidth, readyW = readyWidth, pingW = pingWidth;
        int teamMinW = cardFieldMinWidth;
        explicit Context(Desktop& desktop) : dsk(desktop) {}

        /// Place a control (null is skipped)
        static void put(Window* wnd, const DrawPoint& pos, const Extent& size)
        {
            if(wnd)
                place(*wnd, pos, size);
        }

        /// Height of a row: all rows are as high as one with a portrait, so a computer player, a free or a closed slot
        /// look like the row of a player (the fields of all rows are equally high and at the same places)
        int rowHeight() const { return anyUsed ? portraitH : h; }

        int headerWidth(const unsigned id) const
        {
            const auto* text = dsk.getCtrl<ctrlText>(id);
            return text ? fontWidth(text->getText()) : 0;
        }

        void init()
        {
            h = static_cast<int>(pageControlHeight());
            lineHeight = static_cast<int>(NormalFont->getHeight());
            for(unsigned i = 0; i < MAX_PLAYERS; ++i)
            {
                auto* group = dsk.getCtrl<ctrlGroup>(idGroupFirst + i);
                if(!group)
                    continue;
                Slot slot;
                slot.group = group;
                slot.state = group->getCtrl<Window>(idPlayerState);
                slot.nation = group->getCtrl<Window>(idNation);
                slot.portrait = group->getCtrl<Window>(idPortrait);
                slot.color = group->getCtrl<Window>(idColor);
                slot.team = group->getCtrl<Window>(idTeam);
                slot.ready = group->getCtrl<Window>(idReady);
                slot.ping = group->getCtrl<Window>(idPing);
                slot.move = group->getCtrl<Window>(idMove);
                slot.swap = dsk.getCtrl<Window>(idSwapFirst + i);
                slots.push_back(slot);
            }
            // The portrait button as in the classic screen: the portrait at its own size and the border of the button
            portraitW = portraitMinWidth;
            portraitH = h;
            for(const Slot& slot : slots)
            {
                const auto* image = dynamic_cast<const ctrlBaseImage*>(slot.portrait);
                if(image && image->getImage())
                {
                    const Extent size = image->getImage()->getSize();
                    portraitW = std::max(portraitW, static_cast<int>(size.x) + 2 * portraitBorder);
                    portraitH = std::max(portraitH, static_cast<int>(size.y) + 2 * portraitBorder);
                }
            }
            for(const Slot& slot : slots)
            {
                if(const auto* name = dynamic_cast<const ctrlBaseText*>(slot.state); name && name->getFont())
                    nameNeeded = std::max(nameNeeded, fontWidth(name->getText()) + 2 * buttonTextPadding);
                hasSwap = hasSwap || slot.swap;
                anyUsed = anyUsed || slot.used();
                anyReady = anyReady || slot.ready;
                anyPing = anyPing || slot.pingShown();
            }
            hasReady = dsk.getCtrl<Window>(idColReady) != nullptr;
            hasPing = dsk.getCtrl<Window>(idColPing) != nullptr;
            hasMove = dsk.getCtrl<Window>(idColPastPlayer) != nullptr;

            // The columns need the room for their texts: the longest nation name, the headers
            nationW = std::max(nationWidth, headerWidth(idColRace));
            for(const auto nation : helpers::EnumRange<Nation>{})
                nationW = std::max(nationW, fontWidth(_(NationNames[nation])) + 2 * buttonTextPadding);
            colorW = std::max(colorWidth, headerWidth(idColColor));
            // The widest text of a team button is "1-2"
            teamMinW = std::max(cardFieldMinWidth, fontWidth("1-2") + 8);
            teamW = std::max({teamWidth, teamMinW, headerWidth(idColTeam)});
            readyW = std::max(readyWidth, headerWidth(idColReady));
            pingW = std::max(pingWidth, headerWidth(idColPing));
        }

        /// Width of all columns of a row except the name and the one before it (the swap column)
        int rowFixedAfterName() const
        {
            int width = pageGap + nationW + pageGap + portraitW + pageGap + colorW + pageGap + teamW;
            if(hasReady)
                width += pageGap + readyW;
            if(hasPing)
                width += pageGap + pingW;
            if(hasMove)
                width += pageGap + moveWidth;
            return width;
        }

        /// Width of a row with the smallest name column: it shows the longest name in full
        int rowMinWidth() const
        {
            return (hasSwap ? swapWidth + pageGap : 0) + std::max(nameMinWidth, nameNeeded) + rowFixedAfterName();
        }
    };

    /// Place a field of a row: left edge x relative to its parent, centered in a row of the height rowHeight
    void placeInRow(const Context& c, Window* wnd, const int x, const int top, const int rowHeight, const int width,
                    const int height)
    {
        c.put(wnd, DrawPoint(x, top + (rowHeight - height) / 2), ext(width, height));
    }

    /// Players as rows below the headers. Returns the y below the last row.
    int placeRows(Context& c, const int x, int y, const int width)
    {
        // Columns from the left, relative to x
        int cx = 0;
        const int swapX = cx;
        if(c.hasSwap)
            cx += swapWidth + pageGap;
        const int nameX = cx;
        const int nameW = std::max(1, width - c.rowFixedAfterName() - nameX);
        cx = nameX + nameW + pageGap;
        const int nationX = cx;
        cx += c.nationW + pageGap;
        const int portraitX = cx;
        cx += c.portraitW + pageGap;
        const int colorX = cx;
        cx += c.colorW + pageGap;
        const int teamX = cx;
        cx += c.teamW + pageGap;
        const int readyX = cx;
        if(c.hasReady)
            cx += c.readyW + pageGap;
        const int pingX = cx;
        if(c.hasPing)
            cx += c.pingW + pageGap;
        const int moveX = cx;

        // Headers centered over their columns (the one of the swap column is left aligned)
        const auto header = [&](const unsigned id, const bool shown, const int left, const int columnWidth,
                                const bool centered) {
            auto* text = c.dsk.getCtrl<ctrlText>(id);
            if(!text)
                return;
            text->setVisible(shown);
            if(shown)
                setPos(*text, DrawPoint(x + left + (centered ? columnWidth / 2 : 0), y));
        };
        header(idColSwap, c.hasSwap, swapX, swapWidth, false);
        header(idColName, true, nameX, nameW, true);
        header(idColRace, true, nationX, c.nationW, true);
        header(idColColor, true, colorX, c.colorW, true);
        header(idColTeam, true, teamX, c.teamW, true);
        header(idColReady, c.hasReady, readyX, c.readyW, true);
        header(idColPing, c.hasPing, pingX, c.pingW, true);
        header(idColPastPlayer, c.hasMove, moveX, moveWidth, true);
        y += c.lineHeight + pageGap;

        // All rows are alike: a free or closed slot is as high as one with a portrait, and a computer player has the
        // same fields as the player
        // Every element of a row is as high as the row and has the same top edge: the portrait button, which holds the
        // whole portrait (more than the minimum for fingers), sets the height, the other buttons are raised to it
        const int rowHeight = c.rowHeight();
        const int fieldH = rowHeight;
        for(const Slot& slot : c.slots)
        {
            c.put(slot.group, DrawPoint(x, y), ext(width, rowHeight));
            placeInRow(c, slot.swap, x + swapX, y, rowHeight, swapWidth, fieldH);
            placeInRow(c, slot.state, nameX, 0, rowHeight, nameW, fieldH);
            placeInRow(c, slot.nation, nationX, 0, rowHeight, c.nationW, fieldH);
            c.put(slot.portrait, DrawPoint(portraitX, (rowHeight - c.portraitH) / 2), ext(c.portraitW, c.portraitH));
            placeInRow(c, slot.color, colorX, 0, rowHeight, c.colorW, fieldH);
            placeInRow(c, slot.team, teamX, 0, rowHeight, c.teamW, fieldH);
            placeInRow(c, slot.ready, readyX, 0, rowHeight, c.readyW, fieldH);
            placeInRow(c, slot.ping, pingX, 0, rowHeight, c.pingW, fieldH);
            placeInRow(c, slot.move, moveX, 0, rowHeight, moveWidth, fieldH);
            y += rowHeight + pageGap;
        }
        return c.slots.empty() ? y : y - pageGap;
    }

    /// Where the fields of the cards of all players are: the same places and sizes in every card, so the cards are
    /// alike (the fields that a player does not have leave their place empty)
    struct CardPlan
    {
        struct Column
        {
            /// Left edge relative to the card (not used for the swap button, it is at the right edge)
            int x = 0;
            int width = 0;
            bool present = false;
        };
        int fieldsX = 0, fieldsW = 0;
        /// The race is next to the name (else in the second line, or in a line of its own)
        bool nationShares = true, nationInLine2 = false, nationOwnLine = false;
        Column nation, color, team, ready, ping, swap;
        /// Number of lines of the card of a player, without the line of the move box (only the slots that have one
        /// get it, see cardLines)
        int lines = 2;
        /// Width of the swap button, also in cards of slots without a player
        int swapW = swapWidth;
    };

    CardPlan makeCardPlan(const Context& c, const int width)
    {
        CardPlan plan;
        plan.fieldsX = c.portraitW + pageGap;
        plan.fieldsW = std::max(1, width - plan.fieldsX);
        const int fieldsW = plan.fieldsW;
        const int nationW = c.nationW;

        // The name is shown in full: if it does not fit next to the race in a card, the race moves in all cards (to
        // the second line, or to a line of its own if the second line is too full)
        for(const Slot& slot : c.slots)
        {
            if(!slot.used() || !slot.nation)
                continue;
            const auto* nameText = dynamic_cast<const ctrlBaseText*>(slot.state);
            const int nameNeeded = nameText && nameText->getFont() ?
                                     fontWidth(nameText->getText()) + 2 * buttonTextPadding :
                                     cardFieldMinWidth;
            if(fieldsW - pageGap - nationW < nameNeeded)
                plan.nationShares = false;
        }

        // Line 2: (race), color, team, ready, ping; the swap button at the right edge. The fields shrink if they do
        // not fit.
        struct Field
        {
            CardPlan::Column* column;
            int preferred, minimum;
        };
        std::vector<Field> fields;
        const auto minimumSum = [&fields] {
            int sum = 0;
            for(const Field& field : fields)
                sum += field.minimum + pageGap;
            return sum - pageGap;
        };
        const auto has = [&c](Window* Slot::*member) {
            return std::any_of(c.slots.begin(), c.slots.end(),
                               [member](const Slot& s) { return s.*member != nullptr; });
        };
        if(has(&Slot::color))
            fields.push_back({&plan.color, c.colorW, cardFieldMinWidth});
        if(has(&Slot::team))
            fields.push_back({&plan.team, c.teamW, c.teamMinW});
        if(c.anyReady)
            fields.push_back({&plan.ready, c.readyW, cardFieldMinWidth});
        if(c.anyPing)
            fields.push_back({&plan.ping, c.pingW, cardFieldMinWidth});
        if(c.hasSwap)
            fields.push_back({&plan.swap, swapWidth, cardFieldMinWidth});
        // The race goes into the second line if all of its fields still fit with their minimum widths
        if(!plan.nationShares)
        {
            plan.nationInLine2 = fieldsW >= minimumSum() + pageGap + nationW;
            if(plan.nationInLine2)
                fields.insert(fields.begin(), {&plan.nation, nationW, nationW});
        }
        plan.nationOwnLine = !plan.nationShares && !plan.nationInLine2;
        plan.lines = 2 + (plan.nationOwnLine ? 1 : 0);

        std::vector<int> preferred, minimum;
        for(const Field& field : fields)
        {
            preferred.push_back(field.preferred);
            minimum.push_back(field.minimum);
        }
        const int gaps = fields.empty() ? 0 : static_cast<int>(fields.size() - 1) * pageGap;
        const std::vector<int> widths = fitWidths(preferred, minimum, std::max(1, fieldsW - gaps));
        int fx = plan.fieldsX;
        for(std::size_t i = 0; i < fields.size(); ++i)
        {
            CardPlan::Column& column = *fields[i].column;
            column.present = true;
            column.width = widths[i];
            if(&column == &plan.swap)
            {
                // A control of the desktop: at the right edge of the card
                column.x = width - widths[i];
                plan.swapW = widths[i];
            } else
            {
                column.x = fx;
                fx += widths[i] + pageGap;
            }
        }
        return plan;
    }

    /// Number of lines of the card of a slot. In a savegame the move box (which of the former players this slot is)
    /// only exists for some slots (the human players). Only their cards get the extra line; a card without a move box
    /// stays as high as its fields, so the cards below it move up instead of leaving an empty line.
    int cardLines(const CardPlan& plan, const Slot& slot) { return plan.lines + (slot.move ? 1 : 0); }

    /// Smallest height of the card of a slot
    int cardMinHeight(const Context& c, const Slot& slot, const CardPlan& plan)
    {
        if(!slot.used())
            return c.h;
        const int lines = cardLines(plan, slot);
        return std::max(c.portraitH, lines * c.h + (lines - 1) * pageGap);
    }

    /// One card: the portrait left, the name and the nation right of it, below them the other fields (and the
    /// movement of savegames). Slots without a player are a single line with the name. Returns the height.
    int placeCard(Context& c, const Slot& slot, const CardPlan& plan, const int x, const int y, const int width)
    {
        const int height = cardMinHeight(c, slot, plan);
        const int fieldH = c.h;
        if(!slot.used())
        {
            int nameW = width;
            if(slot.swap)
            {
                nameW -= plan.swapW + pageGap;
                c.put(slot.swap, DrawPoint(x + width - plan.swapW, y), ext(plan.swapW, fieldH));
            }
            c.put(slot.group, DrawPoint(x, y), ext(width, height));
            c.put(slot.state, DrawPoint(0, 0), ext(nameW, fieldH));
            return height;
        }

        const int lines = cardLines(plan, slot);
        const int top = (height - (lines * fieldH + (lines - 1) * pageGap)) / 2;
        const auto lineY = [&](const int line) { return top + line * (fieldH + pageGap); };
        c.put(slot.group, DrawPoint(x, y), ext(width, height));
        c.put(slot.portrait, DrawPoint(0, (height - c.portraitH) / 2), ext(c.portraitW, c.portraitH));

        // Line 1: the name, next to the race if there is room
        const int nationW = c.nationW;
        const int nameW =
          plan.nationShares ? std::max(cardFieldMinWidth, plan.fieldsW - pageGap - nationW) : plan.fieldsW;
        c.put(slot.state, DrawPoint(plan.fieldsX, lineY(0)), ext(nameW, fieldH));
        if(plan.nationShares)
            c.put(slot.nation, DrawPoint(plan.fieldsX + nameW + pageGap, lineY(0)), ext(nationW, fieldH));

        int line2 = 1;
        if(plan.nationOwnLine)
        {
            c.put(slot.nation, DrawPoint(plan.fieldsX, lineY(1)), ext(plan.fieldsW, fieldH));
            line2 = 2;
        }
        const auto field = [&](Window* wnd, const CardPlan::Column& column) {
            if(wnd && column.present)
                c.put(wnd, DrawPoint(column.x, lineY(line2)), ext(column.width, fieldH));
        };
        if(plan.nationInLine2)
            field(slot.nation, plan.nation);
        field(slot.color, plan.color);
        field(slot.team, plan.team);
        field(slot.ready, plan.ready);
        field(slot.pingShown() ? slot.ping : nullptr, plan.ping);
        // The swap button is a control of the desktop: relative to the content, at the right edge of the card
        if(slot.swap && plan.swap.present)
            c.put(slot.swap, DrawPoint(x + plan.swap.x, y + lineY(line2)), ext(plan.swap.width, fieldH));
        // Line 3: where the player of a savegame moves to
        if(slot.move)
            c.put(slot.move, DrawPoint(plan.fieldsX, lineY(line2 + 1)), ext(plan.fieldsW, fieldH));
        return height;
    }

    /// Players as cards below each other. Returns the y below the last card.
    int placeCards(Context& c, const int x, int y, const int width)
    {
        const CardPlan plan = makeCardPlan(c, width);
        for(const Slot& slot : c.slots)
            y += placeCard(c, slot, plan, x, y, width) + cardGap;
        return c.slots.empty() ? y : y - cardGap;
    }

    /// The map with its name. Returns the y below the name (y if there is neither a map nor a name).
    int placeMap(Context& c, const int x, int y, const int width)
    {
        Window* preview = c.dsk.getCtrl<Window>(idMiniMap);
        if(!preview)
            preview = c.dsk.getCtrl<Window>(idNoPreview);
        if(preview)
        {
            // Square, centered in the column (the map keeps its proportions in it)
            const int side = std::min(width, minimapMaxSide);
            c.put(preview, DrawPoint(x + (width - side) / 2, y), ext(side, side));
            y += side + pageGap;
        }
        if(auto* name = c.dsk.getCtrl<ctrlText>(idMapName))
        {
            // Savegames have no map: then there is no name either
            setPos(*name, DrawPoint(x + width / 2, y));
            name->setMaxWidth(static_cast<unsigned short>(std::clamp(width, 1, 65535)));
            y += c.lineHeight + 2 * pageGap;
        }
        return y;
    }

    /// The options. Returns the y below the last row.
    int placeOptions(Context& c, const int x, const int y, const int width)
    {
        // Settings in the order of the classic screen from the top: speed, goals, goods at start, exploration. Check
        // boxes and the addons below them.
        const auto labelled = [&c](const unsigned label, const unsigned control) {
            return RowItem{c.dsk.getCtrl<Window>(label), {c.dsk.getCtrl<Window>(control)}};
        };
        const auto single = [&c](const unsigned control) { return RowItem{nullptr, {c.dsk.getCtrl<Window>(control)}}; };
        const std::vector<RowItem> rows = {
          labelled(idSpeedText, idSpeed), labelled(idGoalsText, idGoals),
          labelled(idGoodsText, idGoods), labelled(idExplorationText, idExploration),
          single(idRandomSpawn),          single(idLockTeams),
          single(idSharedView),           labelled(idAddonsText, idSettings),
        };
        return layoutRows(rows, x, y, static_cast<unsigned>(std::max(1, width)));
    }

    /// The map with its name, below them the options. Returns the y below the last row.
    int placeMapAndOptions(Context& c, const int x, const int y, const int width)
    {
        return placeOptions(c, x, placeMap(c, x, y, width), width);
    }

    /// The map with its name left of the options (a wide screen that is too narrow for a column next to the players).
    /// Returns the y below the lower one.
    int placeMapNextToOptions(Context& c, const int x, const int y, const int width)
    {
        // Without a map (a savegame has none) the options take the whole width
        if(!c.dsk.getCtrl<Window>(idMiniMap) && !c.dsk.getCtrl<Window>(idNoPreview))
            return placeMapAndOptions(c, x, y, width);
        const int optionsX = x + minimapMaxSide + 2 * pageMargin;
        if(width < minimapMaxSide + 2 * pageMargin + rightColumnMin)
            return placeMapAndOptions(c, x, y, width);
        const int mapBottom = placeMap(c, x, y, minimapMaxSide);
        const int optionsBottom = placeOptions(c, optionsX, y, x + width - optionsX);
        return std::max(mapBottom, optionsBottom);
    }

    /// The chat with its tabs (lobby games) and the input line. In the two column modes it is as high as it takes to
    /// end at minBottom. Returns the y below the last control (y if there is no chat, e.g. in a local game).
    int placeChat(Context& c, const int x, int y, const int width, const int minBottom)
    {
        Window* game = c.dsk.getCtrl<Window>(idChatGame);
        Window* lobby = c.dsk.getCtrl<Window>(idChatLobby);
        Window* edit = c.dsk.getCtrl<Window>(idChatEdit);
        if(!game && !lobby && !edit)
            return y;
        const int h = c.h;
        if(auto* tabs = c.dsk.getCtrl<ctrlOptionGroup>(idChatTabs))
        {
            // The group stays at the origin of the content, its buttons carry the positions
            const int half = (width - pageGap) / 2;
            c.put(tabs, DrawPoint(0, 0), ext(x + width, y + h));
            if(auto* tabGame = tabs->getCtrl<Window>(idChatTabGame))
                c.put(tabGame, DrawPoint(x, y), ext(half, h));
            if(auto* tabLobby = tabs->getCtrl<Window>(idChatTabLobby))
                c.put(tabLobby, DrawPoint(x + half + pageGap, y), ext(width - half - pageGap, h));
            y += h + pageGap;
        }
        const int editHeight = edit ? pageGap + h : 0;
        const int chatHeight = std::max(chatMinHeight, minBottom - y - editHeight);
        for(Window* chat : {game, lobby})
            c.put(chat, DrawPoint(x, y), ext(width, chatHeight));
        y += chatHeight;
        if(edit)
        {
            y += pageGap;
            c.put(edit, DrawPoint(x, y), ext(width, h));
            y += h;
        }
        return y;
    }

    /// Show the headers of the columns or hide them (cards have none)
    void hideHeaders(Desktop& dsk)
    {
        for(const unsigned id :
            {idColPastPlayer, idColSwap, idColName, idColRace, idColColor, idColTeam, idColReady, idColPing})
        {
            if(auto* text = dsk.getCtrl<Window>(id))
                text->setVisible(false);
        }
    }

    /// Smallest height of the chat block: the tabs (lobby games), at least `lines` lines of messages and the input
    int chatBlockMinHeight(const Context& c, const int lines = chatMinLines)
    {
        int height = chatListMinHeight(lines);
        if(c.dsk.getCtrl<Window>(idChatTabs))
            height += c.h + pageGap;
        if(c.dsk.getCtrl<Window>(idChatEdit))
            height += pageGap + c.h;
        return height;
    }

    /// The chat with its tabs and the input line in a block of the given height at (x, y) of the desktop (not in a
    /// scrolling area: the chat is always in view). The list of messages takes what the tabs and the input leave.
    void placeChatBlock(Context& c, const int x, const int y, const int width, const int height)
    {
        Window* game = c.dsk.getCtrl<Window>(idChatGame);
        Window* lobby = c.dsk.getCtrl<Window>(idChatLobby);
        Window* edit = c.dsk.getCtrl<Window>(idChatEdit);
        int top = y;
        if(auto* tabs = c.dsk.getCtrl<ctrlOptionGroup>(idChatTabs))
        {
            // The group stays at the origin of the desktop, its buttons carry the positions
            const int half = (width - pageGap) / 2;
            c.put(tabs, DrawPoint(0, 0), ext(x + width, y + c.h));
            if(auto* tabGame = tabs->getCtrl<Window>(idChatTabGame))
                c.put(tabGame, DrawPoint(x, top), ext(half, c.h));
            if(auto* tabLobby = tabs->getCtrl<Window>(idChatTabLobby))
                c.put(tabLobby, DrawPoint(x + half + pageGap, top), ext(width - half - pageGap, c.h));
            top += c.h + pageGap;
        }
        const int editHeight = edit ? pageGap + c.h : 0;
        const int listHeight = std::max(1, y + height - top - editHeight);
        for(Window* chat : {game, lobby})
            c.put(chat, DrawPoint(x, top), ext(width, listHeight));
        if(edit)
            c.put(edit, DrawPoint(x, top + listHeight + pageGap), ext(width, c.h));
    }

    /// The layout of a game with a chat. The players and the map with the options are two scrolling areas, the chat is
    /// not: it is directly below the players (in the narrow modes between them and the map and options), has room for
    /// at least chatMinLines lines of messages and the input line at every size, and grows with the free room. In the
    /// two column modes the players and the chat are on the left, the map and the options on the right.
    void layoutWithChat(Context& c, PageBody& players, PageBody& options, Window* toggle, bool& optionsOpen,
                        const Rect& safe, const int top, const int height, const int rowMin)
    {
        const int safeWidth = static_cast<int>(safe.getSize().x);
        const int inset = static_cast<int>(ScrollPanel::insetFor(pageMargin));
        // Width of the content of a panel over the whole width
        const int fullWidth = safeWidth - 2 * inset;
        // Two panels next to each other have their margins (and scrollbar gutters) between them
        const int columnsNeed = 4 * pageMargin + 4 * inset;
        Mode mode = Mode::OneColumn;
        if(safeWidth >= rowMin + rightColumnMin + columnsNeed)
            mode = Mode::Rows;
        else if(fullWidth >= rowMin + 2 * pageMargin)
            mode = Mode::RowsStacked;
        else if(safeWidth >= cardMinWidth + rightColumnMin + columnsNeed)
            mode = Mode::CardsTwoColumns;

        const int chatMin = chatBlockMinHeight(c);
        // The size the chat has if there is room: a list of chatMinHeight (as the classic screen has)
        const int chatPreferred = std::max(chatMin, chatMin - chatListMinHeight(chatMinLines) + chatMinHeight);
        const bool columns = mode == Mode::Rows || mode == Mode::CardsTwoColumns;
        const bool rows = mode == Mode::Rows || mode == Mode::RowsStacked;
        if(!rows)
            hideHeaders(c.dsk);

        // The widths of the contents (the area between the margins) and where the contents begin on the desktop
        int playersWidth, optionsWidth, playersPanelWidth;
        if(columns)
        {
            const int total = safeWidth - columnsNeed;
            const int leftMin = rows ? rowMin : cardMinWidth;
            optionsWidth = std::clamp(static_cast<int>(static_cast<float>(total) * rightColumnShare), rightColumnMin,
                                      rightColumnMax);
            playersWidth = total - optionsWidth;
            if(playersWidth < leftMin)
            {
                playersWidth = leftMin;
                optionsWidth = total - playersWidth;
            }
            playersPanelWidth = playersWidth + 2 * pageMargin + 2 * inset;
        } else
        {
            playersWidth = optionsWidth = std::max(1, fullWidth - 2 * pageMargin);
            playersPanelWidth = safeWidth;
        }
        const int chatX = safe.left + inset + pageMargin;

        // Place the controls in their areas: the content heights tell what each area needs
        const int playersContent =
          (rows ? placeRows(c, pageMargin, 0, playersWidth) : placeCards(c, pageMargin, 0, playersWidth)) + pageGap;
        int optionsContent;
        if(mode == Mode::RowsStacked)
            optionsContent = placeMapNextToOptions(c, pageMargin, 0, optionsWidth);
        else
            optionsContent = placeMapAndOptions(c, pageMargin, 0, optionsWidth);
        optionsContent += pageGap;

        int playersHeight, optionsHeight, chatY, chatHeight;
        int toggleY = 0;
        bool buttonMode = false;
        if(columns)
        {
            // Left: players, below them the chat; right: map and options. Compact: the chat ends where the options end
            // (or where its smallest size ends), nothing is stretched to the height of the screen.
            playersHeight =
              std::clamp(height - chatMin - pageGap, std::min(playersContent, minScrollArea), playersContent);
            optionsHeight = std::min(optionsContent, height);
            chatY = top + playersHeight + pageGap;
            const int chatBottom = std::min(top + height, std::max(chatY + chatPreferred, top + optionsHeight));
            chatHeight = std::clamp(chatBottom - chatY, chatMin, chatMaxHeight);
        } else
        {
            // Top to bottom: players, map and options, the chat at the very bottom directly above the footer. If
            // everything fits with the chat at its full size, nothing is hidden. If the room is short, the map and
            // the options (the least important part) go behind a button between the players and the chat: the
            // players get the room, the chat keeps (nearly) its full size.
            const int narrowChatMin = chatBlockMinHeight(c, chatMinLinesNarrow);
            const int perSlot = playersContent / static_cast<int>(std::max<std::size_t>(1, c.slots.size()));
            const int allFit = height - 2 * pageGap - chatPreferred;
            if(playersContent + pageGap + optionsContent <= allFit)
            {
                playersHeight = playersContent;
                optionsHeight = optionsContent;
                chatHeight = std::clamp(height - playersHeight - optionsHeight - 2 * pageGap, chatPreferred,
                                        std::max(chatPreferred, chatMaxHeight));
                chatY = top + height - chatHeight;
            } else
            {
                buttonMode = true;
                // At least two and a half slots of players stay in view; the chat takes what is above that
                const int playersMin = std::min(playersContent, perSlot * 5 / 2);
                const int chatLimit = height - c.h - 2 * pageGap - playersMin;
                chatHeight = std::clamp(chatPreferred, narrowChatMin, std::max(narrowChatMin, chatLimit));
                chatY = top + height - chatHeight;
                toggleY = chatY - pageGap - c.h;
                playersHeight = optionsHeight = std::max(1, toggleY - pageGap - top);
            }
        }

        // The panels
        const bool showOptions = buttonMode && optionsOpen;
        if(!buttonMode)
            optionsOpen = false;
        players.panel().setVisible(!showOptions);
        options.panel().setVisible(!buttonMode || showOptions);
        if(toggle)
        {
            toggle->setVisible(buttonMode);
            if(buttonMode)
            {
                place(*toggle, DrawPoint(chatX, toggleY), ext(playersWidth, c.h));
                const std::string text = showOptions ? _("Players") : _("Map and options");
                if(auto* button = dynamic_cast<ctrlBaseText*>(toggle); button && button->getText() != text)
                    button->setText(text);
            }
        }
        players.setBounds(Rect(safe.left, top, static_cast<unsigned>(playersPanelWidth),
                               static_cast<unsigned>(std::max(1, playersHeight))));
        players.setContentHeight(static_cast<unsigned>(std::max(1, playersContent)));
        if(columns)
        {
            options.setBounds(Rect(safe.left + playersPanelWidth, top,
                                   static_cast<unsigned>(safeWidth - playersPanelWidth),
                                   static_cast<unsigned>(std::max(1, optionsHeight))));
        } else
        {
            const int optionsTop = buttonMode ? top : top + playersHeight + pageGap;
            options.setBounds(
              Rect(safe.left, optionsTop, safe.getSize().x, static_cast<unsigned>(std::max(1, optionsHeight))));
        }
        options.setContentHeight(static_cast<unsigned>(std::max(1, optionsContent)));
        placeChatBlock(c, chatX, chatY, playersWidth, chatHeight);
    }
} // namespace

GameLobbyPage::GameLobbyPage(dskGameLobby& desktop) : dsk_(desktop)
{
    hasChat_ = desktop.getCtrl<Window>(idChatEdit) != nullptr;
    std::vector<unsigned> ids;
    // Everything except the footer buttons (0, 1) and the title (15); the ids in between that no control has (the
    // ones of the player controls inside of the groups, of message boxes) are skipped by the adoption
    for(unsigned id = idLockTeams; id <= idMiniMap; ++id)
    {
        if(id == idGameName)
            continue;
        // A game with a chat has two scrolling areas: the players (and the headers of their columns) and the map with
        // the options. The chat is not in one: it is always in view.
        const bool isPlayersPart = id >= idColPastPlayer && id <= idColPing;
        if(!hasChat_ || isPlayersPart)
            ids.push_back(id);
    }
    if(!hasChat_)
    {
        for(unsigned id = idChatGame; id <= idChatTabs; ++id)
            ids.push_back(id);
    }
    body_.create(desktop, pageBodyId, ids);
    // The groups of the players are created anew whenever a player changes: they land in the middle at once. The
    // buttons that swap two slots are controls of the desktop.
    body_.autoAdopt([](const unsigned id) noexcept { return id >= idGroupFirst && id < idSwapFirst + MAX_PLAYERS; });
    if(hasChat_)
    {
        std::vector<unsigned> optionIds;
        for(unsigned id = idLockTeams; id <= idMiniMap; ++id)
        {
            if(id != idGameName && !(id >= idColPastPlayer && id <= idColPing))
                optionIds.push_back(id);
        }
        optionsBody_.create(desktop, pageBodyId2, optionIds);
        // Shown only in the narrow layout with little room (see layoutWithChat)
        toggle_ = addActionButton(desktop, idOptionsToggle, _("Map and options"), [this] {
            optionsOpen_ = !optionsOpen_;
            // Show the other panel at once
            layout(dsk_);
        });
    }
}

void GameLobbyPage::layout(Desktop&)
{
    const Rect safe = hasChat_ && getKeyboardHeight() > 0 ? getSafeAreaAboveKeyboard() : getSafeArea();
    const int safeWidth = static_cast<int>(safe.getSize().x);

    // Title
    int headerBottom = safe.top + pageTopMargin;
    if(auto* title = dsk_.getCtrl<ctrlText>(idGameName))
    {
        const bool show = safe.getSize().y >= lowPageHeight;
        title->setVisible(show);
        if(show)
        {
            setPos(*title, DrawPoint(safe.left + safeWidth / 2, headerBottom));
            title->setMaxWidth(static_cast<unsigned short>(std::clamp(safeWidth - 2 * pageMargin, 1, 65535)));
            headerBottom += static_cast<int>(LargeFont->getHeight()) + pageGap;
        }
    }

    // Footer: "Return" left, "Start game" or "Ready" right, always visible
    const FooterResult footer = layoutFooter(safe, {ctrls(dsk_, {idReturn, idStartGame})}, true, footerButtonMaxWidth);

    // The middle between the title and the footer
    const int bodyHeight = std::max(1, footer.top - pageGap - headerBottom);
    Context c(dsk_);
    c.init();
    if(hasChat_)
    {
        layoutWithChat(c, body_, optionsBody_, toggle_, optionsOpen_, safe, headerBottom, bodyHeight, c.rowMinWidth());
        return;
    }
    body_.setBounds(Rect(safe.left, headerBottom, safe.getSize().x, static_cast<unsigned>(bodyHeight)));
    const int width = static_cast<int>(body_.width());

    // The mode: one line per player as long as a line fits (with the right column next to it, else with the map and
    // the options below), cards only if a line does not fit
    const int rowMin = c.rowMinWidth();
    Mode mode = Mode::OneColumn;
    if(width >= rowMin + rightColumnMin + 3 * pageMargin)
        mode = Mode::Rows;
    else if(width >= rowMin + 2 * pageMargin)
        mode = Mode::RowsStacked;
    else if(width >= cardMinWidth + rightColumnMin + 3 * pageMargin)
        mode = Mode::CardsTwoColumns;

    int contentBottom;
    if(mode == Mode::RowsStacked)
    {
        const int columnWidth = std::max(1, width - 2 * pageMargin);
        int y = placeRows(c, pageMargin, 0, columnWidth);
        y = placeMapNextToOptions(c, pageMargin, y + 2 * pageGap, columnWidth);
        contentBottom = placeChat(c, pageMargin, y + 2 * pageGap, columnWidth, 0);
    } else if(mode == Mode::OneColumn)
    {
        hideHeaders(dsk_);
        const int columnWidth = std::max(1, width - 2 * pageMargin);
        int y = placeCards(c, pageMargin, 0, columnWidth);
        y = placeMapAndOptions(c, pageMargin, y + 2 * pageGap, columnWidth);
        contentBottom = placeChat(c, pageMargin, y + 2 * pageGap, columnWidth, 0);
    } else
    {
        // The right column has its share of the width, the left one at least what its content needs
        const int leftMin = mode == Mode::Rows ? rowMin : cardMinWidth;
        int rightWidth =
          std::clamp(static_cast<int>(static_cast<float>(width) * rightColumnShare), rightColumnMin, rightColumnMax);
        int leftWidth = width - rightWidth - 3 * pageMargin;
        if(leftWidth < leftMin)
        {
            leftWidth = leftMin;
            rightWidth = width - leftWidth - 3 * pageMargin;
        }
        const int rightX = width - pageMargin - rightWidth;
        const int rightBottom = placeMapAndOptions(c, rightX, 0, rightWidth);
        int leftBottom;
        if(mode == Mode::Rows)
            leftBottom = placeRows(c, pageMargin, 0, leftWidth);
        else
        {
            hideHeaders(dsk_);
            leftBottom = placeCards(c, pageMargin, 0, leftWidth);
        }
        leftBottom = placeChat(c, pageMargin, leftBottom + 2 * pageGap, leftWidth, rightBottom);
        contentBottom = std::max(leftBottom, rightBottom);
    }
    body_.setContentHeight(static_cast<unsigned>(std::max(1, contentBottom + pageGap)));
}

} // namespace touch
