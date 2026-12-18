# Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

# Tests of the touch screen user interface (RTTR_TOUCH_UI)

add_testcase(NAME Touch
    LIBS s25Main testHelpers testUIHelper testWorldFixtures rttr::vld
    COST 30
)
