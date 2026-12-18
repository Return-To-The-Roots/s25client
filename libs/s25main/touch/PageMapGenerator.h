// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "mapGenerator/MapSettings.h"
#include <boost/filesystem/path.hpp>
#include <functional>
#include <memory>

class iwMapGenerator;
namespace libsiedler2 {
class ArchivItem_Map;
}

namespace touch {

// IDs of the controls the touch page adds to the map generator (behind the enum of iwMapGenerator)
constexpr unsigned mapGenPreviewId = 200;
/// "Random Map": a new random map with the same settings (the settings themselves make a new map on their own)
constexpr unsigned mapGenGenerateId = 201;
/// Text of an error (inside the scrolling settings)
constexpr unsigned mapGenStatusId = 202;
/// Invisible control that watches the settings and makes the map in a frame of its own (so the text "Please wait..." is
/// on the screen first)
constexpr unsigned mapGenWorkerId = 203;
constexpr unsigned mapGenTitleId = 204;
/// Frame of the preview, dark while a map is made (drawn over the preview)
constexpr unsigned mapGenOverlayId = 205;
/// "Please wait..." over the preview
constexpr unsigned mapGenWaitId = 206;

/// After a change of a setting the map is made when the settings were quiet for this long (ms)
constexpr unsigned mapGenDelayMs = 500;
/// The same for large maps, which take longer: more changes are collected before the page blocks
constexpr unsigned mapGenDelayLargeMs = 1000;
/// Maps with at least this many fields get the longer delay
constexpr unsigned mapGenLargeArea = 192u * 192u;
/// Smallest side of the (square) preview, also on small screens
constexpr int mapGenPreviewMinSide = 104;

/// Time in ms the settings have to stay unchanged before the map is made
unsigned mapGeneratorDelayMs(const rttr::mapGenerator::MapSettings& settings);

/// Makes the map of the settings and returns it for the preview (nullptr: made, but nothing to show). Throws on error.
/// The map is also stored in the file at the path.
using MapMaker = std::function<std::unique_ptr<libsiedler2::ArchivItem_Map>(const boost::filesystem::path&,
                                                                            const rttr::mapGenerator::MapSettings&)>;
/// Replace the function that makes the map (for tests, which must not run the real generator). An empty function
/// brings the real one back.
void setMapMaker(MapMaker maker);

/// Place all controls of the map generator for the current screen: a window with two columns (preview, settings) if it
/// fits, else a full screen page with the preview above the settings. The preview stays where it is, only the settings
/// scroll. Normally called by the window itself when it is shown and when the screen changes.
void layoutMapGenerator(iwMapGenerator& wnd);

/// Path of the map in the preview if it was made with the settings that are shown now, else an empty path. A map that
/// is not made yet (a setting changed a moment ago, or the map is just about to be made) is made now.
boost::filesystem::path getMapGeneratorPreviewPath(iwMapGenerator& wnd);

/// Are all settings that a map is made from the same? (not the name and the author)
bool sameMapGeneratorSettings(const rttr::mapGenerator::MapSettings& a, const rttr::mapGenerator::MapSettings& b);

} // namespace touch
