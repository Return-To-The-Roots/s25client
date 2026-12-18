// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
// Copyright (C) 2013 - 2021 Nevik Rehnel (hai.kataker at gmx.de)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwTextfile.h"
#include "Loader.h"
#include "RttrConfig.h"
#include "controls/ctrlMultiline.h"
#include "files.h"
#include "helpers/containerUtils.h"
#include "touch/TouchUi.h"
#include "gameData/const_gui_ids.h"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <mygettext/mygettext.h>
#include <mygettext/utils.h>
#include <sstream>

namespace bfs = boost::filesystem;

/**
 *  Konstruktor von @p iwTextfile.
 *
 *  @todo Das Fenster ist zu klein, um 80 Zeichen pro Zeile darstellen zu
 *        koennen. Ein horizontaler Scrollbalken fuer 640x480 waere nicht
 *        schlecht.
 */
iwTextfile::iwTextfile(const std::string& filename, const std::string& title)
    // On a narrow touch device the window is made as wide as the screen (the text wraps at its width)
    : IngameWindow(CGI_README, IngameWindow::posLastOrCenter, touch::fitClassicWindowSize(Extent(640, 480)), title,
                   LOADER.getImageN("resource", 41))
{
    ctrlMultiline* text =
      addMultiline(2, DrawPoint(10, 20), Extent(getSize().x - 20, getSize().y - 30), TextureColor::Green1, NormalFont);

    // Pfad mit gewählter Sprache auswählen
    std::vector<bfs::path> paths;
    const bfs::path basePath = RTTRCONFIG.expandPath(s25::folders::texte);
    for(const auto& folderName : mygettext::getPossibleFoldersForLangCode(mygettext::setlocale(0, nullptr)))
        paths.push_back(basePath / folderName / filename);
    paths.push_back(basePath / filename);

    const auto existingFilePath = helpers::findIf(paths, [](const auto& path) { return bfs::exists(path); });
    boost::nowide::ifstream file;
    if(existingFilePath != paths.end())
        file.open(*existingFilePath);
    if(!file)
    {
        text->addString((boost::format(_("The file was not found!")) % filename).str(), COLOR_RED, false);
    } else
    {
        std::stringstream stream;
        stream << file.rdbuf();
        text->addString(stream.str(), COLOR_YELLOW, false);
    }

    text->setWidth(text->getContentSize().x);
    setIwSize(Extent(text->getSize().x, getIwSize().y));
}
