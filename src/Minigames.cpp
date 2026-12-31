#include "pch.h"
#include "Minigames.h"
#include "Catalog.h"
#include "MinigameRules.h"
#include "UiText.h"
#include "../include/B21LegendsMinigamesAPI.h"
#include "fusionframework/PapyrusCompat.h"
#include "fusionui/Tasks.h"

#undef ERROR

#include <atomic>
#include <chrono>
#include <format>
#include <map>
#include <mutex>
#include <set>

// The natives run on the main thread (bound non-tasklet); the API is called from the UI's render thread, so every
// piece of state below is guarded by `lock` and inventory changes are queued to the game thread.
namespace b21lotw::minigames
{
    namespace
    {
        constexpr std::uint32_t kCollectionRecord = 'CRVN', kDeckRecord = 'CRVD', kWinningsRecord = 'CSNW', kLevelRecord = 'CSNL', kRecordVersion = 1;
        constexpr RE::TESFormID kCaps = 0x0000000F;  // Fallout4.esm Caps001
        constexpr auto kOpponentDelay = std::chrono::milliseconds(900);

        struct CardArt
        {
            std::uint8_t suit{}, rank{};
            std::string face, back, name;
        };

        struct Casino
        {
            std::string name;
            RE::TESBoundObject* currency{};
            blackjack::Rules rules;
            std::array<int, slots::kSymbols> reelStops{};
            std::int64_t maxWinnings{};
            std::string cardBack, cardFaces;
            std::array<std::string, slots::kSymbols> reelArt;
            RE::TESQuest* winningsQuest{};    // hands out the rewards; every reward stops it, the next level starts it again
            RE::TESGlobal* winningsLevel{};  // what converted conditions read (GetCasinoWinningStage)
        };

        std::unordered_map<RE::TESFormID, Casino> casinos;                       // by the CSNO's FormList
        std::unordered_map<RE::TESFormID, CardArt> cardArt;                      // by the card (MISC)
        std::unordered_map<RE::TESFormID, std::vector<RE::TESFormID>> npcDecks;  // by the CDCK's FormList

        enum class Phase { Message, Wager, Playing, Over };

        struct Session
        {
            int game = B21LOTW_MG_NONE;
            Phase phase = Phase::Message;
            std::string title, message, currencyName;
            RE::TESBoundObject* currency{};
            std::int64_t bankroll{};
            int bet{}, minBet{}, maxBet{};
            // casino
            RE::TESFormID casinoID{};
            std::int64_t maxWinnings{};
            blackjack::Table table;
            bool roundSettled = true;
            std::vector<roulette::Bet> bets;
            bool spun{};
            int pocket = -1, lastNet{};
            std::vector<int> reel;
            std::array<int, 3> line{slots::kBlank, slots::kBlank, slots::kBlank};
            std::array<std::size_t, 3> stops{};
            int multiplier{};
            // Caravan
            RE::ObjectRefHandle opponent;
            std::string opponentName, opponentBack;
            int difficulty{};
            caravan::Game cards;
            std::chrono::steady_clock::time_point opponentDue;
            std::string lastMove;
        };

        std::mutex lock;
        std::map<RE::TESFormID, std::uint32_t> collection;  // the player's Caravan cards
        std::set<RE::TESFormID> leftOut;                     // collected cards the deck builder keeps out of the deck
        std::map<RE::TESFormID, std::int64_t> winnings;      // net chips won per casino
        std::map<RE::TESFormID, std::int32_t> topLevel;      // the highest winnings level reached per casino
        Session session;
        std::atomic<std::uint64_t> sequence{1};
        Rng rng{std::random_device{}()};

        void Changed() { sequence.fetch_add(1); }

        std::uint32_t Count(RE::TESObjectREFR* owner, const RE::TESBoundObject* object)
        {
            auto* inventory = owner ? owner->inventoryList : nullptr;
            if (!inventory || !object) return 0;
            RE::BSAutoReadLock guard{ inventory->rwLock };
            std::uint32_t count = 0;
            for (auto& item : inventory->data)
                if (item.object == object) count += item.GetCount();
            return count;
        }

        void Give(RE::TESObjectREFR* owner, RE::TESBoundObject* object, std::int64_t count)
        {
            if (!owner || !object || count == 0) return;
            if (count > 0) {
                RE::BSTSmartPointer<RE::ExtraDataList> extra;
                owner->AddObjectToContainer(object, extra, static_cast<std::int32_t>(count), nullptr, RE::ITEM_REMOVE_REASON::kNone);
            } else {
                RE::TESObjectREFR::RemoveItemData removal{ object, static_cast<std::int32_t>(-count) };
                owner->RemoveItem(removal);
            }
        }

        // Caravan players keep the money they play for in their merchant chest, not in their pockets.
        RE::TESObjectREFR* MerchantChest(RE::TESObjectREFR* owner)
        {
            const auto* actor = owner ? owner->As<RE::Actor>() : nullptr;
            const auto* npc = actor ? actor->GetNPC() : nullptr;
            if (!npc) return nullptr;
            for (const auto& entry : npc->factions) {
                auto* chest = entry.faction ? entry.faction->vendorData.merchantContainer : nullptr;
                if (!chest) continue;
                // A chest nobody has opened yet has no contents; this fills it, leveled money included.
                if (!chest->inventoryList) chest->ResetInventory(true);
                return chest;
            }
            return nullptr;
        }

        // The player gains `net` (loses when negative); a Caravan opponent pays or takes the other side.
        void Pay(RE::TESBoundObject* currency, std::int64_t net, RE::ObjectRefHandle opponent = {})
        {
            if (net == 0 || !currency) return;
            fusionui::QueueGameTask([currency, net, opponent] {
                Give(RE::PlayerCharacter::GetSingleton(), currency, net);
                const auto other = opponent.get();
                if (!other) return;
                const auto fromChest = std::max<std::int64_t>(net - Count(other.get(), currency), 0);
                Give(other.get(), currency, fromChest - net);
                if (fromChest > 0) Give(MerchantChest(other.get()), currency, -fromChest);
            });
        }

        std::int64_t MaxWinnings(const Session& s) { return s.maxWinnings; }

        bool Banned(RE::TESFormID casino, std::int64_t max)
        {
            const auto found = winnings.find(casino);
            return WinningsLevel(found == winnings.end() ? 0 : found->second, max) >= 4;
        }

        void PublishWinnings()
        {
            for (const auto& [id, casino] : casinos) {
                if (!casino.winningsLevel) continue;
                const auto found = winnings.find(id);
                casino.winningsLevel->value = static_cast<float>(WinningsLevel(found == winnings.end() ? 0 : found->second, casino.maxWinnings));
            }
        }

        void StartQuest(RE::TESQuest* quest)
        {
            fusionui::QueueGameTask([quest] {
                const auto* game = RE::GameVM::GetSingleton();
                const auto vm = game ? game->GetVM() : nullptr;
                if (!vm) return;
                const RE::BSTThreadScrapFunction<bool(RE::BSScrapArray<RE::BSScript::Variable>&)> arguments{ [vm, quest](auto& out) {
                    RE::BSScrapArray<RE::BSScript::Variable> values{ 1u };
                    fusionframework::papyrus::PackForm(*vm, static_cast<std::uint32_t>(quest->GetFormType()), quest, values[0]);
                    out = std::move(values);
                    return true;
                } };
                vm->DispatchStaticCall("B21_LotW_Minigames", "StartWinningsQuest", arguments, RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>{});
            });
        }

        // A settled casino round: chips move, the casino counts the winnings, and the house closes the table at its limit.
        void Settle(int net)
        {
            session.lastNet = net;
            session.bankroll += net;
            winnings[session.casinoID] += net;
            PublishWinnings();
            Pay(session.currency, net);
            if (const auto casino = casinos.find(session.casinoID); casino != casinos.end() && casino->second.winningsQuest) {
                const int level = WinningsLevel(winnings[session.casinoID], casino->second.maxWinnings);
                if (auto& top = topLevel[session.casinoID]; level > top) {
                    top = level;
                    StartQuest(casino->second.winningsQuest);
                }
            }
            if (Banned(session.casinoID, MaxWinnings(session))) {
                session.phase = Phase::Over;
                session.message = i18n::Format("You have won {} chips. The house has decided you have won enough; you are no longer welcome at the tables of {}.",
                    winnings[session.casinoID], session.title);
            }
        }

        // ---- catalog ----

        template <class T>
        T* Form(const nlohmann::json& row, const char* key) { return catalog::Lookup<T>(row.at(key).get<std::string>()); }

        struct KnownCasino { std::string_view form, winningsQuest, editorID; };

        // The winnings quests and globals of New Vegas' casinos, for a catalog of an older conversion that names neither.
        constexpr std::array<KnownCasino, 6> kKnownCasinos{ { { "144C42", "1614E9", "AtomicWranglerCasinoData" }, { "144C41", "161E96", "VikkiVanceCasinoData" },
            { "144C40", "160301", "UltraLuxeCasinoData" }, { "144C3F", "145F88", "TheTopsCasinoData" }, { "140521", "1607FF", "GomorrahCasinoData" },
            { "50C4D6", "50C4D4", "SierraMadreCasinoData" } } };

        const KnownCasino* Known(const std::string& casino)
        {
            const auto found = std::ranges::find_if(kKnownCasinos, [&](const KnownCasino& known) { return casino.starts_with(known.form) && casino.ends_with(":FNV.esm"); });
            return found == kKnownCasinos.end() ? nullptr : &*found;
        }

        RE::TESQuest* WinningsQuest(const nlohmann::json& row)
        {
            if (const auto named = row.find("winningsQuest"); named != row.end()) return catalog::Lookup<RE::TESQuest>(named->get<std::string>());
            const auto casino = row.at("form").get<std::string>();
            const auto* known = Known(casino);
            return known ? catalog::Lookup<RE::TESQuest>(std::string(known->winningsQuest) + casino.substr(6)) : nullptr;
        }

        RE::TESGlobal* WinningsGlobal(const nlohmann::json& row)
        {
            if (const auto named = row.find("winningsGlobal"); named != row.end()) return catalog::Lookup<RE::TESGlobal>(named->get<std::string>());
            const auto* known = Known(row.at("form").get<std::string>());
            return known ? RE::TESForm::GetFormByEditorID<RE::TESGlobal>(std::format("B21_FNV_CasinoWinnings_{}", known->editorID)) : nullptr;
        }

        void LoadCatalogs()
        {
            for (const auto& document : catalog::Load("Minigames")) {
                try {
                    if (document.json.at("version") != 1) throw std::runtime_error("unsupported minigames catalog");
                    for (const auto& row : document.json.value("cards", nlohmann::json::array())) {
                        auto* card = Form<RE::TESForm>(row, "form");
                        if (!card) continue;
                        cardArt[card->GetFormID()] = { row.at("suit").get<std::uint8_t>(), row.at("rank").get<std::uint8_t>(),
                            row.value("face", ""), row.value("back", ""), std::string(RE::TESFullName::GetFullName(*card)) };
                    }
                    for (const auto& row : document.json.value("decks", nlohmann::json::array())) {
                        auto* deck = Form<RE::TESForm>(row, "form");
                        if (!deck) continue;
                        auto& cards = npcDecks[deck->GetFormID()];
                        for (const auto& key : row.at("cards"))
                            if (auto* card = catalog::Lookup<RE::TESForm>(key.get<std::string>())) cards.push_back(card->GetFormID());
                    }
                    for (const auto& row : document.json.value("casinos", nlohmann::json::array())) {
                        auto* carrier = Form<RE::TESForm>(row, "form");
                        if (!carrier) continue;
                        Casino casino{ .name = row.value("name", ""),
                            .currency = catalog::Lookup<RE::TESBoundObject>(row.value("currency", "")),
                            .rules = { .decks = row.value("decks", 1), .shufflePercent = row.value("shufflePercent", 0.2F),
                                .payout = row.value("blackjackPayout", 1.5F), .dealerStandsSoft17 = row.value("dealerStandsSoft17", false) },
                            .maxWinnings = row.value("maxWinnings", std::int64_t{ 0 }),
                            .cardBack = row.value("cardBack", ""), .cardFaces = row.value("cardFaces", ""),
                            .winningsQuest = WinningsQuest(row),
                            .winningsLevel = WinningsGlobal(row) };
                        const auto stops = row.value("reelStops", nlohmann::json::array());
                        const auto art = row.value("reelSymbols", nlohmann::json::array());
                        for (std::size_t i = 0; i < slots::kSymbols; ++i) {
                            casino.reelStops[i] = i < stops.size() ? stops[i].get<int>() : 1;
                            if (i < art.size()) casino.reelArt[i] = art[i].get<std::string>();
                        }
                        casinos[carrier->GetFormID()] = std::move(casino);
                    }
                } catch (const std::exception& error) {
                    REX::ERROR("Minigames/{}: {}; catalog skipped", document.owner, error.what());
                }
            }
            REX::INFO("minigames: {} casinos, {} cards, {} NPC decks", casinos.size(), cardArt.size(), npcDecks.size());
        }

        // ---- snapshot ----

        constexpr std::array<char, 5> kSuitLetters{ '?', 'h', 's', 'd', 'c' };

        nlohmann::json CasinoCard(const Casino* casino, const Card& card)
        {
            const int index = card.rank >= kJack ? card.rank - 1 : card.rank;  // J Q K = 11 12 13 in the art
            return { { "s", card.suit }, { "r", card.rank },
                { "face", casino ? std::format("{}{}{:02}.dds", casino->cardFaces, kSuitLetters[std::min<std::size_t>(card.suit, 4)], index) : "" },
                { "back", casino ? casino->cardBack : "" } };
        }

        nlohmann::json CaravanCard(const Card& card)
        {
            const auto found = cardArt.find(card.id);
            return { { "s", card.suit }, { "r", card.rank }, { "id", card.id },
                { "face", found != cardArt.end() ? found->second.face : "" }, { "back", found != cardArt.end() ? found->second.back : "" },
                { "name", found != cardArt.end() ? found->second.name : "" } };
        }

        const Casino* SessionCasino()
        {
            const auto found = casinos.find(session.casinoID);
            return found == casinos.end() ? nullptr : &found->second;
        }

        constexpr const char* PhaseName(Phase phase)
        {
            switch (phase) {
            case Phase::Message: return "message";
            case Phase::Wager: return "wager";
            case Phase::Playing: return "playing";
            case Phase::Over: return "over";
            }
            return "";
        }

        std::vector<std::pair<RE::TESFormID, std::uint32_t>> CollectionRows()
        {
            std::vector<std::pair<RE::TESFormID, std::uint32_t>> rows;
            for (const auto& [id, count] : collection)
                if (count > 0 && cardArt.contains(id)) rows.emplace_back(id, count);
            return rows;
        }

        std::vector<Card> PlayerDeck()
        {
            std::vector<Card> deck;
            for (const auto& [id, count] : CollectionRows()) {
                if (leftOut.contains(id)) continue;
                const auto& art = cardArt[id];
                for (std::uint32_t i = 0; i < count; ++i) deck.push_back({ art.suit, art.rank, id });
            }
            return deck;
        }

        // `opponent` is null for the player's own move. Whole sentences: the verb and the possessive follow the mover.
        std::string Describe(const caravan::Game& before, const caravan::Move& move, const std::string* opponent)
        {
            using caravan::Kind;
            if (move.kind == Kind::Disband) return opponent ? i18n::Format("{} disbanded a caravan.", *opponent) : i18n::Text("You disbanded a caravan.");
            const auto& card = before.sides[before.turn].hand[move.hand];
            static constexpr std::array<const char*, 16> kRanks{ "", "Ace", "2", "3", "4", "5", "6", "7", "8", "9", "10", "", "Jack", "Queen", "King", "Joker" };
            const std::string name = i18n::Text(kRanks[std::min<std::size_t>(card.rank, 15)]);
            if (move.kind == Kind::Discard) return opponent ? i18n::Format("{} discarded a card.", *opponent) : i18n::Text("You discarded a card.");
            const bool own = move.owner == before.turn;
            if (!opponent) return own ? i18n::Format("You played the {} on your caravan.", name) : i18n::Format("You played the {} on their caravan.", name);
            return own ? i18n::Format("{} played the {} on their caravan.", *opponent, name) : i18n::Format("{} played the {} on your caravan.", *opponent, name);
        }

        void FinishCaravan()
        {
            auto& cards = session.cards;
            if (cards.winner < 0 || session.phase == Phase::Over) return;
            session.phase = Phase::Over;
            const bool won = cards.winner == 0;
            if (session.bet > 0) Pay(session.currency, won ? session.bet : -session.bet, session.opponent);
            session.message = won ? (session.bet > 0 ? i18n::Format("You won {} caps!", session.bet) : i18n::Text("You won!"))
                                  : (session.bet > 0 ? i18n::Format("You lost {} caps.", session.bet) : i18n::Text("You lost."));
        }

        void OpponentMove()
        {
            auto& cards = session.cards;
            if (session.game != B21LOTW_MG_CARAVAN || session.phase != Phase::Playing || cards.winner >= 0 || cards.turn != 1 ||
                std::chrono::steady_clock::now() < session.opponentDue) return;
            const auto move = caravan::ChooseMove(cards, session.difficulty, rng);
            if (!move) {
                cards.winner = 0;
            } else {
                session.lastMove = Describe(cards, *move, &session.opponentName);
                cards.Apply(*move);
            }
            FinishCaravan();
            Changed();
        }

        nlohmann::json Snapshot()
        {
            OpponentMove();
            auto& s = session;
            nlohmann::json out{ { "game", s.game }, { "phase", PhaseName(s.phase) }, { "title", s.title }, { "message", s.message },
                { "currency", s.currencyName }, { "bankroll", s.bankroll }, { "bet", s.bet }, { "minBet", s.minBet }, { "maxBet", s.maxBet } };
            const auto* casino = SessionCasino();
            if (s.game == B21LOTW_MG_CARAVAN) {
                const auto& g = s.cards;
                out["opponent"] = s.opponentName;
                out["opponentBack"] = s.opponentBack;
                out["difficulty"] = s.difficulty;
                out["turn"] = g.turn;
                out["winner"] = g.winner;
                out["opening"] = { g.Opening(0), g.Opening(1) };
                out["lastMove"] = s.lastMove;
                out["decks"] = { g.sides[0].deck.size(), g.sides[1].deck.size() };
                out["opponentHand"] = g.sides[1].hand.size();
                auto& hand = out["hand"] = nlohmann::json::array();
                for (const auto& card : g.sides[0].hand) hand.push_back(CaravanCard(card));
                auto& caravans = out["caravans"] = nlohmann::json::array();
                auto& values = out["values"] = nlohmann::json::array();
                for (int side = 0; side < 2; ++side)
                    for (const auto& caravan : g.sides[side].caravans) {
                        auto& column = caravans.emplace_back(nlohmann::json::array());
                        for (const auto& placed : caravan) {
                            auto faces = nlohmann::json::array();
                            for (const auto& face : placed.faces) faces.push_back(CaravanCard(face));
                            column.push_back({ { "card", CaravanCard(placed.card) }, { "faces", faces } });
                        }
                        values.push_back(caravan::Value(caravan));
                    }
                out["pairs"] = { g.Pair(0), g.Pair(1), g.Pair(2) };
                if (s.phase == Phase::Wager) {
                    auto& rows = out["collection"] = nlohmann::json::array();
                    for (const auto& [id, count] : CollectionRows()) {
                        const auto& art = cardArt[id];
                        rows.push_back({ { "card", CaravanCard({ art.suit, art.rank, id }) }, { "count", count }, { "in", !leftOut.contains(id) } });
                    }
                    out["deckSize"] = PlayerDeck().size();
                    out["minDeck"] = caravan::kMinDeck;
                }
            } else if (s.game == B21LOTW_MG_BLACKJACK) {
                const auto& t = s.table;
                const bool hidden = t.phase == blackjack::Phase::Playing;
                auto& dealer = out["dealer"] = nlohmann::json::array();
                for (std::size_t i = 0; i < t.dealer.size(); ++i) {
                    auto card = CasinoCard(casino, t.dealer[i]);
                    if (hidden && i == 1) card["hidden"] = true;
                    dealer.push_back(card);
                }
                out["dealerTotal"] = hidden || t.dealer.empty() ? blackjack::CardValue(t.dealer.empty() ? Card{} : t.dealer[0]) : blackjack::Total(t.dealer);
                auto& hands = out["hands"] = nlohmann::json::array();
                for (const auto& hand : t.hands) {
                    auto cards = nlohmann::json::array();
                    for (const auto& card : hand.cards) cards.push_back(CasinoCard(casino, card));
                    hands.push_back({ { "cards", cards }, { "total", blackjack::Total(hand.cards) }, { "bet", hand.bet }, { "result", hand.result } });
                }
                out["active"] = t.active;
                out["round"] = t.phase == blackjack::Phase::Playing ? "playing" : (t.phase == blackjack::Phase::Settled ? "settled" : "betting");
                out["canDouble"] = t.CanDouble(static_cast<int>(s.bankroll));
                out["canSplit"] = t.CanSplit(static_cast<int>(s.bankroll));
                out["net"] = s.lastNet;
                out["cardBack"] = casino ? casino->cardBack : "";
            } else if (s.game == B21LOTW_MG_ROULETTE) {
                auto& bets = out["bets"] = nlohmann::json::array();
                for (const auto& bet : s.bets) bets.push_back({ { "kind", static_cast<int>(bet.kind) }, { "number", bet.number }, { "amount", bet.amount } });
                out["pocket"] = s.pocket;
                out["spun"] = s.spun;
                out["net"] = s.lastNet;
            } else if (s.game == B21LOTW_MG_SLOTS) {
                out["symbols"] = casino ? nlohmann::json(casino->reelArt) : nlohmann::json::array();
                out["reel"] = s.reel;
                out["line"] = s.line;
                out["stops"] = s.stops;
                out["multiplier"] = s.multiplier;
                out["net"] = s.lastNet;
            }
            if (s.casinoID && s.game != B21LOTW_MG_CARAVAN) {
                const auto found = winnings.find(s.casinoID);
                out["winnings"] = found == winnings.end() ? 0 : found->second;
                out["maxWinnings"] = s.maxWinnings;
            }
            return out;
        }

        // ---- actions ----

        bool CasinoBet(int amount)
        {
            if (session.phase != Phase::Playing) return false;
            if (session.game == B21LOTW_MG_BLACKJACK && session.table.phase == blackjack::Phase::Playing) return false;
            session.bet = std::clamp(amount, session.minBet, std::max(session.minBet, session.maxBet));
            return true;
        }

        bool BlackjackAction(int action)
        {
            auto& t = session.table;
            if (session.phase != Phase::Playing) return false;
            const int bankroll = static_cast<int>(std::min<std::int64_t>(session.bankroll, INT32_MAX));
            bool done = false;
            switch (action) {
            case B21LOTW_MG_ACT_DEAL:
                done = session.bet >= session.minBet && t.Deal(session.bet, bankroll, rng);
                if (done) session.roundSettled = false;
                break;
            case B21LOTW_MG_ACT_HIT: done = t.phase == blackjack::Phase::Playing; t.Hit(rng); break;
            case B21LOTW_MG_ACT_STAND: done = t.phase == blackjack::Phase::Playing; t.Stand(rng); break;
            case B21LOTW_MG_ACT_DOUBLE: done = t.Double(bankroll, rng); break;
            case B21LOTW_MG_ACT_SPLIT: done = t.Split(bankroll, rng); break;
            default: break;
            }
            if (t.phase == blackjack::Phase::Settled && !session.roundSettled) {
                session.roundSettled = true;
                Settle(t.net);
            }
            return done;
        }

        bool RouletteAction(int action, int kind, int number)
        {
            auto& s = session;
            if (s.phase != Phase::Playing) return false;
            if (action == B21LOTW_MG_ACT_CLEAR) {
                s.bets.clear();
                s.spun = false;
                return true;
            }
            if (action == B21LOTW_MG_ACT_PLACE) {
                if (s.spun) {
                    s.bets.clear();
                    s.spun = false;
                }
                if (kind < 0 || kind > static_cast<int>(roulette::Kind::Column)) return false;
                const auto betKind = static_cast<roulette::Kind>(kind);
                const bool numberOk = betKind == roulette::Kind::Straight ? number >= 0 && number <= roulette::kDoubleZero
                                    : (betKind == roulette::Kind::Dozen || betKind == roulette::Kind::Column) ? number >= 1 && number <= 3 : true;
                std::int64_t placed = 0;
                for (const auto& bet : s.bets) placed += bet.amount;
                if (!numberOk || s.bet <= 0 || placed + s.bet > s.bankroll) return false;
                if (betKind != roulette::Kind::Straight && betKind != roulette::Kind::Dozen && betKind != roulette::Kind::Column) number = 0;
                for (auto& bet : s.bets)
                    if (bet.kind == betKind && bet.number == number) {
                        if (bet.amount + s.bet > s.maxBet) return false;
                        bet.amount += s.bet;
                        return true;
                    }
                s.bets.push_back({ betKind, number, s.bet });
                return true;
            }
            if (action == B21LOTW_MG_ACT_SPIN && !s.bets.empty() && !s.spun) {
                s.pocket = roulette::Spin(rng);
                s.spun = true;
                Settle(roulette::Net(s.bets, s.pocket));
                return true;
            }
            return false;
        }

        bool SlotsSpin()
        {
            auto& s = session;
            if (s.phase != Phase::Playing || s.bet <= 0 || s.bet > s.bankroll) return false;
            s.line = slots::Spin(s.reel, rng, &s.stops);
            s.multiplier = slots::Multiplier(s.line);
            Settle(s.bet * s.multiplier - s.bet);
            return true;
        }

        bool CaravanAction(int action, int a, int b, int c, int d)
        {
            auto& s = session;
            if (action == B21LOTW_MG_ACT_BET && s.phase == Phase::Wager) {
                s.bet = std::clamp(a, 0, s.maxBet);
                return true;
            }
            if (action == B21LOTW_MG_ACT_DECK && s.phase == Phase::Wager) {
                const auto rows = CollectionRows();
                if (a < 0 || a >= static_cast<int>(rows.size())) return false;
                if (b) leftOut.erase(rows[a].first);
                else leftOut.insert(rows[a].first);
                return true;
            }
            if (action == B21LOTW_MG_ACT_DEAL && s.phase == Phase::Wager) {
                auto deck = PlayerDeck();
                if (deck.size() < static_cast<std::size_t>(caravan::kMinDeck)) return false;
                std::vector<Card> theirs;
                if (const auto found = npcDecks.find(s.casinoID); found != npcDecks.end())
                    for (const auto id : found->second)
                        if (const auto art = cardArt.find(id); art != cardArt.end()) theirs.push_back({ art->second.suit, art->second.rank, id });
                s.cards.Start(std::move(deck), std::move(theirs), rng);
                s.phase = Phase::Playing;
                s.lastMove.clear();
                FinishCaravan();
                return true;
            }
            if (action != B21LOTW_MG_ACT_MOVE || s.phase != Phase::Playing || s.cards.turn != 0) return false;
            const caravan::Move move{ static_cast<caravan::Kind>(std::clamp(a, 0, 2)), b, c / 3, c % 3, d };
            if (c < 0 || c > 5) return false;
            const auto before = s.cards;
            if (!s.cards.Apply(move)) return false;
            s.lastMove = Describe(before, move, nullptr);
            s.opponentDue = std::chrono::steady_clock::now() + kOpponentDelay;
            FinishCaravan();
            return true;
        }

        // The table a native opened, replacing any other.
        void Open(Session next)
        {
            const std::scoped_lock guard(lock);
            session = std::move(next);
            Changed();
        }

        std::string Name(const RE::TESForm* form)
        {
            return form ? std::string(RE::TESFullName::GetFullName(*form)) : std::string{};
        }

        void OpenCasino(int game, RE::BGSListForm* carrier, int minBet, int maxBet, int maxWinnings)
        {
            const std::scoped_lock guard(lock);
            const auto found = carrier ? casinos.find(carrier->GetFormID()) : casinos.end();
            if (found == casinos.end()) {
                REX::ERROR("minigames: casino {:08X} is not in a Minigames catalog", carrier ? carrier->GetFormID() : 0);
                return;
            }
            const auto& casino = found->second;
            Session next{ .game = game, .phase = Phase::Playing, .title = casino.name, .currencyName = Name(casino.currency), .currency = casino.currency };
            next.bankroll = Count(RE::PlayerCharacter::GetSingleton(), casino.currency);
            next.minBet = std::max(minBet, 1);
            next.maxBet = std::max(maxBet, next.minBet);
            next.bet = next.minBet;
            next.casinoID = found->first;
            next.maxWinnings = maxWinnings > 0 ? maxWinnings : casino.maxWinnings;
            next.table.rules = casino.rules;
            next.reel = slots::Reel(casino.reelStops);
            if (Banned(next.casinoID, next.maxWinnings)) {
                next.phase = Phase::Message;
                next.message = i18n::Format("You have been banned from gambling at {}.", casino.name);
            } else if (next.bankroll < next.minBet) {
                next.phase = Phase::Message;
                next.message = i18n::Format("You need at least {} {} to play. Chips are bought from the cashier.", next.minBet, next.currencyName);
            }
            session = std::move(next);
            Changed();
        }

        // ---- natives ----

        void ShowCaravanMenu(std::monostate, RE::TESObjectREFR* opponent, RE::BGSListForm* deck, std::int32_t difficulty, float maxBetPercent)
        {
            if (!deck) return;
            auto* caps = RE::TESForm::GetFormByID<RE::TESBoundObject>(kCaps);
            auto* player = RE::PlayerCharacter::GetSingleton();
            // FNV never keeps cards in the inventory: a card a converted script left there joins the collection.
            std::vector<std::pair<RE::TESBoundObject*, std::uint32_t>> loose;
            if (auto* inventory = player ? player->inventoryList : nullptr) {
                const std::scoped_lock guard(lock);
                RE::BSAutoReadLock read{ inventory->rwLock };
                for (auto& item : inventory->data)
                    if (item.object && cardArt.contains(item.object->GetFormID()) && item.GetCount() > 0) loose.emplace_back(item.object, item.GetCount());
            }
            for (const auto& [card, count] : loose) {
                Give(player, card, -static_cast<std::int64_t>(count));
                const std::scoped_lock guard(lock);
                collection[card->GetFormID()] += count;
            }
            Session next{ .game = B21LOTW_MG_CARAVAN, .phase = Phase::Wager, .title = i18n::Text("Caravan"), .currencyName = Name(caps), .currency = caps };
            next.bankroll = Count(player, caps);
            next.opponentName = opponent ? Name(opponent->GetObjectReference()) : i18n::Text("Opponent");
            if (next.opponentName.empty()) next.opponentName = i18n::Text("Opponent");
            if (opponent) next.opponent = opponent->GetHandle();
            next.difficulty = std::clamp(difficulty, 0, 3);
            const auto theirCaps = Count(opponent, caps) + Count(MerchantChest(opponent), caps);
            next.maxBet = static_cast<int>(std::min<std::int64_t>(next.bankroll, static_cast<std::int64_t>(std::max(maxBetPercent, 0.0F) * static_cast<float>(theirCaps))));
            next.casinoID = deck->GetFormID();  // Caravan keeps the NPC deck here; it counts no winnings
            {
                const std::scoped_lock guard(lock);
                const auto found = npcDecks.find(next.casinoID);
                if (found == npcDecks.end() || found->second.empty()) {
                    REX::ERROR("minigames: Caravan deck {:08X} is not in a Minigames catalog", next.casinoID);
                    return;
                }
                next.opponentBack = cardArt.contains(found->second.front()) ? cardArt[found->second.front()].back : "";
            }
            Open(std::move(next));
        }

        void AddCardToPlayer(std::monostate, RE::TESForm* card)
        {
            if (!card) return;
            const std::scoped_lock guard(lock);
            ++collection[card->GetFormID()];
        }

        void ShowBlackjackMenu(std::monostate, RE::BGSListForm* casino, std::int32_t minBet, std::int32_t maxBet, std::int32_t maxWinnings)
        {
            OpenCasino(B21LOTW_MG_BLACKJACK, casino, minBet, maxBet, maxWinnings);
        }

        void ShowRouletteMenu(std::monostate, RE::BGSListForm* casino, std::int32_t minBet, std::int32_t maxBet, std::int32_t maxWinnings)
        {
            OpenCasino(B21LOTW_MG_ROULETTE, casino, minBet, maxBet, maxWinnings);
        }

        void ShowSlotMachineMenu(std::monostate, RE::BGSListForm* casino, std::int32_t minBet, std::int32_t maxBet, std::int32_t maxWinnings)
        {
            OpenCasino(B21LOTW_MG_SLOTS, casino, minBet, maxBet, maxWinnings);
        }

        std::int32_t GetCasinoWinningsLevel(std::monostate, RE::BGSListForm* casino)
        {
            if (!casino) return 0;
            const std::scoped_lock guard(lock);
            const auto found = casinos.find(casino->GetFormID());
            const auto won = winnings.find(casino->GetFormID());
            return found == casinos.end() ? 0 : WinningsLevel(won == winnings.end() ? 0 : won->second, found->second.maxWinnings);
        }

        std::int32_t GetCaravanCardCount(std::monostate)
        {
            const std::scoped_lock guard(lock);
            std::int64_t total = 0;
            for (const auto& [id, count] : collection) total += count;
            return static_cast<std::int32_t>(total);
        }

        // ---- API ----

        std::uint64_t ApiSequence() { return sequence.load(); }

        std::int32_t ApiGame()
        {
            const std::scoped_lock guard(lock);
            return session.game;
        }

        std::uint32_t ApiSnapshot(char* buffer, std::uint32_t size)
        {
            std::string text;
            {
                const std::scoped_lock guard(lock);
                if (session.game == B21LOTW_MG_NONE) text = "{}";
                else text = Snapshot().dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
            }
            const auto needed = static_cast<std::uint32_t>(text.size() + 1);
            if (buffer && size >= needed) std::memcpy(buffer, text.c_str(), needed);
            return needed;
        }

        std::int32_t ApiAct(std::int32_t action, std::int32_t a, std::int32_t b, std::int32_t c, std::int32_t d)
        {
            const std::scoped_lock guard(lock);
            bool done = false;
            switch (session.game) {
            case B21LOTW_MG_CARAVAN: done = CaravanAction(action, a, b, c, d); break;
            case B21LOTW_MG_BLACKJACK: done = action == B21LOTW_MG_ACT_BET ? CasinoBet(a) : BlackjackAction(action); break;
            case B21LOTW_MG_ROULETTE: done = action == B21LOTW_MG_ACT_BET ? CasinoBet(a) : RouletteAction(action, a, b); break;
            case B21LOTW_MG_SLOTS: done = action == B21LOTW_MG_ACT_BET ? CasinoBet(a) : (action == B21LOTW_MG_ACT_SPIN && SlotsSpin()); break;
            default: break;
            }
            if (done) Changed();
            return done ? 1 : 0;
        }

        void ApiClose()
        {
            const std::scoped_lock guard(lock);
            if (session.game == B21LOTW_MG_CARAVAN && session.phase == Phase::Playing) {
                session.cards.winner = 1;  // walking away forfeits the wager
                FinishCaravan();
            }
            if (session.game == B21LOTW_MG_BLACKJACK && session.table.phase == blackjack::Phase::Playing && !session.roundSettled) {
                session.roundSettled = true;
                Settle(-session.table.Committed());
            }
            session = {};
            Changed();
        }

        constexpr B21LOTW_MinigamesApi kApi{ sizeof(B21LOTW_MinigamesApi), B21LOTW_MINIGAMES_API_VERSION, ApiSequence, ApiGame, ApiSnapshot, ApiAct, ApiClose };

        template <class Map>
        void WriteMap(const F4SE::SerializationInterface* serialization, std::uint32_t type, const Map& map)
        {
            if (map.empty()) return;
            if (!serialization->OpenRecord(type, kRecordVersion)) return;
            for (const auto& [id, value] : map) {
                serialization->WriteRecordData(&id, sizeof(id));
                serialization->WriteRecordData(&value, sizeof(value));
            }
        }
    }

    bool Install()
    {
        const std::scoped_lock guard(lock);
        LoadCatalogs();
        return true;
    }

    bool Register(RE::BSScript::IVirtualMachine* vm)
    {
        constexpr auto script = "B21_LotW_Minigames";
        vm->BindNativeMethod(script, "ShowCaravanMenu", ShowCaravanMenu, false, false);
        vm->BindNativeMethod(script, "AddCardToPlayer", AddCardToPlayer, false, false);
        vm->BindNativeMethod(script, "GetCaravanCardCount", GetCaravanCardCount, false, false);
        vm->BindNativeMethod(script, "ShowBlackjackMenu", ShowBlackjackMenu, false, false);
        vm->BindNativeMethod(script, "ShowRouletteMenu", ShowRouletteMenu, false, false);
        vm->BindNativeMethod(script, "ShowSlotMachineMenu", ShowSlotMachineMenu, false, false);
        vm->BindNativeMethod(script, "GetCasinoWinningsLevel", GetCasinoWinningsLevel, false, false);
        return true;
    }

    void Revert()
    {
        const std::scoped_lock guard(lock);
        collection.clear();
        leftOut.clear();
        winnings.clear();
        topLevel.clear();
        PublishWinnings();
        session = {};
        Changed();
    }

    void Save(const F4SE::SerializationInterface* serialization)
    {
        const std::scoped_lock guard(lock);
        WriteMap(serialization, kCollectionRecord, collection);
        WriteMap(serialization, kWinningsRecord, winnings);
        WriteMap(serialization, kLevelRecord, topLevel);
        if (!leftOut.empty()) {
            const std::vector<RE::TESFormID> ids(leftOut.begin(), leftOut.end());
            serialization->WriteRecord(kDeckRecord, kRecordVersion, ids.data(), static_cast<std::uint32_t>(ids.size() * sizeof(RE::TESFormID)));
        }
    }

    bool Load(const F4SE::SerializationInterface* serialization, std::uint32_t type, std::uint32_t version, std::uint32_t length)
    {
        if (type != kCollectionRecord && type != kWinningsRecord && type != kLevelRecord && type != kDeckRecord) return false;
        const std::scoped_lock guard(lock);
        if (version != kRecordVersion) {
            REX::ERROR("minigames: co-save record {:08X} v{} unreadable", type, version);
            return true;
        }
        const auto read = [&](auto& map) {
            using Value = typename std::remove_reference_t<decltype(map)>::mapped_type;
            constexpr auto row = sizeof(RE::TESFormID) + sizeof(Value);
            for (std::uint32_t at = 0; at + row <= length; at += row) {
                RE::TESFormID id{};
                Value value{};
                if (serialization->ReadRecordData(&id, sizeof(id)) != sizeof(id) || serialization->ReadRecordData(&value, sizeof(value)) != sizeof(value)) return;
                if (const auto resolved = serialization->ResolveFormID(id)) map[*resolved] = value;
            }
        };
        if (type == kCollectionRecord) read(collection);
        else if (type == kLevelRecord) read(topLevel);
        else if (type == kWinningsRecord) {
            read(winnings);
            PublishWinnings();
        }
        else {
            if (length % sizeof(RE::TESFormID) != 0) {
                REX::ERROR("minigames: deck record length {} is not whole FormIDs", length);
                return true;
            }
            std::vector<RE::TESFormID> ids(length / sizeof(RE::TESFormID));
            if (serialization->ReadRecordData(ids.data(), length) != length) return true;
            for (const auto id : ids)
                if (const auto resolved = serialization->ResolveFormID(id)) leftOut.insert(*resolved);
        }
        return true;
    }
}

extern "C" __declspec(dllexport) const B21LOTW_MinigamesApi* B21LOTW_GetMinigamesApi()
{
    return &b21lotw::minigames::kApi;
}
