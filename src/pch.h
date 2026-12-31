#pragma once
#include <RE/Fallout.h>
#include "fusionframework/PapyrusCompat.h"

// CommonLib gives RE::Actor and RE::BGSScene no TYPE_ID, so they inherit ObjectReference's/Form's and the VM rejects
// natives whose scripts declare Actor/Scene ("does not match existing signature").
namespace RE::BSScript
{
    template <>
    [[nodiscard]] constexpr std::uint32_t GetVMTypeID<Actor>() noexcept { return static_cast<std::uint32_t>(ENUM_TYPE_ID::kActor); }
    template <>
    [[nodiscard]] constexpr std::uint32_t GetVMTypeID<BGSScene>() noexcept { return static_cast<std::uint32_t>(ENUM_TYPE_ID::kScene); }
}
#include <F4SE/F4SE.h>
#include <REL/Relocation.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>