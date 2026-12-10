// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "MenuHandler.hpp"

///
/// @brief Loads the menu file of ecFlowUI into the menus of the process, once for every test class.
///
/// @details Loading the file again would add its entries a second time to the same menus.
///
/// @return True when the menu file was loaded.
///
inline bool load_menus_once() {
    static const bool loaded = MenuHandler::readMenuConfigFile(ECF_TEST_UI_MENUS);
    return loaded;
}
