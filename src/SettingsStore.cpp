#include "pch.h"
#include "SettingsPage.h"

#include "fusionframework/PluginToml.h"

namespace b21lotw::settings {
namespace {
constexpr unsigned char kShipped[] = {
#include "B21_LegendsOfTheWasteland.toml.h"
};
const std::string_view kShippedText{ reinterpret_cast<const char*>(kShipped), sizeof(kShipped) };
}

fusionframework::config::Store& Store()
{
    static fusionframework::config::Store store{ fusionframework::config::PluginTomlPath("B21_LegendsOfTheWasteland"), kShippedText };
    return store;
}
}
