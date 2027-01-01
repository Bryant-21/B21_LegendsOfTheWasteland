#pragma once

namespace RE::BSScript { class IVirtualMachine; }

// FO3 speech challenges: the roll itself, and the chances the prompts show.
namespace b21lotw::speech
{
    bool Register(RE::BSScript::IVirtualMachine* vm);
    bool Install();
}
