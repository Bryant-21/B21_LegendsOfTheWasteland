#include "SettingsPage.h"
#include "UiText.h"

#include "fusionui/FusionUI.h"
#include "fusionui/Settings.h"
#include "fusionui/modern/SkinWidgets.h"
#include "fusionui/modern/Theme.h"
#include "fusionui/modern/Widgets.h"

#include <imgui.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace b21lotw::settings
{
    namespace
    {
        namespace theme = fusionui::modern::theme;
        namespace w = fusionui::modern::w;
        namespace icon = fusionui::modern::icon;
        using fusionframework::config::Document;

        // Every key is a [Features] switch that ships on.
        struct Row
        {
            const char* key;
            std::string label, help;
        };
        struct Group
        {
            std::string title;
            std::vector<Row> rows;
        };
        // A feature page: a feature's own switch, or its groups of switches.
        struct Category
        {
            const char* id;
            std::string title, summary;
            const char* glyph;
            std::vector<Row> masters;
            std::vector<Group> groups;
        };

        // Built per call, so a language change shows at once.
        std::vector<Category> Categories()
        {
            return {
                {"@skills", i18n::Text("Skills"), i18n::Text("FNV/FO3 skills, perks and traits"), icon::Star,
                 {{"bSkills", i18n::Text("FNV/FO3 skills, perks and traits"),
                   i18n::Text("For a character on the legends.fnv / legends.fo3 start: skill points at level-up, skill books and weapon skill damage. Fusion HUD draws the menus; Fusion's Perks page picks the character's perk system.")}},
                 {}},
                {"@combat", i18n::Text("Combat"), i18n::Text("Weapons, actor stats and radiation"), icon::Weapon,
                 {},
                 {{i18n::Text("Weapons"),
                   {{"bCreatureWeapons", i18n::Text("Creature weapons"), i18n::Text("Converted creatures attack with their own weapons.")},
                    {"bLegacyWeaponAmmo", i18n::Text("Legacy weapon ammo"), i18n::Text("Converted weapons use their FNV/FO3 ammo.")}}},
                  {i18n::Text("Actors"), {{"bLegacyStats", i18n::Text("Legacy actor stats"), i18n::Text("FNV/FO3 actor stat formulas.")}}},
                  {i18n::Text("Effects"),
                   {{"bFnvRadiation", i18n::Text("FNV radiation"), i18n::Text("Radiation as in Fallout New Vegas.")},
                    {"bFnvImageSpace", i18n::Text("FNV image spaces"), i18n::Text("Converted image-space effects.")}}}}},
                {"@world", i18n::Text("World"), i18n::Text("Crafting and scripted sequences"), icon::World,
                 {},
                 {{i18n::Text("Crafting"),
                   {{"bRecipeMenu", i18n::Text("Recipe menus"),
                     i18n::Text("Workbench, campfire and reloading bench recipes, with multi-output recipes such as ammo breakdown.")}}},
                  {i18n::Text("Scripts"), {{"bPropertySequences", i18n::Text("Property sequences"), i18n::Text("Converted scripted property sequences.")}}}}},
                {"@casino", i18n::Text("Casino"), i18n::Text("Caravan, blackjack, roulette and slots"), icon::Dice,
                 {{"bMinigames", i18n::Text("Casino and Caravan"), i18n::Text("Caravan, blackjack, roulette and slots; Fusion HUD draws the tables.")}},
                 {}},
            };
        }

        void DrawRow(const Document& d, const Row& row)
        {
            ImGui::PushID(row.key);
            const bool on = d.GetBool("Features", row.key, true);
            w::BeginRow(row.label, !on);
            if (w::Switch("##on", on)) Store().Update([&](Document& doc) { doc.Set("Features", row.key, !on); });
            w::EndRow(row.help);
            ImGui::PopID();
        }

        // Vehicles' overview tile.
        bool Tile(const Category& category, float width)
        {
            namespace skin = w::skin;
            const auto accent = skin::Active() ? skin::P().accent : theme::Accent;
            const auto ink = skin::Active() ? skin::P().text : theme::Text;
            const auto dim = skin::Active() ? skin::P().dim : theme::Muted;
            const float font = ImGui::GetFontSize(), height = std::max(theme::Px(62), font * 2.8F);
            const auto a = ImGui::GetCursorScreenPos();
            const ImVec2 b{a.x + width, a.y + height};
            const bool pressed = ImGui::InvisibleButton(category.id, {width, height}, ImGuiButtonFlags_EnableNav);
            const bool hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(a, b, theme::Backdrop(skin::Active() ? skin::P().field : theme::Surface));
            draw->AddRect(a, b, hot ? accent : skin::Active() ? skin::P().faint : theme::Border);
            const float mid = (a.y + b.y) * 0.5F, x = a.x + theme::Px(52);
            auto* icons = theme::CurrentFonts().body;
            draw->AddText(icons, font, {a.x + theme::Px(16), mid - font / 2}, accent, category.glyph);
            draw->PushClipRect(a, {b.x - theme::Px(30), b.y}, true);
            draw->AddText({x, mid - font - theme::Px(2)}, hot ? accent : ink, category.title.c_str());
            draw->AddText({x, mid + theme::Px(2)}, dim, category.summary.c_str());
            draw->PopClipRect();
            draw->AddText(icons, font, {b.x - theme::Px(24), mid - font / 2}, accent, icon::Right);
            return pressed;
        }

        class Page final : public fusionui::Client
        {
        public:
            void Index()
            {
                std::vector<fusionui::SettingsEntry> entries;
                for (const auto& category : Categories()) {
                    for (const auto& row : category.masters) entries.push_back({row.label, category.title, row.help, category.id});
                    for (const auto& group : category.groups)
                        for (const auto& row : group.rows) entries.push_back({row.label, category.title, row.help, category.id});
                }
                fusionui::SetSettingsIndex(*this, entries);
            }

            void Select(std::size_t index)
            {
                selected_ = index;
                searching_ = false;
                resetScroll_ = true;
            }

            void DrawSettingsNavigation(const fusionui::FrameContext&) override
            {
                if (w::NavigationItem("##overview", i18n::Text("Overview").c_str(), "\xEF\x80\x95", !searching_ && selected_ == 0)) Select(0);
                std::size_t i = 0;
                for (const auto& category : Categories()) {
                    ++i;
                    if (w::NavigationItem(category.id, category.title.c_str(), category.glyph, !searching_ && selected_ == i)) Select(i);
                }
            }

            void Draw(const fusionui::FrameContext&) override
            {
                theme::SyncColors();
                const auto categories = Categories();
                if (const auto query = fusionui::SettingsSearch(); query != header_) {
                    header_ = query;
                    searching_ = !query.empty();
                    resetScroll_ = true;
                }
                if (const auto jump = fusionui::TakeSettingsJump(*this)) {
                    for (std::size_t i = 0; i < categories.size(); ++i)
                        if (jump->page == categories[i].id) Select(i + 1);
                }
                if (!ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
                    const auto count = categories.size() + 1;
                    if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) Select((selected_ + 1) % count);
                    if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false)) Select((selected_ + count - 1) % count);
                }
                ImGui::SetCursorPos({theme::Px(24), theme::Px(20)});
                ImGui::BeginChild("legendsSettings", {-theme::Px(24), -theme::Px(16)});
                if (std::exchange(resetScroll_, false)) ImGui::SetScrollY(0);
                const auto d = Store().Load();
                if (searching_) {
                    w::Title(i18n::Text("Legends of the Wasteland"));
                    bool found = false;
                    for (const auto& category : categories) {
                        bool heading = false;
                        const auto hit = [&](const Row& row) {
                            if (!fusionui::SettingsMatches(row.label, row.help)) return;
                            if (!heading) w::Heading(category.title);
                            heading = found = true;
                            DrawRow(d, row);
                        };
                        std::ranges::for_each(category.masters, hit);
                        for (const auto& group : category.groups) std::ranges::for_each(group.rows, hit);
                    }
                    if (!found) w::Muted(i18n::Text("No matching Legends of the Wasteland settings."));
                } else if (selected_ == 0 || selected_ > categories.size()) {
                    Overview(categories);
                } else {
                    DrawCategory(d, categories[selected_ - 1]);
                }
                ImGui::EndChild();
            }

        private:
            void Overview(const std::vector<Category>& categories)
            {
                w::Title(i18n::Text("Legends of the Wasteland"));
                w::Muted(i18n::Text("Changes apply the next time Fallout 4 starts. Each feature only runs for a converted mod that ships its catalog."));
                ImGui::Dummy({0, theme::Px(4)});
                const float width = ImGui::GetContentRegionAvail().x, gap = theme::Px(12);
                const int columns = width > theme::Px(760) ? 2 : 1;
                const float tile = columns == 2 ? (width - gap) / 2 : width;
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {gap, theme::Px(8)});
                std::size_t i = 0;
                for (const auto& category : categories) {
                    if (columns == 2 && i % 2) ImGui::SameLine();
                    ++i;
                    if (Tile(category, tile)) Select(i);
                }
                ImGui::PopStyleVar();
            }

            static void DrawCategory(const Document& d, const Category& category)
            {
                w::Title(category.title);
                w::Muted(i18n::Text("Changes apply the next time Fallout 4 starts."));
                for (const auto& row : category.masters) DrawRow(d, row);
                for (const auto& group : category.groups) {
                    w::Heading(group.title);
                    for (const auto& row : group.rows) DrawRow(d, row);
                }
            }

            std::size_t selected_ = 0;
            bool searching_ = false, resetScroll_ = false;
            std::string header_;
        };
        Page page;
    }

    void RegisterPage()
    {
        (void)Store().Load();  // writes the shipped TOML on first run
        fusionui::Register(page, {.name = "B21_LegendsOfTheWastelandSettings", .settings = true, .settingsLabel = "Legends of the Wasteland",
                                  .settingsIcon = "\xEF\x9E\xB9" /* f7b9 radiation */, .settingsCategory = "BACUP",
                                  .settingsReset = [] { Store().Reset(); }});
        page.Index();
        page.Select(startPage);
    }
}
