#pragma once

namespace b21lotw::actor_updates
{
    // Installs fusionframework::actors (per-frame callbacks registered with actors::OnUpdate) and the base
    // actor value hooks when legacy stats are loaded. Call after every feature has registered.
    bool Install();
}
