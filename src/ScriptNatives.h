#pragma once

namespace F4SE { class SerializationInterface; }
namespace RE::BSScript { class IVirtualMachine; }

// B21_LotW_Script: the radio natives behind the GECK radio commands BACUP lowers to.
namespace b21lotw::script
{
    bool Register(RE::BSScript::IVirtualMachine* vm);
    void Revert();
    void Save(const F4SE::SerializationInterface* serialization);
    // True when the record was one of this module's.
    bool Load(const F4SE::SerializationInterface* serialization, std::uint32_t type, std::uint32_t version, std::uint32_t length);
    // kPostLoadGame: the load re-registers every aliased transmitter, so the silenced ones are unregistered again.
    void PostLoad();
}
