#pragma once

#include "fusionframework/Config.h"

#include <cstddef>

namespace b21lotw::settings
{
    // Data/F4SE/Plugins/B21_LegendsOfTheWasteland.toml, written from the shipped defaults when missing.
    fusionframework::config::Store& Store();

    // The sidebar entry the page opens on (0 = Overview); the desktop preview sets it.
    inline std::size_t startPage = 0;

    // The Fusion settings page (MOD SETTINGS > BACUP > Legends of the Wasteland); call at data ready.
    void RegisterPage();
}
