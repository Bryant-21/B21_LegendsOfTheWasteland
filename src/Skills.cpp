#include "pch.h"
#include "Skills.h"
#include "SurvivalFood.h"
#include "Catalog.h"
#include "Fo4PerksOnlyRules.h"
#include "GameIDs.h"
#include "LegacyPerksOnly.h"
#include "SettingsPage.h"
#include "SkillRules.h"
#include "../include/B21LegendsSkillsAPI.h"

#include "fusionframework/AlternateStart.h"
#include "fusionframework/Damage.h"
#include "fusionframework/FormLookup.h"
#include "fusionframework/Hooks.h"
#include "fusionframework/PerkSystem.h"
#include <Windows.h>
#undef ERROR

#include <cstring>
#include <mutex>

// FNV/FO3 skills, perks and traits. The skills are the converted legacy AVIFs
// (AVBarter .. AVUnarmed, found by EditorID in FNV.esm, which FO3.esm masters and resolves its skills through); their base values on the player are re-derived here from SPECIAL,
// the tag skills and the spent points, which the co-save keeps. Books go through FO4's own TESObjectBOOK::Read
// (BACUP writes "Advance Actor Value" on the skill); perks are the converted PERKs with their converted
// requirement conditions. FusionHUD draws the menus through include/B21LegendsSkillsAPI.h.
namespace b21lotw::skills
{
    namespace
    {
        constexpr std::array<std::string_view, kSkillCount> kEditorIDs{
            "AVBarter", "AVBigGuns", "AVEnergyWeapons", "AVExplosives", "AVLockpick", "AVMedicine", "AVMeleeWeapons",
            "AVRepair", "AVScience", "AVSmallGuns", "AVSneak", "AVSpeech", "AVThrowing", "AVUnarmed"
        };  // slot kGuns = AVSmallGuns (FO3 Small Guns), kSurvival = AVThrowing (Papyrus Guns / Survival)
        constexpr std::string_view kSkillPlugin = "FNV.esm";
        constexpr std::uint32_t kRecord = 'SKIL';
        constexpr std::uint32_t kRecordVersion = 1;
        constexpr const char* kSystem = "legends";
        constexpr std::uint32_t kLevelRecord = 'SKLV';
        constexpr std::uint32_t kLevelRecordVersion = 1;
        constexpr std::int8_t kBookAdvancesActorValue = 0x01;
        constexpr std::int8_t kBookAlreadyRead = 0x08;

        struct Perk
        {
            RE::BGSPerk* form{};
            std::string name, description, icon;
        };

        struct State
        {
            Ruleset ruleset{ Ruleset::kNone };
            bool characterPending{};
            std::uint16_t tags{};
            std::array<float, kSkillCount> allocated{};
            std::int32_t unspentPoints{}, unspentPerks{};
            std::uint64_t sequence{};
        };

        // Beside `State`, whose record is read by its exact size.
        struct Levels
        {
            std::uint32_t counted{};  // skill points and perks are paid up to this level; 0: unknown
            std::uint32_t chosen{};   // the ruleset came with the player's choice of these skills, not with the character's start
        };

        std::recursive_mutex lock;
        State state;
        Levels levels;
        // Fusion Framework's word on this character; none yet, or never with an older FusionFramework.dll.
        std::optional<bool> primary;
        bool recordLoaded{};
        std::array<RE::ActorValueInfo*, kSkillCount> values{};
        std::array<std::string, kSkillCount> names, descriptions;
        std::vector<Perk> perks;
        std::unordered_map<const RE::TESForm*, std::uint8_t> weaponSkills;
        std::array<float, 7> lastSpecial{};
        std::array<float, kSkillCount> lastBonus{};
        bool enabled{};
        // Skills from Fallout 4 stats: each skill slot's FO4 chains, every rank in nextPerk order.
        std::array<std::vector<std::vector<RE::BGSPerk*>>, kSkillCount> fo4Chains;

        namespace perksystem = fusionframework::perksystem;
        // FusionFramework [PerkSystem] legends = "fo4".
        bool Fo4Mode() { return perksystem::ModeOf(kSystem) == perksystem::Mode::kFo4; }
        // Another system is the character's primary.
        bool Resting() { return !primary.value_or(true); }
        bool Running() { return state.ruleset != Ruleset::kNone && !Resting() && !Fo4Mode(); }

        using ReadFn = bool (*)(RE::TESObjectBOOK*, RE::TESObjectREFR*);
        ReadFn originalRead{};

        RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }

        std::array<RE::ActorValueInfo*, 7> SpecialValues()
        {
            auto* av = RE::ActorValue::GetSingleton();
            if (!av) return {};
            return { av->strength, av->perception, av->endurance, av->charisma, av->intelligence, av->agility, av->luck };
        }

        float Permanent(RE::Actor& actor, const RE::ActorValueInfo* value)
        {
            return value ? actor.GetPermanentActorValue(*value) : 0.0F;
        }

        // What perks, traits and books add to a skill for good.
        float PermanentBonus(const RE::Actor& actor, const RE::ActorValueInfo& value)
        {
            return actor.GetModifier(RE::ACTOR_VALUE_MODIFIER::kPermanent, value);
        }

        std::optional<std::size_t> SlotOf(const RE::ActorValueInfo* value)
        {
            for (std::size_t slot = 0; slot < kSkillCount; ++slot)
                if (value && values[slot] == value) return slot;
            return std::nullopt;
        }

        bool Tagged(std::size_t slot) { return (state.tags >> slot) & 1; }

        std::string Description(RE::TESDescription& description, const RE::TESForm* form)
        {
            RE::BSString text;
            description.GetDescription(text, form);
            return text.c_str() ? text.c_str() : "";
        }

        unsigned Fo4Tier(RE::PlayerCharacter& player, std::size_t slot)
        {
            unsigned tier = 0;
            const auto* choices = Resting() ? perksystem::FindChoices() : nullptr;
            for (const auto& chain : fo4Chains[slot]) {
                const auto owned = std::ranges::count_if(chain, [&](RE::BGSPerk* perk) { return choices ? choices->hasFo4Rank(*perk) : player.GetPerkRank(perk) != 0; });
                tier = std::max(tier, PerkTier(static_cast<unsigned>(owned), static_cast<unsigned>(chain.size())));
            }
            return tier;
        }

        // Base value of every skill from the player's permanent SPECIAL, then each skill's permanent total capped.
        void WriteBases()
        {
            auto* player = Player();
            if (!player || state.ruleset == Ruleset::kNone) return;
            const auto special = SpecialValues();
            for (std::size_t i = 0; i < special.size(); ++i) lastSpecial[i] = special[i] ? player->GetBaseActorValue(*special[i]) : 0.0F;
            for (std::size_t slot = 0; slot < kSkillCount; ++slot) {
                auto* value = values[slot];
                if (!value) continue;
                const float governing = lastSpecial[kGoverning[slot]];
                const float learned = InitialSkill(governing, lastSpecial[kLuck], Tagged(slot)) + state.allocated[slot];
                const float derived = Running() ? 0.0F : Fo4ModeSkill(governing, lastSpecial[kLuck], player->GetLevel(), Fo4Tier(*player, slot), state.allocated[slot]);
                // Books and ModPCSkill are permanent modifiers; the skill as a whole stops at 100.
                lastBonus[slot] = PermanentBonus(*player, *value);
                player->SetBaseActorValue(*value, CappedBase(Running() ? learned : Resting() ? std::max(learned, derived) : derived, lastBonus[slot]));
            }
            legacyperks::Update();
        }

        bool Eligible(const Perk& perk, RE::PlayerCharacter& player)
        {
            const auto& data = perk.form->data;
            if (data.trait || player.GetPerkRank(perk.form) >= std::max<std::int8_t>(1, data.numRanks)) return false;
            if (player.GetLevel() < data.level) return false;
            return perk.form->perkConditions.IsTrue(&player, &player);
        }

        struct Pay
        {
            std::int32_t points{}, perks{};
        };

        // What the levels after `from`, up to `to`, give.
        Pay PayFor(RE::PlayerCharacter& player, Ruleset ruleset, std::uint32_t from, std::uint32_t to)
        {
            if (from < 1 || to <= from) return {};
            const auto special = SpecialValues();
            const auto intelligence = special[kIntelligence] ? static_cast<std::int32_t>(Permanent(player, special[kIntelligence])) : 1;
            // Adjust Gained Skill Points (Educated): BACUP moves the entry point here (FO4 never runs it).
            float bonus = 0.0F;
            RE::BGSEntryPoint::HandleEntryPoint(RE::BGSEntryPoint::ENTRY_POINT::kModInitialIngredientEffectsLearned, &player, &bonus);
            static const REL::Relocation<float (*)(std::uint32_t)> requiredXp{ ids::GetRequiredExperiencePoints };
            return { SkillPointsForXp(ruleset, intelligence, bonus, requiredXp(from), requiredXp(to)), PerksForLevels(ruleset, from, to) };
        }

        void PayLevels(RE::PlayerCharacter& player, std::uint32_t level)
        {
            const auto pay = PayFor(player, state.ruleset, levels.counted, level);
            levels.counted = std::max(levels.counted, level);
            if (pay.points <= 0 && pay.perks <= 0) return;
            state.unspentPoints += pay.points;
            state.unspentPerks += pay.perks;
            ++state.sequence;
            REX::INFO("skills: level {}: {} skill points, {} perks unspent", level, state.unspentPoints, state.unspentPerks);
        }

        void OnLevel(std::uint32_t newLevel)
        {
            auto* player = Player();
            if (!player) return;
            const std::scoped_lock guard(lock);
            if (state.ruleset == Ruleset::kNone) return;
            if (Running()) {
                levels.counted = newLevel - 1;
                return PayLevels(*player, newLevel);
            }
            // Skills from Fallout 4 stats: the level raises every skill (Fo4PerksOnlyRules.h). A resting system is paid when it
            // becomes the primary.
            if (!Resting()) levels.counted = newLevel;
            WriteBases();
        }

        // A character of these games kept on Fallout 4's own perks: no tag skills, and its levels gave no points.
        bool NeverPlayed() { return state.ruleset != Ruleset::kNone && !state.characterPending && !state.tags; }

        void PrimaryChanged(bool now)
        {
            auto* player = Player();
            const std::scoped_lock guard(lock);
            primary = now;
            if (!player || !enabled) return;
            if (now && !Fo4Mode()) {
                if (state.ruleset == Ruleset::kNone) {
                    state.ruleset = RulesetForUnsetSave(fusionframework::alternatestart::Selected().c_str());
                    state.characterPending = true;
                    levels = { 1, 1 };
                    REX::INFO("skills: the player chose these skills, ruleset {}", static_cast<int>(state.ruleset));
                } else if (NeverPlayed()) {
                    state.characterPending = true;
                    levels.counted = 1;
                }
                PayLevels(*player, player->GetLevel());
            }
            WriteBases();
        }

        bool Waiting(perksystem::Waiting& out)
        {
            auto* player = Player();
            const std::scoped_lock guard(lock);
            if (!enabled) return false;
            if (!player) return true;
            const bool unset = state.ruleset == Ruleset::kNone;
            const auto ruleset = unset ? RulesetForUnsetSave(fusionframework::alternatestart::Selected().c_str()) : state.ruleset;
            const auto level = static_cast<std::uint32_t>(player->GetLevel());
            const bool fresh = unset || NeverPlayed();
            const auto pay = PayFor(*player, ruleset, fresh ? 1 : levels.counted ? levels.counted : level, level);
            out.skillPoints = state.unspentPoints + pay.points;
            out.perks = state.unspentPerks + pay.perks;
            out.setup = fresh || state.characterPending;
            return true;
        }

        // Skills from Fallout 4 stats: the perk chart, bobbleheads (seen on the next Pip-Boy close) and the console change the stats
        // the skills derive from.
        class MenuCloseSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (!event.opening)
                    if (const auto* tasks = F4SE::GetTaskInterface()) tasks->AddTask([] {
                        const std::scoped_lock guard(lock);
                        if (!Running()) WriteBases();
                    });
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        using AnimationSpeed = float(const RE::Actor*, const RE::BGSObjectInstance&, RE::BGSEquipIndex);
        AnimationSpeed* originalAnimationSpeed{};

        // Adjust Attack Speed (Fast Shot, Slayer): BACUP moves the entry point here (FO4 has none, and no FO4 weapon asks for
        // bow zoom). Every gun and melee weapon plays its attacks at this speed.
        float WeaponAnimationSpeed(const RE::Actor* actor, const RE::BGSObjectInstance& weapon, RE::BGSEquipIndex index)
        {
            float speed = originalAnimationSpeed(actor, weapon, index);
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (actor && actor == player && weapon.object) {
                RE::BGSObjectInstance instance{ weapon.object, weapon.instanceData.get() };
                RE::BGSEntryPoint::HandleEntryPoint(RE::BGSEntryPoint::ENTRY_POINT::kModifyBowZoom, player, &instance, &speed);
            }
            return speed;
        }

        class LevelSink final : public RE::BSTEventSink<RE::LevelIncrease::Event>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::LevelIncrease::Event& event, RE::BSTEventSource<RE::LevelIncrease::Event>*) override
            {
                OnLevel(event.newLevel);
                legacyperks::Update();
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // FO4 has already raised the skill by its own 1 (plus Comprehension's Mod Book Actor Value Bonus): the rest of
        // the source game's book points follow, every copy of a book teaches (FO4 marks the form read), and the book
        // is used up, as in FNV / FO3.
        bool Read(RE::TESObjectBOOK* book, RE::TESObjectREFR* reader)
        {
            const bool advanced = originalRead(book, reader);
            auto* player = Player();
            if (!advanced || !book || reader != player || !(book->data.flags & kBookAdvancesActorValue)) return advanced;
            const std::scoped_lock guard(lock);
            const auto slot = SlotOf(book->data.teaches.actorValueToAdvance);
            if (!slot || state.ruleset == Ruleset::kNone) return advanced;
            auto* value = values[*slot];
            if (const float extra = BookPoints(state.ruleset) - 1.0F; extra != 0.0F)
                player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, *value, extra);
            WriteBases();
            book->data.flags &= ~kBookAlreadyRead;
            if (const auto* tasks = F4SE::GetTaskInterface()) tasks->AddTask([book] {
                if (auto* p = Player()) {
                    RE::TESObjectREFR::RemoveItemData remove{ book, 1 };
                    p->RemoveItem(remove);
                }
            });
            return advanced;
        }

        // FusionPapyrus (optional) keeps the skill an xNVSE SetWeaponSkill gave a weapon at runtime: FNV skill actor
        // value 32 (Barter) .. 45 (Unarmed), which is the slot plus kFnvSkillBase. It wins over the catalog.
        constexpr std::int32_t kFnvSkillBase = 32;

        std::optional<std::uint8_t> WeaponSlot(const RE::TESForm* weapon)
        {
            if (!weapon) return std::nullopt;
            using GetFn = std::int32_t (*)(std::uint32_t, std::int32_t);
            static const auto get = [] {
                const auto module = GetModuleHandleW(L"FusionPapyrus.dll");
                return module ? reinterpret_cast<GetFn>(GetProcAddress(module, "FusionPapyrus_GetWeaponSkill")) : nullptr;
            }();
            if (get)
                if (const auto slot = get(weapon->formID, -1) - kFnvSkillBase; slot >= 0 && slot < static_cast<std::int32_t>(kSkillCount))
                    return static_cast<std::uint8_t>(slot == kBigGuns ? kGuns : slot);
            const auto found = weaponSkills.find(weapon);
            if (found == weaponSkills.end()) return std::nullopt;
            return found->second;
        }

        // FNV: the skill bonus applies to every attacker's weapon skill. Creatures carry no skills (BACUP maps NPC_
        // skills only), and a player without the legacy ruleset has none either: those hits stay unscaled.
        float SkillDamage(const RE::HitData& hit)
        {
            const auto slot = WeaponSlot(hit.weapon.object);
            if (!slot || !values[*slot]) return 1.0F;
            const auto attacker = hit.aggressor.get();
            if (!attacker) return 1.0F;
            const bool player = attacker.get() == Player();
            // The primary system's damage perks scale the player's weapons, not the derived skill.
            if (player && !Running()) return 1.0F;
            const float skill = attacker->GetActorValue(*values[*slot]);
            if (!player && skill <= 0.0F) return 1.0F;
            return WeaponDamageFactor(skill);
        }

        void LoadWeaponCatalog()
        {
            for (const auto& document : catalog::Load("LegacySkills")) {
                try {
                    if (document.json.at("version") != 1 || !document.json.at("weapons").is_array())
                        throw std::runtime_error("unsupported legacy skills catalog");
                    for (const auto& row : document.json.at("weapons")) {
                        auto skill = row.at("skill").get<std::uint32_t>();
                        if (skill >= kSkillCount) throw std::runtime_error("skill slot out of range");
                        if (skill == kBigGuns) skill = kGuns;
                        weaponSkills[catalog::Require<RE::TESObjectWEAP>(row.at("weapon").get<std::string>(), "legacy skill weapon")] =
                            static_cast<std::uint8_t>(skill);
                    }
                } catch (const std::exception& error) {
                    REX::ERROR("LegacySkills/{}: {}; catalog skipped", document.owner, error.what());
                }
            }
        }

        // ---- natives ----

        template <std::size_t Slot>
        RE::ActorValueInfo* SkillValue(std::monostate) { return values[Slot]; }

        float GetPermanentValue(std::monostate, RE::Actor* actor, RE::ActorValueInfo* value)
        {
            return actor ? Permanent(*actor, value) : 0.0F;
        }

        // GECK ForceAV: the current value becomes afValue through the temporary modifier.
        void ForceValue(std::monostate, RE::Actor* actor, RE::ActorValueInfo* value, float target)
        {
            if (!actor || !value) return;
            actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, *value, target - actor->GetActorValue(*value));
        }

        // GECK ModPCSkill: a permanent change of the player's skill, kept as spent points.
        void ModPCSkill(std::monostate, RE::ActorValueInfo* value, float amount)
        {
            auto* player = Player();
            if (!player || !value) return;
            const std::scoped_lock guard(lock);
            if (const auto slot = SlotOf(value); slot && state.ruleset != Ruleset::kNone) {
                state.allocated[*slot] += amount;
                WriteBases();
            } else {
                player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, *value, amount);
            }
        }

        // ---- API ----

        // Skills derived from Fallout 4 report NONE: the UI shows no skills, perks, traits or character step. So do skills switched
        // off, where a save made with them on still brings its ruleset back (Load).
        std::int32_t ApiRuleset() { return enabled && Running() ? static_cast<std::int32_t>(state.ruleset) : 0; }

        std::int32_t ApiViewRuleset()
        {
            if (!enabled) return 0;
            return static_cast<std::int32_t>(state.ruleset == Ruleset::kNone ? RulesetForUnsetSave(fusionframework::alternatestart::Selected().c_str())
                                                                            : state.ruleset);
        }

        std::int32_t ApiSkill(std::uint32_t slot, B21LOTW_Skill* out)
        {
            auto* player = Player();
            if (!out || slot >= kSkillCount || !values[slot] || !player) return 0;
            const std::scoped_lock guard(lock);
            *out = {};
            out->size = sizeof(*out);
            out->name = names[slot].c_str();
            out->description = descriptions[slot].c_str();
            out->value = player->GetActorValue(*values[slot]);
            out->base = Permanent(*player, values[slot]);
            if (!Running()) {
                const auto special = SpecialValues();
                const auto base = [&](std::size_t i) { return special[i] ? player->GetBaseActorValue(*special[i]) : 0.0F; };
                const float learned = InitialSkill(base(kGoverning[slot]), base(kLuck), Tagged(slot)) + state.allocated[slot];
                const float bonus = PermanentBonus(*player, *values[slot]);
                const float permanent = CappedBase(learned, bonus) + bonus;
                out->value = std::min(kMaxSkill, out->value + permanent - out->base);
                out->base = permanent;
            }
            out->tagged = Tagged(slot) ? 1 : 0;
            out->used = Used(static_cast<Ruleset>(ApiViewRuleset()), slot) ? 1 : 0;
            return 1;
        }

        std::int32_t ApiMaxSkill() { return static_cast<std::int32_t>(kMaxSkill); }
        std::int32_t ApiUnspentPoints() { return state.unspentPoints; }
        std::int32_t ApiUnspentPerks() { return state.unspentPerks; }
        std::int32_t ApiGrantSkillPoints(std::int32_t points)
        {
            const std::scoped_lock guard(lock);
            if (points <= 0 || state.ruleset == Ruleset::kNone) return 0;
            state.unspentPoints += points;
            return 1;
        }
        // Polled every frame by the UI: also where a SPECIAL change (implants, perks, scripts) reaches the skills.
        // A perk or bobblehead gained or lost moves what the cap leaves for the base.
        std::uint64_t ApiSequence()
        {
            const std::scoped_lock guard(lock);
            if (auto* player = Player(); player && state.ruleset != Ruleset::kNone) {
                const auto special = SpecialValues();
                bool changed = false;
                const auto moved = [&](float& last, float now) {
                    if (now != last) changed = true;
                    last = now;
                };
                for (std::size_t i = 0; i < special.size(); ++i)
                    if (special[i]) moved(lastSpecial[i], player->GetBaseActorValue(*special[i]));
                for (std::size_t slot = 0; slot < kSkillCount; ++slot)
                    if (values[slot]) moved(lastBonus[slot], PermanentBonus(*player, *values[slot]));
                // The UI may poll off the main thread: the rewrite runs there.
                if (const auto* tasks = changed ? F4SE::GetTaskInterface() : nullptr) tasks->AddTask([] {
                    const std::scoped_lock inner(lock);
                    WriteBases();
                });
            }
            return state.sequence;
        }

        std::int32_t ApiAllocate(const std::int32_t points[B21LOTW_SKILL_COUNT])
        {
            auto* player = Player();
            if (!points || !player) return 0;
            const std::scoped_lock guard(lock);
            std::array<std::int32_t, kSkillCount> spend{};
            std::array<float, kSkillCount> base{};
            for (std::size_t slot = 0; slot < kSkillCount; ++slot) {
                spend[slot] = points[slot];
                base[slot] = values[slot] ? Permanent(*player, values[slot]) : kMaxSkill;
            }
            if (!Running() || !CanAllocate(state.ruleset, spend, base, state.unspentPoints)) return 0;
            for (std::size_t slot = 0; slot < kSkillCount; ++slot) {
                state.allocated[slot] += static_cast<float>(spend[slot]);
                state.unspentPoints -= spend[slot];
            }
            WriteBases();
            return 1;
        }

        std::uint32_t ApiPerkCount() { return static_cast<std::uint32_t>(perks.size()); }

        std::int32_t ApiPerk(std::uint32_t index, B21LOTW_Perk* out)
        {
            auto* player = Player();
            if (!out || index >= perks.size() || !player) return 0;
            const auto& perk = perks[index];
            B21LOTW_Perk full{};
            full.formID = perk.form->GetFormID();
            full.name = perk.name.c_str();
            full.description = perk.description.c_str();
            full.rank = std::max<std::int32_t>(player->GetPerkRank(perk.form), perksystem::SetAsideRank(perk.form));
            full.maxRank = std::max<std::int8_t>(1, perk.form->data.numRanks);
            full.level = perk.form->data.level;
            full.trait = perk.form->data.trait ? 1 : 0;
            full.eligible = Running() && Eligible(perk, *player) ? 1 : 0;
            full.icon = perk.icon.c_str();
            // A caller built on a version 3 header passes the struct without `icon` (size 0 there meant the same).
            full.size = std::min<std::uint32_t>(out->size ? out->size : offsetof(B21LOTW_Perk, icon), sizeof(full));
            std::memcpy(out, &full, full.size);
            return 1;
        }

        const Perk* FindPerk(std::uint32_t formID)
        {
            for (const auto& perk : perks)
                if (perk.form->GetFormID() == formID) return &perk;
            return nullptr;
        }

        std::int32_t ApiChoosePerk(std::uint32_t formID)
        {
            auto* player = Player();
            const std::scoped_lock guard(lock);
            const auto* perk = FindPerk(formID);
            if (!player || !perk || !Running() || state.unspentPerks <= 0 || !Eligible(*perk, *player)) return 0;
            // A nonzero rank is set as is; 0 adds one.
            player->AddPerk(perk->form, 0);
            --state.unspentPerks;
            WriteBases();
            REX::INFO("skills: perk {} taken (rank {})", perk->name, player->GetPerkRank(perk->form));
            return 1;
        }

        // A running alternate-start quest opens the choice itself, at its opening's own form.
        bool StartRunning()
        {
            static const REL::Relocation<bool (*)(const RE::TESQuest*)> isRunning{ ids::TESQuestIsRunning };
            static const std::array quests{ fusionframework::forms::LookupForm<RE::TESQuest>(0x800, "B21_LegendsOfTheWasteland.esp"),
                fusionframework::forms::LookupForm<RE::TESQuest>(0x801, "B21_LegendsOfTheWasteland.esp") };
            return std::ranges::any_of(quests, [](const RE::TESQuest* quest) { return quest && isRunning(quest); });
        }

        std::int32_t ApiCharacterPending() { return Running() && state.characterPending && !StartRunning() ? 1 : 0; }
        std::int32_t ApiTagSkillCount() { return kTagSkills; }
        std::int32_t ApiMaxTraits() { return MaxTraits(static_cast<Ruleset>(ApiViewRuleset())); }

        std::int32_t ApiLegacyPerksOnly()
        {
            const auto* owner = fusionframework::perksystem::ChartOwner();
            return owner && std::string_view(owner) == "legends" ? 1 : 0;
        }

        std::int32_t ApiChooseCharacter(const std::int32_t* tagSlots, std::uint32_t tagCount, const std::uint32_t* traitIDs, std::uint32_t traitCount)
        {
            auto* player = Player();
            const std::scoped_lock guard(lock);
            if (!player || !Running() || !state.characterPending || !ValidTags(state.ruleset, tagSlots, tagCount) ||
                traitCount > static_cast<std::uint32_t>(MaxTraits(state.ruleset)) || (traitCount && !traitIDs)) return 0;
            std::vector<const Perk*> traits;
            for (std::uint32_t i = 0; i < traitCount; ++i) {
                const auto* trait = FindPerk(traitIDs[i]);
                if (!trait || !trait->form->data.trait || std::ranges::find(traits, trait) != traits.end()) return 0;
                traits.push_back(trait);
            }
            state.tags = 0;
            for (std::uint32_t i = 0; i < tagCount; ++i) state.tags |= static_cast<std::uint16_t>(1u << tagSlots[i]);
            for (const auto* trait : traits) player->AddPerk(trait->form, 0);
            state.characterPending = false;
            WriteBases();
            REX::INFO("skills: tags {:#06x}, {} traits", state.tags, traits.size());
            return 1;
        }

        constexpr B21LOTW_SkillsApi api{
            sizeof(B21LOTW_SkillsApi), B21LOTW_SKILLS_API_VERSION, ApiRuleset, ApiSkill, ApiMaxSkill, ApiUnspentPoints,
            ApiUnspentPerks, ApiSequence, ApiAllocate, ApiPerkCount, ApiPerk, ApiChoosePerk, ApiCharacterPending,
            ApiTagSkillCount, ApiMaxTraits, ApiChooseCharacter, ApiGrantSkillPoints, ApiLegacyPerksOnly, survival_food::ValueOf, ApiViewRuleset
        };
    }

    void HideConvertedPerks()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) return;
        const std::array roots{ catalog::LoadedFile("FNV.esm"), catalog::LoadedFile("FO3.esm") };
        const auto isRoot = [&](const RE::TESFile* file) { return file && std::ranges::find(roots, file) != roots.end(); };
        // Converted FNV/FO3 mods (The Frontier.esm) master FNV.esm or FO3.esm.
        const auto converted = [&](const RE::TESFile* file) {
            if (isRoot(file)) return true;
            for (std::uint32_t i = 0; file->masterPtrs && i < file->masterCount; ++i)
                if (isRoot(file->masterPtrs[i])) return true;
            return false;
        };
        for (auto* perk : data->GetFormArray<RE::BGSPerk>()) {
            const RE::TESFile* owner = perk ? perk->GetFile(0) : nullptr;
            if (!owner || !perk->data.playable || perk->data.hidden || !converted(owner)) continue;
            perk->data.hidden = true;
            REX::INFO("skills: converted perk {} ({:08X}) kept off Fallout 4's perk chart", perk->GetFullName(), perk->GetFormID());
        }
    }

    bool Install()
    {
        static LevelSink levelSink;
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) return false;
        const auto config = settings::Store().Load();
        const RE::TESFile* file = catalog::LoadedFile(kSkillPlugin);
        if (!file) {
            REX::INFO("skills: {} is not loaded; skills off", kSkillPlugin);
            return true;
        }
        for (auto* value : data->GetFormArray<RE::ActorValueInfo>()) {
            if (!value || value->GetFile(0) != file) continue;
            // The virtual, not CommonLib's `formEditorID` member: that is the AE offset (0x88), OG keeps it at 0x68, so on
            // OG no skill matched and skills stayed off. A null EditorID would make string_view call strlen(nullptr).
            const char* id = value->GetFormEditorID();
            if (!id) continue;
            const std::string_view editorID = id;
            for (std::size_t slot = 0; slot < kSkillCount; ++slot) {
                if (editorID != kEditorIDs[slot] || values[slot]) continue;
                values[slot] = value;
                names[slot] = value->GetFullName();
                descriptions[slot] = Description(*value, value);
            }
        }
        if (std::ranges::count(values, nullptr) != 0) {
            REX::INFO("skills: {} lacks the converted skill actor values; skills off", kSkillPlugin);
            values = {};
            return true;
        }
        for (auto* perk : data->GetFormArray<RE::BGSPerk>()) {
            // BACUP marks every playable perk and trait hidden (FO4's chart); no FNV/FO3 source perk is playable and hidden.
            if (!perk || perk->GetFile(0) != file || !(perk->data.playable || perk->data.trait)) continue;
            perks.push_back({ perk, perk->GetFullName(), Description(*perk, perk), perk->textureName.c_str() ? perk->textureName.c_str() : "" });
        }
        LoadWeaponCatalog();
        if (!fusionframework::damage::AddHitModifier(0, SkillDamage))
            REX::ERROR("skills: weapon skill damage unavailable");
        if (!fusionframework::hooks::Install({ ids::BookRead, reinterpret_cast<void*>(&Read), reinterpret_cast<void**>(&originalRead) }, "Skill books"))
            REX::ERROR("skills: skill books give FO4's single point");
        if (!fusionframework::hooks::Install({ ids::CalcWeaponAnimationSpeed, reinterpret_cast<void*>(&WeaponAnimationSpeed),
                reinterpret_cast<void**>(&originalAnimationSpeed) }, "Attack-speed perks"))
            REX::ERROR("skills: attack-speed perks change nothing");
        if (auto* source = RE::LevelIncrease::GetEventSource()) source->RegisterSink(&levelSink);
        enabled = true;
        legacyperks::Install();
        for (std::size_t slot = 0; slot < kSkillCount; ++slot)
            for (auto key : kFo4SkillChains[slot]) {
                auto* perk = key.empty() ? nullptr : catalog::Lookup<RE::BGSPerk>(key);
                std::vector<RE::BGSPerk*> chain;
                for (; perk && std::ranges::find(chain, perk) == chain.end(); perk = perk->nextPerk) chain.push_back(perk);
                if (!chain.empty()) fo4Chains[slot].push_back(std::move(chain));
            }
        static MenuCloseSink menuCloseSink;
        if (auto* ui = RE::UI::GetSingleton()) ui->RegisterSink<RE::MenuOpenCloseEvent>(&menuCloseSink);
        if (const auto* choices = perksystem::FindChoices()) {
            static std::vector<RE::BGSPerk*> taken;
            for (const auto& perk : perks) taken.push_back(perk.form);
            choices->add(kSystem, { .perks = taken.data(), .perkCount = static_cast<std::uint32_t>(taken.size()), .primaryChanged = PrimaryChanged,
                                    .waiting = Waiting });
        }
        REX::INFO("skills: 14 skills in {}, {} perks and traits, {} weapons with a skill", kSkillPlugin, perks.size(), weaponSkills.size());
        return true;
    }

    void NewGame()
    {
        const std::scoped_lock guard(lock);
        state = {};
        levels = {};
        if (!enabled) return;
        state.ruleset = RulesetForStart(fusionframework::alternatestart::Selected().c_str());
        state.characterPending = state.ruleset != Ruleset::kNone && !Fo4Mode();
        fusionframework::perksystem::Refresh();
        REX::INFO("skills: new game, ruleset {}", static_cast<int>(state.ruleset));
    }

    // A save made before Legends was installed has no record: give it a ruleset, and the tag-skill step.
    void AdoptUnsetSave()
    {
        const std::scoped_lock guard(lock);
        if (!enabled || recordLoaded || state.ruleset != Ruleset::kNone || !Player()) return;
        state.ruleset = RulesetForUnsetSave(fusionframework::alternatestart::Selected().c_str());
        state.characterPending = !Fo4Mode();
        fusionframework::perksystem::Refresh();
        REX::INFO("skills: save without a ruleset adopts ruleset {}", static_cast<int>(state.ruleset));
    }

    void Refresh()
    {
        const std::scoped_lock guard(lock);
        if (auto* player = Player(); player && !levels.counted && state.ruleset != Ruleset::kNone) levels.counted = player->GetLevel();
        WriteBases();
        legacyperks::Update();
    }

    bool LegacyCharacter() { return state.ruleset != Ruleset::kNone && !levels.chosen; }

    RE::ActorValueInfo* SkillValueInfo(std::size_t slot) { return slot < kSkillCount ? values[slot] : nullptr; }

    float PlayerSkill(std::size_t slot)
    {
        auto* player = Player();
        return player && slot < kSkillCount && values[slot] ? player->GetActorValue(*values[slot]) : 0.0F;
    }

    std::optional<std::uint8_t> WeaponSkill(const RE::TESForm* weapon) { return WeaponSlot(weapon); }

    bool IsTagged(const RE::ActorValueInfo* skill)
    {
        const std::scoped_lock guard(lock);
        const auto slot = SlotOf(skill);
        return slot && Tagged(*slot);
    }

    void SetTagged(const RE::ActorValueInfo* skill, bool tagged)
    {
        const std::scoped_lock guard(lock);
        const auto slot = SlotOf(skill);
        if (!slot) return;
        const auto bit = static_cast<std::uint16_t>(1u << *slot);
        state.tags = tagged ? (state.tags | bit) : (state.tags & ~bit);
        WriteBases();
    }

    void Revert()
    {
        const std::scoped_lock guard(lock);
        state = {};
        levels = {};
        primary.reset();
        recordLoaded = false;
    }

    void Save(const F4SE::SerializationInterface* serialization)
    {
        const std::scoped_lock guard(lock);
        // Written while disabled too: Load keeps the record either way, so earned progress survives turning skills back on.
        // A character on another start is written too, so that AdoptUnsetSave leaves it alone.
        if (state.ruleset == Ruleset::kNone && !enabled) return;
        if (!serialization->WriteRecord(kRecord, kRecordVersion, &state, sizeof(state)) ||
            !serialization->WriteRecord(kLevelRecord, kLevelRecordVersion, &levels, sizeof(levels))) REX::ERROR("skills: co-save write failed");
    }

    bool Load(const F4SE::SerializationInterface* serialization, std::uint32_t type, std::uint32_t version, std::uint32_t length)
    {
        if (type != kRecord && type != kLevelRecord) return legacyperks::Load(serialization, type, version, length);
        const std::scoped_lock guard(lock);
        if (type == kLevelRecord) {
            Levels read{};
            if (version == kLevelRecordVersion && length == sizeof(read) && serialization->ReadRecordData(&read, sizeof(read)) == sizeof(read)) levels = read;
            else REX::ERROR("skills: co-save record of the paid levels v{} ({} bytes) unreadable", version, length);
            return true;
        }
        State loaded{};
        if (version != kRecordVersion || length != sizeof(loaded) || serialization->ReadRecordData(&loaded, sizeof(loaded)) != sizeof(loaded)) {
            REX::ERROR("skills: co-save record v{} ({} bytes) unreadable; skills reset", version, length);
            return true;
        }
        state = loaded;
        recordLoaded = true;
        return true;
    }

    bool Register(RE::BSScript::IVirtualMachine* vm)
    {
        constexpr auto script = "B21_LotW_Skills";
        vm->BindNativeMethod(script, "Barter", SkillValue<kBarter>, false, false);
        vm->BindNativeMethod(script, "BigGuns", SkillValue<kGuns>, false, false);
        vm->BindNativeMethod(script, "EnergyWeapons", SkillValue<kEnergyWeapons>, false, false);
        vm->BindNativeMethod(script, "Explosives", SkillValue<kExplosives>, false, false);
        vm->BindNativeMethod(script, "Lockpick", SkillValue<kLockpick>, false, false);
        vm->BindNativeMethod(script, "Medicine", SkillValue<kMedicine>, false, false);
        vm->BindNativeMethod(script, "MeleeWeapons", SkillValue<kMeleeWeapons>, false, false);
        vm->BindNativeMethod(script, "Repair", SkillValue<kRepair>, false, false);
        vm->BindNativeMethod(script, "Science", SkillValue<kScience>, false, false);
        vm->BindNativeMethod(script, "Guns", SkillValue<kGuns>, false, false);
        vm->BindNativeMethod(script, "Sneak", SkillValue<kSneak>, false, false);
        vm->BindNativeMethod(script, "Speech", SkillValue<kSpeech>, false, false);
        vm->BindNativeMethod(script, "Survival", SkillValue<kSurvival>, false, false);
        vm->BindNativeMethod(script, "Unarmed", SkillValue<kUnarmed>, false, false);
        vm->BindNativeMethod(script, "GetPermanentValue", GetPermanentValue, false, false);
        vm->BindNativeMethod(script, "ForceValue", ForceValue, false, false);
        vm->BindNativeMethod(script, "ModPCSkill", ModPCSkill, false, false);
        return true;
    }
}

extern "C" __declspec(dllexport) const B21LOTW_SkillsApi* B21LOTW_GetSkillsApi()
{
    return &b21lotw::skills::api;
}
