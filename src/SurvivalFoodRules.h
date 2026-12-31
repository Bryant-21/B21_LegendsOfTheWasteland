#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace b21lotw::survival_food
{
    enum class Kind { kOther, kFood, kWater, kCola, kAlcohol, kCoffee };

    // What a converted ALCH says about itself: its price, the kind its keywords name, and New Vegas' Hardcore amounts.
    struct Item
    {
        std::uint32_t id{};  // without the load index
        bool fo3{};
        Kind kind{};
        int price{};
        float starvation{}, dehydration{}, dries{};
    };

    // `value` stands in for the price in Hardcore:HC_ManagerScript, which counts one number for hunger and thirst alike.
    struct Nutrition
    {
        Kind kind{};
        int value{};
        bool quenches{}, dries{};
    };

    // Fallout 4's numbers for what both games have: Cram restores 50 there and 25 here, Purified Water 50 and 20.
    inline constexpr float kPerStarvation = 0.5F;
    inline constexpr float kPerDehydration = 0.4F;
    // The script takes half the value from the drink pool.
    inline constexpr float kPerDryness = kPerDehydration * 2;
    inline constexpr int kWaterValue = 20;
    inline constexpr int kColaValue = 20;
    inline constexpr int kCoffeeValue = 10;

    // The source files these under Food and conversions kept no trace that they are none.
    constexpr bool IsNoFood(const Item& item)
    {
        constexpr std::array ids{
            0x0EC4A4U, 0x0EC4A6U, 0x0EC4A7U, 0x0EC4A8U, 0x0EC4A9U, 0x0EC4AAU, 0x0EC4ABU, 0x0EC4ACU, 0x0EC4ADU, 0x0EC4AEU,
            0x0EC4AFU, 0x0EC4B0U, 0x0EC4B1U, 0x135689U,  // skill magazines
            0x163171U,                                   // NCR Emergency Radio
            0x6094BBU, 0x60CCF5U, 0x60CCF6U, 0x61110AU,  // Sacred Datura Root, Weapon Binding Ritual, Datura Hide, Blood Shield
            0x80917BU, 0x80CD51U,                        // Fiery Purgative, Roughin' It! Bedroll Kit
        };
        return !item.fo3 && std::ranges::contains(ids, item.id);
    }

    // Items whose record names the wrong kind or that no New Vegas item stands in for.
    constexpr Item Corrected(Item item)
    {
        if (IsNoFood(item)) item.kind = Kind::kOther;
        else if (!item.fo3 && item.id == 0x611112) item.kind = Kind::kCoffee;   // Black Coffee
        else if (!item.fo3 && item.id == 0x0E2F6A) item.kind = Kind::kAlcohol;  // Atomic Cocktail
        else if (item.fo3 && item.id == 0x70104F) item.kind = Kind::kWater;     // Aqua Pura
        else if (item.fo3 && item.id == 0x03404D) item.starvation = 70;         // Mirelurk Cakes
        else if (item.fo3 && (item.id == 0x803FC6 || item.id == 0x803FE9)) item.dehydration = 10;  // Punga Fruit
        else if (item.kind == Kind::kOther && item.starvation > 0) item.kind = Kind::kFood;  // Human Remains, filed as a chem
        return item;
    }

    inline Nutrition Evaluate(const Item& source)
    {
        const auto item = Corrected(source);
        const auto scaled = [](float amount, float factor) { return static_cast<int>(std::lround(amount * factor)); };
        const int water = scaled(item.dehydration, kPerDehydration);
        Nutrition result{ .kind = item.kind, .value = item.price };
        switch (item.kind) {
        case Kind::kFood:
            if (item.starvation > 0) result.value = std::max(scaled(item.starvation, kPerStarvation), water);
            // One number serves both needs, so a meal with a sip of water must not count as a canteen.
            result.quenches = water > 0 && water * 5 >= result.value;
            result.dries = !result.quenches && item.dries > 0;
            break;
        case Kind::kWater:
            result.value = water > 0 ? water : kWaterValue;
            result.quenches = true;
            break;
        case Kind::kCola:
            result.value = std::max(item.price, kColaValue);
            break;
        case Kind::kAlcohol:
            if (item.dries > 0) result.value = scaled(item.dries, kPerDryness);
            break;
        case Kind::kCoffee:
            result.value = kCoffeeValue;
            result.quenches = true;
            break;
        case Kind::kOther:
            if (water > 0) {
                result.value = water;
                result.quenches = true;
            }
            break;
        }
        return result;
    }
}
