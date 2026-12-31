#include "pch.h"
#include "GameIDs.h"
#include "PropertySequences.h"
#include "PropertySequenceRules.h"
#include "Catalog.h"

#include <limits>
#include <bit>
#include "fusionframework/Hooks.h"
#undef ERROR
#undef min
#undef max

namespace b21lotw::property_sequences
{
    namespace
    {
        struct Context
        {
            void* character;
            void* rootBehavior;
            void* behavior;
            std::byte remaining[0x48];
        };
        static_assert(sizeof(Context) == 0x60);

        struct Node
        {
            std::byte base[0x30];
            std::uintptr_t userData;
            std::uintptr_t name;
            std::uint16_t id;
            std::uint8_t cloneState;
            std::uint8_t type;
            std::uint32_t padding;
            void* info;
        };
        static_assert(sizeof(Node) == 0x50);

        struct SequenceGenerator
        {
            Node node;
            std::byte generator[0x38];
            const char* sequence;
            std::uint8_t blendMode;
            std::byte padding1[3];
            float percent;
            std::uint8_t timeMode;
            std::byte padding2[3];
            float timePercent;
            std::byte events[0x10];
            float time;
            bool delayedActivate;
            bool looping;
            std::byte padding3[2];
        };
        static_assert(offsetof(SequenceGenerator, time) == 0xB0);
        static_assert(sizeof(SequenceGenerator) == 0xB8);

        struct RecursionParameters
        {
            float blendWeight;
            float motionWeight;
            std::uint16_t userData;
            std::uint8_t inactiveAndDepth;
            bool useNodeMap;
        };
        static_assert(sizeof(RecursionParameters) == 0xC);

        struct InspectionConfiguration
        {
            float offsetTime{};
            bool checkClips{ true };
            bool checkStateMachines{};
            bool updateBehavior{ true };
            bool recurseAllBlenderChildren{};
            bool checkModifiers{};
            bool initiallyInactive{};
            bool checkAllMSGChildren{};
            bool activateWhileRecursing{};
            bool restoring{};
            std::byte padding[3]{};
        };
        static_assert(sizeof(InspectionConfiguration) == 0x10);

        template <class T>
        const T& Member(const void* value, std::size_t offset)
        {
            return *reinterpret_cast<const T*>(static_cast<const std::byte*>(value) + offset);
        }

        std::string_view HavokString(std::uintptr_t stringAndFlag)
        {
            const auto* text = reinterpret_cast<const char*>(stringAndFlag & ~std::uintptr_t{ 1 });
            return text ? std::string_view{ text } : std::string_view{};
        }

        bool IsPropertySequence(const SequenceGenerator& generator)
        {
            return generator.node.type == 15 &&
                   HavokString(generator.node.name).starts_with("B21PropertySequence_") &&
                   generator.sequence && std::string_view(generator.sequence).starts_with("B21CP_");
        }

        struct Pending
        {
            void* holder;
            SequenceGenerator* generator;
        };
        struct Frame
        {
            std::vector<Pending> pending;
        };
        thread_local Frame* currentFrame{};

        struct Observer
        {
            ClipPredicate accepts;
            ClipObserver observe;
        };
        std::vector<Observer> observers;
        using UpdateGraph = void (*)(void*, Context*, float);
        using UpdateSequence = bool (*)(void*, SequenceGenerator*, float*);
        using UpdateSync = void (*)(Node*, Context*);
        UpdateGraph originalUpdateGraph{};
        UpdateSequence originalUpdateSequence{};
        UpdateSync originalUpdateSync{};

        void UpdatePairSync(Node* pair, Context* context)
        {
            const auto name = HavokString(pair->name);
            if (name.starts_with("B21PropertyPair_") && Member<std::int16_t>(pair, 0x98) == 0) {
                const auto* children = Member<void**>(pair, 0xA0);
                const auto count = Member<std::int32_t>(pair, 0xA8);
                void* root = context->rootBehavior ? context->rootBehavior : Member<void*>(context->character, 0x80);
                if (root && children && count > 1) {
                    using GetClone = Node* (*)(void*, Node*);
                    static REL::Relocation<GetClone> clone{ ids::GetAnimationNodeClone };
                    const auto* clock = clone(root, Member<Node*>(children[0], 0x30));
                    const auto* clockSync = clock ? Member<std::byte*>(clock, 0x78) : nullptr;
                    if (clock && clock->type == 4 && clockSync) {
                        for (std::int32_t index = 1; index < count; ++index) {
                            auto* node = clone(root, Member<Node*>(children[index], 0x30));
                            if (!node || node->type != 15 || !IsPropertySequence(*reinterpret_cast<SequenceGenerator*>(node)) ||
                                !MatchesPair(name, HavokString(clock->name), HavokString(node->name))) {
                                continue;
                            }
                            auto* sync = Member<std::byte*>(node, 0x78);
                            if (!sync) {
                                // The native generator virtual allocates its sync record when first needed.
                                const auto* vtable = Member<UpdateSync*>(node, 0);
                                vtable[25](node, context);
                                sync = Member<std::byte*>(node, 0x78);
                            }
                            // Zero-duration material children must not change their HKX master's sync traits.
                            sync[0x8D] = clockSync[0x8D];
                            sync[0x8F] = clockSync[0x8F];
                        }
                    }
                }
            }
            originalUpdateSync(pair, context);
        }

        class Inspection
        {
        public:
            virtual ~Inspection() = default;
            virtual void Generator(const Context& context, Node& node, RecursionParameters& parameters)
            {
                if (parameters.inactiveAndDepth) {
                    return;
                }
                const auto name = HavokString(node.name);
                if (node.type == 3 && name.starts_with("B21PropertyPair_")) {
                    pairs.push_back({ context.behavior, name, parameters.blendWeight });
                } else if (node.type == 15) {
                    auto& generator = reinterpret_cast<SequenceGenerator&>(node);
                    if (IsPropertySequence(generator)) {
                        sequences.push_back({ context.behavior, &generator });
                    }
                }
            }
            virtual bool Modifier(const Context&, void*, RecursionParameters&) { return true; }
            virtual bool Clip(const Context& context, float, Node& node, RecursionParameters& parameters)
            {
                if (parameters.inactiveAndDepth || !Member<void*>(&node, 0xD0)) {
                    return true;
                }
                const auto localTime = Member<float>(&node, 0x140);
                const auto cropStart = Member<float>(&node, 0xA4);
                samples.push_back({ HavokString(Member<std::uintptr_t>(&node, 0x90)), localTime,
                    parameters.blendWeight, parameters.motionWeight, cropStart });
                const auto name = HavokString(node.name);
                if (name.starts_with("B21PropertyClock_")) {
                    clocks.push_back({ context.behavior, name, localTime, cropStart });
                }
                return true;
            }
            virtual bool StateMachine(const Context&, void*, RecursionParameters&, void*) { return false; }
            virtual void ActivateChild(const Context&, void*, const RecursionParameters&, int, RecursionParameters&) {}

            void Apply(const Frame& frame)
            {
                for (const auto& sequence : sequences) {
                    auto& generator = *sequence.generator;
                    const auto pending = std::find_if(frame.pending.begin(), frame.pending.end(),
                        [&](const Pending& value) { return value.generator == &generator; });
                    if (pending == frame.pending.end()) {
                        continue;
                    }
                    auto* native = reinterpret_cast<RE::NiControllerSequence*>(generator.node.userData);
                    if (!native) {
                        continue;
                    }
                    for (const auto& pair : pairs) {
                        if (pair.behavior != sequence.behavior || !std::isfinite(pair.weight)) {
                            continue;
                        }
                        const auto clock = std::find_if(clocks.begin(), clocks.end(), [&](const Clock& value) {
                            return value.behavior == pair.behavior &&
                                   MatchesPair(pair.name, value.name, HavokString(generator.node.name));
                        });
                        if (clock == clocks.end()) {
                            continue;
                        }
                        const auto time = SequenceInputTime(native->beginKeyTime, native->frequency,
                            clock->localTime, clock->cropStart);
                        if (time) {
                            generator.time = *time;
                            generator.blendMode = 1;
                            generator.percent = std::clamp(pair.weight, 0.0F, 1.0F);
                            // Re-seed absolute time so clip loops and explicit backward seeks cannot accumulate drift.
                            native->lastTime = -std::numeric_limits<float>::max();
                            native->weightedLastTime = 0.0F;
                            float length{};
                            originalUpdateSequence(pending->holder, &generator, &length);
                        }
                        break;
                    }
                }
            }

            std::vector<ClipSample> samples;

        private:
            struct Pair { void* behavior; std::string_view name; float weight; };
            struct Clock { void* behavior; std::string_view name; float localTime; float cropStart; };
            struct Sequence { void* behavior; SequenceGenerator* generator; };
            std::vector<Pair> pairs;
            std::vector<Clock> clocks;
            std::vector<Sequence> sequences;
        };

        bool UpdateMaterialSequence(void* holder, SequenceGenerator* generator, float* length)
        {
            if (!currentFrame || !IsPropertySequence(*generator)) {
                return originalUpdateSequence(holder, generator, length);
            }
            const auto* sequence = reinterpret_cast<const RE::NiControllerSequence*>(generator->node.userData);
            if (!sequence || sequence->frequency <= 0.0F) {
                return false;
            }
            *length = (sequence->endKeyTime - sequence->beginKeyTime) / sequence->frequency;
            currentFrame->pending.push_back({ holder, generator });
            return true;
        }

        void PublishSourceDelta(const Context& context, float delta)
        {
            if (!context.character) return;
            const auto root = Member<std::uintptr_t>(context.character, 0x80);
            const auto ownerGraph = root ? Member<std::uintptr_t>(reinterpret_cast<const void*>(root), 0x30) : 0;
            if (!ownerGraph) return;
            using Slot = std::int32_t* (*)(std::uintptr_t, const RE::BSFixedString&);
            static REL::Relocation<Slot> getSlot{ ids::AnimationGraphVariableSlot };
            static const RE::BSFixedString channels("B21SourceChannels");
            static const RE::BSFixedString timeStep("B21SourceDeltaTime");
            const auto* enabled = getSlot(ownerGraph, channels);
            if (enabled && *enabled != 0) {
                if (auto* slot = getSlot(ownerGraph, timeStep)) {
                    *slot = std::bit_cast<std::int32_t>(delta);
                }
            }
        }

        void Update(void* graph, Context* context, float delta)
        {
            if (context->behavior) {
                originalUpdateGraph(graph, context, delta);
                return;
            }
            PublishSourceDelta(*context, delta);
            Frame frame;
            auto* previous = currentFrame;
            currentFrame = &frame;
            originalUpdateGraph(graph, context, delta);
            currentFrame = previous;

            std::vector<ClipObserver> interested;
            for (const auto& observer : observers) {
                if (observer.accepts(context->character)) {
                    interested.push_back(observer.observe);
                }
            }
            if (frame.pending.empty() && interested.empty()) {
                return;
            }
            Inspection inspection;
            const InspectionConfiguration configuration;
            using Inspect = bool (*)(const InspectionConfiguration*, Inspection*, Context*, void*);
            static REL::Relocation<Inspect> inspect{ ids::InspectAnimationGraph };
            inspect(&configuration, &inspection, context, graph);
            inspection.Apply(frame);
            for (const auto observe : interested) {
                observe(context->character, inspection.samples);
            }
        }
    }

    void RegisterClipObserver(ClipPredicate accepts, ClipObserver observe)
    {
        observers.push_back({ accepts, observe });
    }

    bool Install()
    {
        static bool installed{};
        if (installed) {
            return true;
        }
        // shortcut: the catalog only gates the hooks; sequences are found by their B21CP_/B21PropertyClock_
        // node names, and the NIF/graph blake3 receipts are not re-verified (they may live in a BA2).
        std::size_t families{};
        for (const auto& document : catalog::Load("PropertySequences")) {
            const auto& json = document.json;
            if (json.value("version", 0) != 1 || !json.contains("families") || !json.at("families").is_array()) {
                REX::ERROR("PropertySequences/{}: unsupported catalog; skipped", document.owner);
                continue;
            }
            families += json.at("families").size();
        }
        if (families == 0 && observers.empty()) {
            return true;
        }
        const fusionframework::hooks::Hook hooks[]{
            { ids::UpdateBehaviorGraph, reinterpret_cast<void*>(&Update), reinterpret_cast<void**>(&originalUpdateGraph) },
            { ids::UpdateMaterialSequence, reinterpret_cast<void*>(&UpdateMaterialSequence), reinterpret_cast<void**>(&originalUpdateSequence) },
            { ids::UpdateAnimationBlenderSync, reinterpret_cast<void*>(&UpdatePairSync), reinterpret_cast<void**>(&originalUpdateSync) }
        };
        if (!fusionframework::hooks::Install(hooks, "Property sequence clocks")) {
            return false;
        }
        installed = true;
        REX::INFO("Property sequence clocks active: {} catalog families, {} clip observers", families, observers.size());
        return true;
    }
}