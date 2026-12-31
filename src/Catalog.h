#pragma once

#include "fusionframework/Config.h"
#include "fusionframework/FormLookup.h"
#include "fusionframework/Paths.h"

#include <nlohmann/json.hpp>

namespace b21lotw::catalog
{
    // Converted mods install loose catalogs here; MO2 and manual installs both merge them into one folder.
    inline const std::filesystem::path kRoot{ fusionframework::paths::GameRoot() / "Data/F4SE/Plugins/B21_LegendsOfTheWasteland" };

    using fusionframework::forms::LoadedFile;

    // "XXXXXX:Plugin.esm" -> loaded form, or nullptr when malformed, unloaded or of another type.
    template <class T = RE::TESForm>
    T* Lookup(std::string_view key)
    {
        if (key.size() < 8 || key[6] != ':') return nullptr;
        std::uint32_t local{};
        const auto [end, error] = std::from_chars(key.data(), key.data() + 6, local, 16);
        if (error != std::errc{} || end != key.data() + 6 || local == 0) return nullptr;
        return fusionframework::forms::LookupForm<T>(local, key.substr(7));
    }

    template <class T>
    T* Require(std::string_view key, std::string_view what)
    {
        auto* form = Lookup<T>(key);
        if (!form) throw std::runtime_error(std::format("{} {} is missing or has the wrong type", what, key));
        return form;
    }

    // Constrained so a std::string argument picks the string_view overload instead of converting to json.
    template <class T, class Json>
        requires std::same_as<Json, nlohmann::json>
    T* Require(const Json& value, std::string_view what)
    {
        return Require<T>(value.template get_ref<const std::string&>(), what);
    }

    struct Document
    {
        std::string owner;  // owning output plugin, e.g. "FalloutNV - Converted.esm"
        nlohmann::json json;
    };

    // Every parseable `<owner><suffix>` in kRoot/<folder> whose owner plugin is loaded. A converted mod
    // whose plugin is disabled leaves its loose catalog behind; skipping it keeps the others working.
    // `suffix` ".json" names the owner with its extension; ".creature-weapons.json" names only its stem.
    inline std::vector<Document> Load(std::string_view folder, std::string_view suffix = ".json")
    {
        std::vector<Document> documents;
        const auto directory = folder.empty() ? kRoot : kRoot / std::filesystem::path(std::string(folder));
        std::error_code ec;
        if (!std::filesystem::is_directory(directory, ec)) return documents;
        std::vector<std::filesystem::path> paths;
        for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
            auto name = fusionframework::config::Utf8(entry.path().filename());
            if (entry.is_regular_file(ec) && name.size() > suffix.size() &&
                _stricmp(name.c_str() + name.size() - suffix.size(), std::string(suffix).c_str()) == 0) {
                paths.push_back(entry.path());
            }
        }
        std::ranges::sort(paths);
        for (const auto& path : paths) {
            const auto name = fusionframework::config::Utf8(path.filename());
            const auto owner = name.substr(0, name.size() - suffix.size());
            const bool loaded = suffix == ".json" ? LoadedFile(owner) != nullptr :
                LoadedFile(owner + ".esm") || LoadedFile(owner + ".esp") || LoadedFile(owner + ".esl");
            if (!loaded) {
                REX::INFO("{}: {} skipped, its plugin is not loaded", folder.empty() ? "catalog" : folder, name);
                continue;
            }
            std::ifstream stream(path, std::ios::binary);
            auto json = nlohmann::json::parse(stream, nullptr, false);
            if (json.is_discarded() || !json.is_object()) {
                REX::ERROR("{}: {} is not a JSON object; skipped", folder.empty() ? "catalog" : folder, name);
                continue;
            }
            documents.push_back({ owner, std::move(json) });
        }
        return documents;
    }
}
