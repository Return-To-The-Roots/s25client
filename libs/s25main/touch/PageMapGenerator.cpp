// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PageMapGenerator.h"
#include "Loader.h"
#include "RttrConfig.h"
#include "Window.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlPreviewMinimap.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "ingameWindows/iwMapGenerator.h"
#include "mapGenerator/RandomMap.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "touch/PageTools.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "touch/WindowAccess.h"
#include "touch/WindowSkin.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "libsiedler2/ErrorCodes.h"
#include "libsiedler2/prototypen.h"
#include "s25util/colors.h"
#include <boost/pointer_cast.hpp>
#include <algorithm>
#include <map>
#include <memory>
#include <mygettext/mygettext.h>
#include <stdexcept>
#include <string>
#include <vector>

namespace touch {

namespace {
    using Id = iwMapGenerator;
    using rttr::mapGenerator::MapSettings;

    // Measures of the page (all in GUI pixels). The shared ones (margins, gaps) are in PageTools.h.
    /// Size of the content when the generator is a window: preview left, settings right
    constexpr Extent preferredContent(680, 560);
    /// The column with the settings is at least this wide
    constexpr int settingsMinWidth = 340;
    /// The preview is at most this wide and high
    constexpr int previewMaxSide = 300;
    /// Share of the width that the preview column takes in two columns
    constexpr float previewWidthShare = 0.4f;
    /// From this width of the content on there are two columns (preview left, settings right)
    constexpr int twoColumnMinWidth = 560;
    /// In one column the preview is at most this part of the height of the page
    constexpr float previewMaxHeightShare = 0.35f;
    /// A full screen page shows a heading if it is at least this high
    constexpr int titleMinHeight = 560;
    /// The map is made in the second frame after the decision, so the text was on the screen before
    constexpr unsigned framesBeforeWork = 2;
    /// Alpha of the dark layer over the preview while a map is made (0 transparent, 255 black)
    constexpr unsigned waitDimAlpha = 0xB0;
    /// Space between the text "Please wait..." and the border of the preview
    constexpr int waitTextMargin = 4;

    /// Function that makes the map, set by tests
    MapMaker& customMaker()
    {
        static MapMaker maker;
        return maker;
    }

    /// Load a map for the preview, throw on error
    std::unique_ptr<libsiedler2::ArchivItem_Map> loadMapForPreview(const boost::filesystem::path& path)
    {
        libsiedler2::Archiv archive;
        if(int ec = libsiedler2::loader::loadMAP(path, archive))
            throw std::runtime_error(libsiedler2::getErrorString(ec));
        auto map = boost::dynamic_pointer_cast<libsiedler2::ArchivItem_Map>(archive.release(0));
        if(!map)
            throw std::runtime_error(_("Unexpected dynamic type of map"));
        return map;
    }

    void setPos(Window& wnd, const DrawPoint& pos)
    {
        if(wnd.getPos() != pos)
            wnd.setPos(pos);
    }

    Extent size(const int w, const int height)
    {
        return Extent(static_cast<unsigned>(std::max(1, w)), static_cast<unsigned>(std::max(1, height)));
    }

    /// The frame of the preview, a dark layer while a map is made. It is drawn over the preview.
    class PreviewOverlay : public Window
    {
    public:
        explicit PreviewOverlay(iwMapGenerator& wnd) : Window(&wnd, mapGenOverlayId, DrawPoint(0, 0), Extent(0, 0)) {}

        /// A map is made: the old picture is dimmed
        bool dim = false;
        /// The preview shows a map (it draws its own border)
        bool hasMap = false;

    protected:
        void drawImpl() override
        {
            const Rect rect = getDrawRect();
            if(dim)
                drawRectangle(rect, setAlpha(COLOR_BLACK, waitDimAlpha));
            if(!hasMap)
                draw3DBorder(rect, TextureColor::Grey, true);
        }
    };

    /// The part of the page that is not a control of the generator: it watches the settings, shows the state of the
    /// preview and makes the map
    class GeneratorWorker : public Window
    {
    public:
        explicit GeneratorWorker(iwMapGenerator& wnd) : Window(&wnd, mapGenWorkerId, DrawPoint(0, 0), Extent(0, 0)) {}

        iwMapGenerator& Owner() { return static_cast<iwMapGenerator&>(*getParent()); }

        /// The scrolling settings of the page
        PageBody body;
        /// The widths the controls had as the classic window, so their ratios stay the same from frame to frame
        std::map<const Window*, unsigned> classicWidths;
        /// The map is to be made as soon as the text "Please wait..." was shown
        bool pending = false;
        unsigned framesPending = 0;
        /// A setting changed: the map is made when the settings stayed quiet for the delay
        bool scheduled = false;
        unsigned changedAt = 0;
        /// The settings of the last frame (to find changes)
        MapSettings observed;
        /// The text of an error (before it is broken into lines)
        std::string error;
        /// The map in the preview: the file and the settings it was made with
        bool hasPreview = false;
        boost::filesystem::path previewPath;
        MapSettings previewSettings;

        /// Make the map of the shown settings now (blocks until it is done)
        void generate()
        {
            iwMapGenerator& wnd = Owner();
            pending = false;
            scheduled = false;
            framesPending = 0;
            const MapSettings shown = wnd.getShownSettings();
            observed = shown;
            MapSettings settings = shown;
            settings.makeValid();
            // The same file as the map selection makes, so "Apply" can select it right away
            const auto path = RTTRCONFIG.expandPath(s25::folders::mapsPlayed) / "Random.swd";
            auto* preview = wnd.getCtrl<ctrlPreviewMinimap>(mapGenPreviewId);
            hasPreview = false;
            previewPath.clear();
            bool shownMap = false;
            try
            {
                const MapMaker& maker = customMaker();
                const std::unique_ptr<libsiedler2::ArchivItem_Map> map =
                  maker ? maker(path, settings) : makeRealMap(path, settings);
                if(preview)
                    preview->setMap(map.get());
                shownMap = map != nullptr;
                hasPreview = true;
                previewPath = path;
                previewSettings = shown;
                error.clear();
            } catch(const std::exception& e)
            {
                if(preview)
                    preview->setMap(nullptr);
                error = std::string(_("Failed to generate random map.\nReason: ")) + e.what();
            }
            if(auto* overlay = wnd.getCtrl<PreviewOverlay>(mapGenOverlayId))
            {
                overlay->dim = false;
                overlay->hasMap = shownMap;
            }
            if(auto* button = wnd.getCtrl<ctrlButton>(mapGenGenerateId))
                button->setEnabled(true);
            layoutMapGenerator(wnd);
        }

        /// Show "Please wait..." and make the map in the second frame from now
        void start()
        {
            if(pending)
                return;
            iwMapGenerator& wnd = Owner();
            pending = true;
            scheduled = false;
            framesPending = 0;
            observed = wnd.getShownSettings();
            if(auto* overlay = wnd.getCtrl<PreviewOverlay>(mapGenOverlayId))
                overlay->dim = true;
            if(auto* button = wnd.getCtrl<ctrlButton>(mapGenGenerateId))
                button->setEnabled(false);
            layoutMapGenerator(wnd);
        }

    protected:
        void drawImpl() override
        {
            if(pending)
            {
                // Frames are drawn until the text is on the screen, then the (long) work blocks the next one
                if(++framesPending >= framesBeforeWork)
                    generate();
                return;
            }
            // Every change of a setting (also while a slider is dragged) starts the delay again
            const MapSettings shown = Owner().getShownSettings();
            const unsigned now = VIDEODRIVER.getTickCount();
            if(!sameMapGeneratorSettings(shown, observed))
            {
                observed = shown;
                changedAt = now;
                scheduled = true;
            }
            if(scheduled)
            {
                if(now - changedAt >= mapGeneratorDelayMs(shown))
                    start();
            }
        }

    private:
        static std::unique_ptr<libsiedler2::ArchivItem_Map> makeRealMap(const boost::filesystem::path& path,
                                                                        const MapSettings& settings)
        {
            rttr::mapGenerator::createRandomMap(path, settings);
            return loadMapForPreview(path);
        }
    };

    /// X and Y of the map size are equally wide with the "x" between them, in the row that was laid out as two controls
    void layoutSizeRow(Window& cbX, Window& times, Window& cbY, const int height)
    {
        const int left = cbX.getPos().x;
        const int right = cbY.getPos().x + static_cast<int>(cbY.getSize().x);
        const int y = cbX.getPos().y;
        const auto timesWidth = static_cast<int>(NormalFont->getWidth("x"));
        const int middle = timesWidth + 2 * pageGap;
        const int each = std::max(1, (right - left - middle) / 2);
        const auto h = static_cast<unsigned>(height);
        place(cbX, DrawPoint(left, y), Extent(static_cast<unsigned>(each), h));
        place(cbY, DrawPoint(right - each, y), Extent(static_cast<unsigned>(each), h));
        // The "x" is centered vertically on its position
        setPos(times, DrawPoint(left + each + (middle - timesWidth) / 2, y + height / 2));
    }
} // namespace

unsigned mapGeneratorDelayMs(const MapSettings& settings)
{
    return settings.size.x * settings.size.y >= mapGenLargeArea ? mapGenDelayLargeMs : mapGenDelayMs;
}

void setMapMaker(MapMaker maker)
{
    customMaker() = std::move(maker);
}

void setupMapGenerator(iwMapGenerator& wnd)
{
    if(!isTouchDevice())
        return;
    wnd.addPreviewMinimap(mapGenPreviewId, DrawPoint(0, 0), Extent(100, 100), nullptr);
    wnd.addTextButton(mapGenGenerateId, DrawPoint(0, 0), Extent(100, 40), TextureColor::Green2, _("Random Map"),
                      NormalFont);
    wnd.addText(mapGenStatusId, DrawPoint(0, 0), "", COLOR_YELLOW, FontStyle::CENTER, NormalFont);
    wnd.addText(mapGenTitleId, DrawPoint(0, 0), _("Map Generator"), COLOR_YELLOW, FontStyle::CENTER, LargeFont);
    wnd.addCtrl(std::make_unique<PreviewOverlay>(wnd));
    wnd.addText(mapGenWaitId, DrawPoint(0, 0), "", COLOR_YELLOW, FontStyle::CENTER, NormalFont);
    auto* worker = wnd.addCtrl(std::make_unique<GeneratorWorker>(wnd));
    worker->observed = wnd.getShownSettings();

    // Only the settings are in the scrolling body, the preview and the footer buttons (Back, Apply) stay fixed. The IDs
    // of the enum of iwMapGenerator after the two buttons are in a row.
    std::vector<unsigned> ids;
    for(unsigned id = Id::ID_txtLandscape; id <= Id::ID_cbIslands; ++id)
        ids.push_back(id);
    ids.push_back(mapGenStatusId);
    worker->body.create(wnd, pageBodyId, ids);

    WindowAccess::state(wnd).selfLayout = [&wnd] { layoutMapGenerator(wnd); };
    // The first map is made as soon as the window is on the screen
    worker->start();
}

bool handleMapGeneratorButton(iwMapGenerator& wnd, const unsigned ctrlId)
{
    if(ctrlId != mapGenGenerateId)
        return false;
    auto* worker = wnd.getCtrl<GeneratorWorker>(mapGenWorkerId);
    if(!worker)
        return false;
    worker->start();
    return true;
}

bool sameMapGeneratorSettings(const MapSettings& a, const MapSettings& b)
{
    return a.numPlayers == b.numPlayers && a.size.x == b.size.x && a.size.y == b.size.y && a.ratioGold == b.ratioGold
           && a.ratioIron == b.ratioIron && a.ratioCoal == b.ratioCoal && a.ratioGranite == b.ratioGranite
           && a.rivers == b.rivers && a.trees == b.trees && a.stonePiles == b.stonePiles && a.islands == b.islands
           && a.mountainDistance == b.mountainDistance && a.type.value == b.type.value && a.style == b.style;
}

boost::filesystem::path getMapGeneratorPreviewPath(iwMapGenerator& wnd)
{
    auto* worker = wnd.getCtrl<GeneratorWorker>(mapGenWorkerId);
    if(!worker)
        return boost::filesystem::path();
    // A map that is announced (or a change that was not made into a map yet) is made now, Apply does not wait for it
    if(worker->pending || worker->scheduled)
        worker->generate();
    if(!worker->hasPreview || !sameMapGeneratorSettings(worker->previewSettings, wnd.getShownSettings()))
        return boost::filesystem::path();
    return worker->previewPath;
}

void layoutMapGenerator(iwMapGenerator& wnd)
{
    auto* worker = wnd.getCtrl<GeneratorWorker>(mapGenWorkerId);
    if(!worker)
        return;
    const Rect content = placeSelfLaidOutWindow(wnd, preferredContent);
    const bool fullScreen = isFullScreenWindow(wnd);
    const int h = static_cast<int>(pageControlHeight());
    const int lineHeight = static_cast<int>(NormalFont->getHeight());

    // Heading of a full screen page (a window has the title bar)
    int top = content.top + (fullScreen ? pageTopMargin : 0);
    if(auto* title = wnd.getCtrl<ctrlText>(mapGenTitleId))
    {
        const bool show = fullScreen && static_cast<int>(content.getSize().y) >= titleMinHeight;
        title->setVisible(show);
        if(show)
        {
            setPos(*title, DrawPoint(content.left + static_cast<int>(content.getSize().x) / 2, top));
            top += static_cast<int>(LargeFont->getHeight()) + pageGap;
        }
    }

    // Footer: Back left, Apply right
    const FooterResult footer = layoutFooter(content, {ctrls(wnd, {Id::ID_btBack, Id::ID_btApply})}, true);
    const int areaHeight = std::max(1, footer.top - pageGap - top);
    const int areaWidth = static_cast<int>(content.getSize().x);

    auto* preview = wnd.getCtrl<ctrlPreviewMinimap>(mapGenPreviewId);
    auto* overlay = wnd.getCtrl<PreviewOverlay>(mapGenOverlayId);
    auto* generate = wnd.getCtrl<ctrlTextButton>(mapGenGenerateId);
    auto* wait = wnd.getCtrl<ctrlText>(mapGenWaitId);
    auto* status = wnd.getCtrl<ctrlText>(mapGenStatusId);
    // The button has its whole text
    const int buttonNeed = generate ? static_cast<int>(buttonTextWidth(*generate)) : 0;

    // The fixed part: the preview (square) with the button "Random Map", and the area of the scrolling settings
    int previewX, previewY = top, previewSide;
    DrawPoint buttonPos(0, top);
    int buttonWidth;
    Rect bodyRect(0, 0, 0u, 0u);
    const int previewColumn = std::min(std::clamp(static_cast<int>(static_cast<float>(areaWidth) * previewWidthShare),
                                                  std::max(mapGenPreviewMinSide, buttonNeed), previewMaxSide),
                                       areaWidth - 3 * pageMargin - settingsMinWidth);
    const bool twoColumns =
      areaWidth >= twoColumnMinWidth && previewColumn >= std::max(mapGenPreviewMinSide, buttonNeed);
    if(twoColumns)
    {
        // Preview and button in the left column, the settings scroll in the right one
        previewSide = std::max(mapGenPreviewMinSide, std::min(previewColumn, areaHeight - pageGap - h));
        previewX = content.left + pageMargin + (previewColumn - previewSide) / 2;
        buttonPos = DrawPoint(content.left + pageMargin, top + previewSide + pageGap);
        buttonWidth = previewColumn;
        const int bodyLeft = content.left + pageMargin + previewColumn;
        bodyRect = Rect(bodyLeft, top, static_cast<unsigned>(std::max(1, content.right - bodyLeft)),
                        static_cast<unsigned>(areaHeight));
    } else
    {
        // The preview above the settings, as large as the height allows (but never smaller than the minimum). If the
        // button fits next to it, it saves the height of a row.
        const int columnWidth = std::max(1, areaWidth - 2 * pageMargin);
        previewSide =
          std::clamp(std::min(columnWidth, static_cast<int>(static_cast<float>(areaHeight) * previewMaxHeightShare)),
                     mapGenPreviewMinSide, previewMaxSide);
        int blockHeight;
        if(previewSide + pageGap + buttonNeed <= columnWidth)
        {
            const int groupWidth = previewSide + pageGap + buttonNeed;
            previewX = content.left + (areaWidth - groupWidth) / 2;
            buttonPos = DrawPoint(previewX + previewSide + pageGap, top + (previewSide - h) / 2);
            buttonWidth = buttonNeed;
            blockHeight = previewSide;
        } else
        {
            buttonWidth = std::min(columnWidth, std::max(previewSide, buttonNeed));
            previewX = content.left + (areaWidth - previewSide) / 2;
            buttonPos = DrawPoint(content.left + (areaWidth - buttonWidth) / 2, top + previewSide + pageGap);
            blockHeight = previewSide + pageGap + h;
        }
        const int bodyTop = top + blockHeight + pageGap;
        bodyRect = Rect(content.left, bodyTop, content.getSize().x,
                        static_cast<unsigned>(std::max(1, footer.top - pageGap - bodyTop)));
    }
    if(preview)
        place(*preview, DrawPoint(previewX, previewY), size(previewSide, previewSide));
    if(overlay)
        place(*overlay, DrawPoint(previewX, previewY), size(previewSide, previewSide));
    if(generate)
        place(*generate, buttonPos, size(buttonWidth, h));
    if(wait)
    {
        // "Please wait..." in the middle of the preview, broken into lines of its width
        const std::string text = worker->pending ?
                                   wrapText(*NormalFont, _("Please wait..."), previewSide - 2 * waitTextMargin) :
                                   std::string();
        wait->setVisible(!text.empty());
        if(wait->getText() != text)
            wait->setText(text);
        wait->setMaxWidth(static_cast<unsigned short>(std::clamp(previewSide - 2 * waitTextMargin, 1, 65535)));
        setPos(*wait,
               DrawPoint(previewX + previewSide / 2, previewY + (previewSide - countLines(text) * lineHeight) / 2));
    }

    // The settings in the scrolling body
    worker->body.setBounds(bodyRect);
    const int width = static_cast<int>(worker->body.width());
    const int rowsWidth = std::max(1, width - 2 * pageMargin);
    int y = pageGap;
    if(status)
    {
        // An error: broken into lines of the width of the settings, its height is reserved only while there is a text
        const std::string text = wrapText(*NormalFont, worker->error, rowsWidth);
        if(status->getText() != text)
            status->setText(text);
        status->setMaxWidth(static_cast<unsigned short>(std::clamp(rowsWidth, 1, 65535)));
        status->setVisible(!text.empty());
        setPos(*status, DrawPoint(pageMargin + rowsWidth / 2, y));
        y += countLines(text) * lineHeight;
        if(!text.empty())
            y += pageGap;
    }

    // Rows of the settings: label and controls
    const auto ctrl = [&wnd](const unsigned id) { return wnd.getCtrl<Window>(id); };
    const std::vector<RowItem> rows = {
      {nullptr, {ctrl(Id::ID_cbNumPlayers)}},
      {ctrl(Id::ID_txtMapStyle), {ctrl(Id::ID_cbMapStyle)}},
      {ctrl(Id::ID_txtMapSize), {ctrl(Id::ID_cbMapSizeX), ctrl(Id::ID_cbMapSizeY)}},
      {ctrl(Id::ID_txtLandscape), {ctrl(Id::ID_cbMapType)}},
      {ctrl(Id::ID_txtMountainDist), {ctrl(Id::ID_cbMountainDist)}},
      {ctrl(Id::ID_txtIslands), {ctrl(Id::ID_cbIslands)}},
      {ctrl(Id::ID_txtGold), {ctrl(Id::ID_pgGoldRatio)}},
      {ctrl(Id::ID_txtIron), {ctrl(Id::ID_pgIronRatio)}},
      {ctrl(Id::ID_txtCoal), {ctrl(Id::ID_pgCoalRatio)}},
      {ctrl(Id::ID_txtGranite), {ctrl(Id::ID_pgGraniteRatio)}},
      {ctrl(Id::ID_txtRivers), {ctrl(Id::ID_pgRivers)}},
      {ctrl(Id::ID_txtTrees), {ctrl(Id::ID_pgTrees)}},
      {ctrl(Id::ID_txtStonePiles), {ctrl(Id::ID_pgStonePiles)}},
    };
    const int bottom = layoutRows(rows, pageMargin, y, static_cast<unsigned>(rowsWidth), &worker->classicWidths);
    // The map size is X, "x", Y
    Window* cbX = ctrl(Id::ID_cbMapSizeX);
    Window* cbY = ctrl(Id::ID_cbMapSizeY);
    Window* times = ctrl(Id::ID_txtMapSizeX);
    if(cbX && cbY && times)
        layoutSizeRow(*cbX, *times, *cbY, h);
    worker->body.setContentHeight(static_cast<unsigned>(std::max(1, bottom + pageGap)));
}

} // namespace touch
