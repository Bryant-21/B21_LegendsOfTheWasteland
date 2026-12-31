#pragma once

namespace RE::BSScript { class IVirtualMachine; }

namespace b21lotw::clock
{
    bool Install();
    bool Register(RE::BSScript::IVirtualMachine* vm);
    void ResetRequests();
}