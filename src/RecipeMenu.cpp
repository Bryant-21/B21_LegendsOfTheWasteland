#include "pch.h"
#include "RecipeMenu.h"
#include "RecipeMenuRules.h"
#include "Catalog.h"

#include "fusionui/fo4/MenuRefs.h"

#include <RE/N/NEW_REFR_DATA.h>

#undef ERROR

namespace b21lotw::recipe_menu
{
    namespace
    {
        // B21_LegendsOfTheWasteland.esp B21_LotW_RecipeMenuBench: FURN, WBDT Alchemy (ShowCraftingMenu -> CookingMenu), no model.
        constexpr auto kBench = "000803:B21_LegendsOfTheWasteland.esp";
        constexpr auto kMenu = "CookingMenu";

        struct Output
        {
            RE::TESBoundObject* item;
            std::int32_t count;
        };

        RE::TESFurniture* bench{};
        RE::ObjectRefHandle proxy;
        std::unordered_map<const RE::BGSConstructibleObject*, std::vector<Output>> extraOutputs;

        void DestroyProxy()
        {
            if (auto ref = proxy.get()) {
                ref->Disable();
                ref->MarkAsDeleted();
            }
            proxy = {};
        }

        void LoadCatalog(const nlohmann::json& json)
        {
            for (const auto& recipe : json.at("extra_outputs")) {
                auto* cobj = catalog::Require<RE::BGSConstructibleObject>(recipe.at("recipe"), "recipe");
                std::vector<Output> outputs;
                for (const auto& item : recipe.at("items")) {
                    outputs.push_back({ catalog::Require<RE::TESBoundObject>(item.at("item"), "recipe output"), item.at("count").get<std::int32_t>() });
                }
                extraOutputs[cobj] = std::move(outputs);
            }
        }

        struct Sinks final :
            RE::BSTEventSink<RE::ItemCrafted::Event>,
            RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::ItemCrafted::Event& event, RE::BSTEventSource<RE::ItemCrafted::Event>*) override
            {
                const auto found = event.workbench == bench ? extraOutputs.find(event.recipe) : extraOutputs.end();
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (found != extraOutputs.end() && player) {
                    for (const auto& output : found->second) {
                        player->AddObjectToContainer(output.item, nullptr, output.count, nullptr, RE::ITEM_REMOVE_REASON::kNone);
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }

            // The close event fires with the menu still alive; the bench goes once it is released.
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (!event.opening && event.menuName == kMenu && proxy) F4SE::GetTaskInterface()->AddTask(DestroyProxy);
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        Sinks sinks;

        using Advance = void (*)(RE::IMenu*, float, std::uint64_t);
        Advance originalAdvance{};

        // FinishQueuedHide: the engine's own close (queueHide off, hiding on, kHide); the menu's destructor runs ShutdownMenu.
        void AdvanceCooking(RE::IMenu* menu, float delta, std::uint64_t time)
        {
            originalAdvance(menu, delta, time);
            auto& workbench = static_cast<RE::WorkbenchMenuBase&>(*menu);
            const auto ref = proxy.get();
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!ref || workbench.workbenchRef.get() != ref.get() || !player ||
                !FinishQueuedHide(workbench.queueHide, workbench.hiding, std::to_underlying(player->DoGetSitSleepState())))
                return;
            workbench.queueHide = false;
            workbench.hiding = true;
            if (auto* queue = RE::UIMessageQueue::GetSingleton()) queue->AddMessage(kMenu, RE::UI_MESSAGE_TYPE::kHide);
        }

        void HookAdvance()
        {
            // write_vfunc publishes the slot before it returns the original: store it first, the menus keep running.
            REL::Relocation<std::uintptr_t> table{ RE::VTABLE::CookingMenu[0] };
            originalAdvance = reinterpret_cast<Advance>(reinterpret_cast<const std::uintptr_t*>(table.address())[4]);
            table.write_vfunc(4, AdvanceCooking);
        }
    }

    bool Install()
    {
        static bool installed{};
        if (installed) return true;
        bench = catalog::Lookup<RE::TESFurniture>(kBench);
        auto* ui = RE::UI::GetSingleton();
        if (!bench || !ui || !F4SE::GetTaskInterface()) {
            REX::ERROR("recipe menu: bench {} missing", kBench);
            return false;
        }
        for (const auto& document : catalog::Load("Recipes")) {
            try {
                LoadCatalog(document.json);
            } catch (const std::exception& error) {
                REX::ERROR("Recipes/{}: {}; catalog skipped", document.owner, error.what());
            }
        }
        RE::ItemCrafted::RegisterSink(&sinks);
        ui->RegisterSink<RE::MenuOpenCloseEvent>(&sinks);
        HookAdvance();
        installed = true;
        REX::INFO("recipe menu ready; {} converted recipes with extra outputs", extraOutputs.size());
        return true;
    }

    bool Show(RE::BGSKeyword* category)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->parentCell : nullptr;
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!bench || !category || !cell || !cell->IsAttached() || !handler || fusionui::fo4::menurefs::IsOpen(kMenu)) return false;
        DestroyProxy();
        RE::NEW_REFR_DATA data;
        data.object = bench;
        const auto& at = player->data.location;
        data.location = { at.x, at.y, at.z };
        data.direction = { 0.0F, 0.0F, player->data.angle.z };
        data.initializeScripts = false;
        if (cell->IsInterior()) data.interior = cell;
        else data.world = cell->worldSpace;
        data.extra.reset(new RE::ExtraDataList());
        proxy = handler->CreateReferenceAtLocation(data);
        const auto ref = proxy.get();
        if (!ref) return false;
        // The menu lists the COBJs whose BNAM the bench ref has (ref keywords count: ApplyKeywordOverrides).
        ref->AddKeyword(category);
        RE::UIUtils::ShowCraftingMenu(ref.get());
        return true;
    }
}
