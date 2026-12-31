#pragma once
// FNV's casino games and Caravan, engine-free. Sources: the CSNO DATA layout (decks % before
// shuffle, blackjack payout ratio, 7 reel stops, decks, max winnings, currency, winnings quest, flags); GECK
// ShowCaravanMenu Deck Difficulty(0-3) MaxBetPercent; the Fallout wiki's FNV rules: comps at 1/4, 1/2 and 3/4 of the
// max winnings and the ban at the max (Gomorrah 2,250 / 4,500 / 6,750 / 9,000), the slot pay table, American roulette.
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace b21lotw::minigames
{
    // CCRD INTV values: suit 1 Hearts, 2 Spades, 3 Diamonds, 4 Clubs, 5 Joker; rank 1 Ace .. 10, 12 Jack, 13 Queen,
    // 14 King, 15 Joker.
    enum Suit : std::uint8_t { kHearts = 1, kSpades, kDiamonds, kClubs, kJokerSuit };
    enum Rank : std::uint8_t { kAce = 1, kTen = 10, kJack = 12, kQueen, kKing, kJoker };

    struct Card
    {
        std::uint8_t suit{}, rank{};
        std::uint32_t id{};  // the converted card's FormID (Caravan) or 0 (a casino shoe)
        bool operator==(const Card&) const = default;
    };

    using Rng = std::mt19937;

    inline bool IsNumber(const Card& card) { return card.rank >= kAce && card.rank <= kTen; }

    template <class T>
    void Shuffle(std::vector<T>& cards, Rng& rng) { std::ranges::shuffle(cards, rng); }

    // ---- casino winnings ----

    // GetCasinoWinningsLevel: 0 below a quarter of the max, 1..3 per quarter, 4 (banned) at the max.
    inline int WinningsLevel(std::int64_t winnings, std::int64_t max)
    {
        if (max <= 0 || winnings <= 0) return 0;
        if (winnings >= max) return 4;
        return static_cast<int>(std::clamp<std::int64_t>(winnings * 4 / max, 0, 3));
    }

    // ---- blackjack ----

    namespace blackjack
    {
        struct Rules
        {
            int decks = 1;
            float shufflePercent = 0.2F;  // reshuffle once less than this share of the shoe is left
            float payout = 1.5F;          // a natural pays bet x payout
            bool dealerStandsSoft17 = false;
        };

        inline int CardValue(const Card& card) { return card.rank >= kJack ? 10 : card.rank; }

        // Best total, aces counted 11 where that does not bust; `soft` when an ace still counts 11.
        inline int Total(const std::vector<Card>& cards, bool* soft = nullptr)
        {
            int total = 0, aces = 0;
            for (const auto& card : cards) {
                total += CardValue(card);
                aces += card.rank == kAce;
            }
            const bool high = aces > 0 && total + 10 <= 21;
            if (soft) *soft = high;
            return high ? total + 10 : total;
        }

        inline bool Natural(const std::vector<Card>& cards) { return cards.size() == 2 && Total(cards) == 21; }

        struct Hand
        {
            std::vector<Card> cards;
            int bet{};
            bool done{}, doubled{}, fromSplit{};
            int result{};  // net chips once settled
        };

        enum class Phase { Betting, Playing, Settled };

        struct Table
        {
            Rules rules;
            std::vector<Card> shoe;
            std::size_t next{};
            std::vector<Hand> hands;
            std::size_t active{};
            std::vector<Card> dealer;
            Phase phase = Phase::Betting;
            int net{};  // the settled round's net for the player

            void Reshuffle(Rng& rng)
            {
                shoe.clear();
                for (int deck = 0; deck < std::max(rules.decks, 1); ++deck)
                    for (std::uint8_t suit = kHearts; suit <= kClubs; ++suit)
                        for (const int rank : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14}) shoe.push_back({suit, static_cast<std::uint8_t>(rank)});
                Shuffle(shoe, rng);
                next = 0;
            }

            Card Draw(Rng& rng)
            {
                if (next >= shoe.size()) Reshuffle(rng);
                return shoe[next++];
            }

            int Committed() const
            {
                int sum = 0;
                for (const auto& hand : hands) sum += hand.bet;
                return sum;
            }

            // A new round: false for a bet the bankroll cannot cover.
            bool Deal(int bet, int bankroll, Rng& rng)
            {
                if (bet <= 0 || bet > bankroll || phase == Phase::Playing) return false;
                if (shoe.empty() || static_cast<float>(shoe.size() - next) < rules.shufflePercent * static_cast<float>(shoe.size())) Reshuffle(rng);
                hands = {Hand{.bet = bet}};
                dealer.clear();
                active = 0;
                net = 0;
                hands[0].cards = {Draw(rng)};
                dealer.push_back(Draw(rng));
                hands[0].cards.push_back(Draw(rng));
                dealer.push_back(Draw(rng));
                phase = Phase::Playing;
                if (Natural(hands[0].cards) || Natural(dealer)) {
                    hands[0].done = true;
                    Settle(rng);
                }
                return true;
            }

            bool CanDouble(int bankroll) const
            {
                return phase == Phase::Playing && hands[active].cards.size() == 2 && Committed() + hands[active].bet <= bankroll;
            }

            bool CanSplit(int bankroll) const
            {
                if (phase != Phase::Playing || hands.size() != 1) return false;
                const auto& cards = hands[active].cards;
                return cards.size() == 2 && CardValue(cards[0]) == CardValue(cards[1]) && Committed() + hands[active].bet <= bankroll;
            }

            void Hit(Rng& rng)
            {
                if (phase != Phase::Playing) return;
                auto& hand = hands[active];
                hand.cards.push_back(Draw(rng));
                if (Total(hand.cards) >= 21) Finish(rng);
            }

            void Stand(Rng& rng)
            {
                if (phase == Phase::Playing) Finish(rng);
            }

            bool Double(int bankroll, Rng& rng)
            {
                if (!CanDouble(bankroll)) return false;
                auto& hand = hands[active];
                hand.bet *= 2;
                hand.doubled = true;
                hand.cards.push_back(Draw(rng));
                Finish(rng);
                return true;
            }

            // One split; split aces get one card each and stand.
            bool Split(int bankroll, Rng& rng)
            {
                if (!CanSplit(bankroll)) return false;
                Hand second{.cards = {hands[0].cards[1]}, .bet = hands[0].bet, .fromSplit = true};
                hands[0].cards.pop_back();
                hands[0].fromSplit = true;
                hands.push_back(second);
                const bool aces = hands[0].cards[0].rank == kAce;
                for (auto& hand : hands) {
                    hand.cards.push_back(Draw(rng));
                    if (aces || Total(hand.cards) == 21) hand.done = true;
                }
                if (hands[0].done) Finish(rng);
                return true;
            }

        private:
            void Finish(Rng& rng)
            {
                hands[active].done = true;
                while (active < hands.size() && hands[active].done) ++active;
                if (active >= hands.size()) Settle(rng);
            }

            void Settle(Rng& rng)
            {
                active = hands.size() - 1;
                const bool anyLive = std::ranges::any_of(hands, [](const Hand& hand) { return Total(hand.cards) <= 21; });
                const bool playerNatural = hands.size() == 1 && !hands[0].fromSplit && Natural(hands[0].cards);
                if (anyLive && !playerNatural && !Natural(dealer)) {
                    for (;;) {
                        bool soft = false;
                        const int total = Total(dealer, &soft);
                        if (total < 17 || (total == 17 && soft && !rules.dealerStandsSoft17)) dealer.push_back(Draw(rng));
                        else break;
                    }
                }
                const int house = Total(dealer);
                net = 0;
                for (auto& hand : hands) {
                    const int total = Total(hand.cards);
                    const bool natural = !hand.fromSplit && Natural(hand.cards);
                    if (natural && !Natural(dealer)) hand.result = static_cast<int>(static_cast<float>(hand.bet) * rules.payout);
                    else if (natural || (Natural(dealer) && !natural)) hand.result = natural ? 0 : -hand.bet;
                    else if (total > 21) hand.result = -hand.bet;
                    else if (house > 21 || total > house) hand.result = hand.bet;
                    else if (total < house) hand.result = -hand.bet;
                    else hand.result = 0;
                    net += hand.result;
                }
                phase = Phase::Settled;
            }
        };
    }

    // ---- roulette (American: 0, 00 and 1-36) ----

    namespace roulette
    {
        inline constexpr int kDoubleZero = 37;
        inline constexpr int kPockets = 38;

        inline bool IsRed(int number)
        {
            constexpr std::array<int, 18> red{1, 3, 5, 7, 9, 12, 14, 16, 18, 19, 21, 23, 25, 27, 30, 32, 34, 36};
            return std::ranges::find(red, number) != red.end();
        }

        enum class Kind : std::uint8_t { Straight, Red, Black, Odd, Even, Low, High, Dozen, Column };

        struct Bet
        {
            Kind kind{};
            int number{};  // Straight: 0..36 or kDoubleZero; Dozen / Column: 1..3
            int amount{};
            bool operator==(const Bet&) const = default;
        };

        inline bool Wins(const Bet& bet, int pocket)
        {
            const bool zero = pocket == 0 || pocket == kDoubleZero;
            switch (bet.kind) {
            case Kind::Straight: return pocket == bet.number;
            case Kind::Red: return !zero && IsRed(pocket);
            case Kind::Black: return !zero && !IsRed(pocket);
            case Kind::Odd: return !zero && pocket % 2 == 1;
            case Kind::Even: return !zero && pocket % 2 == 0;
            case Kind::Low: return !zero && pocket <= 18;
            case Kind::High: return !zero && pocket >= 19;
            case Kind::Dozen: return !zero && (pocket - 1) / 12 + 1 == bet.number;
            case Kind::Column: return !zero && (pocket - 1) % 3 + 1 == bet.number;
            }
            return false;
        }

        inline int Odds(Kind kind)
        {
            switch (kind) {
            case Kind::Straight: return 35;
            case Kind::Dozen:
            case Kind::Column: return 2;
            default: return 1;
            }
        }

        inline int Net(const std::vector<Bet>& bets, int pocket)
        {
            int net = 0;
            for (const auto& bet : bets) net += Wins(bet, pocket) ? bet.amount * Odds(bet.kind) : -bet.amount;
            return net;
        }

        inline int Spin(Rng& rng) { return std::uniform_int_distribution<int>(0, kPockets - 1)(rng); }
    }

    // ---- slots ----

    namespace slots
    {
        // CSNO symbol order: Bell, Bar, Seven, Lemon, Grapes, Orange, then W = Cherry; kBlank is the divider.
        inline constexpr int kSymbols = 7, kCherry = 6, kBlank = -1;
        inline constexpr std::array<int, 6> kThreeOfAKind{10, 20, 30, 40, 60, 100};
        inline constexpr std::array<int, 4> kCherries{0, 2, 5, 10};

        // Each symbol's stops, round robin, a divider after every symbol (the divider counts as a stop).
        inline std::vector<int> Reel(const std::array<int, kSymbols>& stops)
        {
            std::vector<int> reel;
            const int most = *std::ranges::max_element(stops);
            for (int pass = 0; pass < most; ++pass)
                for (int symbol = 0; symbol < kSymbols; ++symbol)
                    if (pass < stops[symbol]) {
                        reel.push_back(symbol);
                        reel.push_back(kBlank);
                    }
            if (reel.empty()) reel.push_back(kBlank);
            return reel;
        }

        // Bet multiplier of a payline (0 = lost).
        inline int Multiplier(const std::array<int, 3>& line)
        {
            if (line[0] >= 0 && line[0] != kCherry && line[0] == line[1] && line[1] == line[2]) return kThreeOfAKind[static_cast<std::size_t>(line[0])];
            return kCherries[static_cast<std::size_t>(std::ranges::count(line, kCherry))];
        }

        inline std::array<int, 3> Spin(const std::vector<int>& reel, Rng& rng, std::array<std::size_t, 3>* stopsOut = nullptr)
        {
            std::uniform_int_distribution<std::size_t> pick(0, reel.size() - 1);
            std::array<int, 3> line{};
            for (std::size_t i = 0; i < 3; ++i) {
                const auto at = pick(rng);
                if (stopsOut) (*stopsOut)[i] = at;
                line[i] = reel[at];
            }
            return line;
        }
    }

    // ---- Caravan ----

    namespace caravan
    {
        inline constexpr int kHandSize = 8, kOpeningPlays = 3, kMinDeck = 30;

        struct Placed
        {
            Card card;
            std::vector<Card> faces;  // Kings, Queens and Jokers on it, in play order
        };
        using Caravan = std::vector<Placed>;

        struct Side
        {
            std::vector<Card> deck, hand;
            std::array<Caravan, 3> caravans;
            int openingPlays{};
        };

        enum class Kind : std::uint8_t { Play, Discard, Disband };

        struct Move
        {
            Kind kind{};
            int hand{-1};     // the card in hand (Play / Discard)
            int owner{};      // whose caravan (Play / Disband): 0 player, 1 opponent
            int caravan{};
            int target{-1};   // a face card's number card in that caravan
            bool operator==(const Move&) const = default;
        };

        inline int Value(const Caravan& caravan)
        {
            int value = 0;
            for (const auto& placed : caravan) {
                int card = placed.card.rank;
                for (const auto& face : placed.faces) card *= face.rank == kKing ? 2 : 1;
                value += card;
            }
            return value;
        }

        inline bool Sold(int value) { return value >= 21 && value <= 26; }

        // +1 ascending, -1 descending, 0 not set; each Queen on the last card reverses it.
        inline int Direction(const Caravan& caravan)
        {
            if (caravan.size() < 2) return 0;
            const auto& last = caravan.back();
            int direction = last.card.rank > caravan[caravan.size() - 2].card.rank ? 1 : -1;
            for (const auto& face : last.faces) direction = face.rank == kQueen ? -direction : direction;
            return direction;
        }

        // The last card's suit, or the last Queen's on it.
        inline std::uint8_t CaravanSuit(const Caravan& caravan)
        {
            if (caravan.empty()) return 0;
            std::uint8_t suit = caravan.back().card.suit;
            for (const auto& face : caravan.back().faces)
                if (face.rank == kQueen) suit = face.suit;
            return suit;
        }

        // -1 undecided, else the side that wins the pair (one sold caravan, or the higher of two sold ones).
        inline int PairWinner(int mine, int theirs)
        {
            const bool a = Sold(mine), b = Sold(theirs);
            if (a && b) return mine == theirs ? -1 : (mine > theirs ? 0 : 1);
            if (a) return 0;
            if (b) return 1;
            return -1;
        }

        struct Game
        {
            std::array<Side, 2> sides;
            int turn{};       // whose move
            int winner{-1};   // -1 while playing

            bool Opening(int side) const { return sides[side].openingPlays < kOpeningPlays; }

            // Shuffled decks dealt kHandSize each; the player moves first.
            void Start(std::vector<Card> player, std::vector<Card> opponent, Rng& rng)
            {
                *this = {};
                sides[0].deck = std::move(player);
                sides[1].deck = std::move(opponent);
                for (auto& side : sides) {
                    Shuffle(side.deck, rng);
                    for (int i = 0; i < kHandSize && !side.deck.empty(); ++i) {
                        side.hand.push_back(side.deck.back());
                        side.deck.pop_back();
                    }
                }
                Check();
            }

            bool Legal(const Move& move) const
            {
                if (winner >= 0) return false;
                const auto& me = sides[turn];
                const bool opening = Opening(turn);
                if (move.kind == Kind::Disband) {
                    return !opening && move.owner == turn && move.caravan >= 0 && move.caravan < 3 && !me.caravans[move.caravan].empty();
                }
                if (move.hand < 0 || move.hand >= static_cast<int>(me.hand.size())) return false;
                const auto& card = me.hand[move.hand];
                if (move.kind == Kind::Discard) return !opening || std::ranges::none_of(me.hand, IsNumber);
                if (move.caravan < 0 || move.caravan >= 3 || move.owner < 0 || move.owner > 1) return false;
                const auto& caravan = sides[move.owner].caravans[move.caravan];
                if (IsNumber(card)) {
                    if (move.owner != turn) return false;
                    if (opening) return caravan.empty();
                    if (caravan.empty()) return true;
                    const auto& last = caravan.back().card;
                    if (card.rank == last.rank) return false;
                    const int direction = Direction(caravan);
                    if (direction == 0 || card.suit == CaravanSuit(caravan)) return true;
                    return direction > 0 ? card.rank > last.rank : card.rank < last.rank;
                }
                if (opening || move.target < 0 || move.target >= static_cast<int>(caravan.size())) return false;
                return card.rank != kQueen || move.target == static_cast<int>(caravan.size()) - 1;
            }

            std::vector<Move> LegalMoves() const
            {
                std::vector<Move> moves;
                const auto& me = sides[turn];
                for (int hand = 0; hand < static_cast<int>(me.hand.size()); ++hand) {
                    for (int owner = 0; owner < 2; ++owner)
                        for (int caravan = 0; caravan < 3; ++caravan) {
                            const auto size = static_cast<int>(sides[owner].caravans[caravan].size());
                            if (IsNumber(me.hand[hand])) {
                                if (Move move{Kind::Play, hand, owner, caravan}; Legal(move)) moves.push_back(move);
                            } else {
                                for (int target = 0; target < size; ++target)
                                    if (Move move{Kind::Play, hand, owner, caravan, target}; Legal(move)) moves.push_back(move);
                            }
                        }
                    if (Move move{Kind::Discard, hand}; Legal(move)) moves.push_back(move);
                }
                for (int caravan = 0; caravan < 3; ++caravan)
                    if (Move move{Kind::Disband, -1, turn, caravan}; Legal(move)) moves.push_back(move);
                return moves;
            }

            bool Apply(const Move& move)
            {
                if (!Legal(move)) return false;
                auto& me = sides[turn];
                const bool opening = Opening(turn);
                if (move.kind == Kind::Disband) {
                    me.caravans[move.caravan].clear();
                } else {
                    const Card card = me.hand[move.hand];
                    me.hand.erase(me.hand.begin() + move.hand);
                    if (move.kind == Kind::Play) Place(card, move);
                    if (opening) ++me.openingPlays;
                    else if (!me.deck.empty()) {
                        me.hand.push_back(me.deck.back());
                        me.deck.pop_back();
                    }
                }
                turn = 1 - turn;
                Check();
                return true;
            }

            int Pair(int caravan) const { return PairWinner(Value(sides[0].caravans[caravan]), Value(sides[1].caravans[caravan])); }

        private:
            void Place(const Card& card, const Move& move)
            {
                auto& caravan = sides[move.owner].caravans[move.caravan];
                if (IsNumber(card)) {
                    caravan.push_back({card});
                    return;
                }
                auto& target = caravan[move.target];
                if (card.rank == kJack) {
                    caravan.erase(caravan.begin() + move.target);
                    return;
                }
                target.faces.push_back(card);
                if (card.rank != kJoker) return;
                // Joker: on an Ace every other card of its suit leaves the table, on 2-10 every other card of its value.
                const Card hit = target.card;
                for (int owner = 0; owner < 2; ++owner)
                    for (int index = 0; index < 3; ++index) {
                        auto& other = sides[owner].caravans[index];
                        Caravan kept;
                        for (int at = 0; at < static_cast<int>(other.size()); ++at) {
                            const bool joker = owner == move.owner && index == move.caravan && at == move.target;
                            const bool removed = hit.rank == kAce ? other[at].card.suit == hit.suit : other[at].card.rank == hit.rank;
                            if (joker || !removed) kept.push_back(std::move(other[at]));
                        }
                        other = std::move(kept);
                    }
            }

            void Check()
            {
                if (Opening(0) || Opening(1)) {
                    for (int side = 0; side < 2; ++side)
                        if (sides[side].hand.empty() && sides[side].deck.empty()) winner = 1 - side;
                    return;
                }
                int wins[2]{};
                bool decided = true;
                for (int caravan = 0; caravan < 3; ++caravan) {
                    const int pair = Pair(caravan);
                    if (pair < 0) decided = false;
                    else ++wins[pair];
                }
                if (decided) winner = wins[0] >= 2 ? 0 : 1;
                // A side with no card left to play loses.
                else if (sides[turn].hand.empty()) winner = 1 - turn;
            }
        };

        // The AI's view of a position, for `side`: sold caravans and winning pairs count most.
        inline int Score(const Game& game, int side)
        {
            if (game.winner >= 0) return game.winner == side ? 100000 : -100000;
            int score = 0;
            for (int caravan = 0; caravan < 3; ++caravan) {
                const auto worth = [](int value) { return Sold(value) ? 40 + value : (value > 26 ? -3 * (value - 26) : value); };
                score += worth(Value(game.sides[side].caravans[caravan])) - worth(Value(game.sides[1 - side].caravans[caravan]));
                const int pair = game.Pair(caravan);
                if (pair >= 0) score += pair == 0 ? (side == 0 ? 60 : -60) : (side == 1 ? 60 : -60);
            }
            score += static_cast<int>(game.sides[side].hand.size());
            return score;
        }

        // Difficulty 0..3: the chance of a random legal move falls from 45 % to none; otherwise the best-scoring one.
        inline std::optional<Move> ChooseMove(const Game& game, int difficulty, Rng& rng)
        {
            const auto moves = game.LegalMoves();
            if (moves.empty()) return std::nullopt;
            constexpr std::array<double, 4> kRandom{0.45, 0.25, 0.1, 0.0};
            if (std::bernoulli_distribution(kRandom[static_cast<std::size_t>(std::clamp(difficulty, 0, 3))])(rng))
                return moves[std::uniform_int_distribution<std::size_t>(0, moves.size() - 1)(rng)];
            const int side = game.turn;
            std::optional<Move> best;
            int bestScore = 0;
            for (const auto& move : moves) {
                Game next = game;
                next.Apply(move);
                int score = Score(next, side) - (move.kind == Kind::Play ? 0 : 2);
                if (!best || score > bestScore) {
                    best = move;
                    bestScore = score;
                }
            }
            return best;
        }
    }
}
