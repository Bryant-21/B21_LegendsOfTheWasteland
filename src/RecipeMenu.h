#pragma once

namespace RE { class BGSKeyword; }

// GECK ShowRecipeMenu: FO4's CookingMenu over the converted FNV recipes of one category, opened
// on a hidden type-5 bench so the player never sits, plus the recipe outputs FO4's single created object leaves out.
namespace b21lotw::recipe_menu
{
    bool Install();
    bool Show(RE::BGSKeyword* category);
}
