#pragma once

#include <cstdint>

namespace RE::BSScript { class IVirtualMachine; }

namespace b21lotw::creature
{
    constexpr std::int32_t TargetBodyPart(std::int32_t sourcePart)
    {
        return sourcePart < 0 || sourcePart > 14 ? -1 : sourcePart < 2 ? sourcePart : sourcePart + 3;
    }

    bool Register(RE::BSScript::IVirtualMachine* vm);
}