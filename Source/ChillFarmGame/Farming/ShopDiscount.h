#pragma once

#include "CoreMinimal.h"

// What friendship is worth at the shop. A pure rule: it takes numbers and returns a number, and never
// touches the world. Nothing in the game uses it yet.
namespace ShopDiscount
{
	// The discount one heart gives, in percent.
	inline constexpr int32 DiscountPercentPerHeart = 2;

	// Hearts above this give no more discount.
	inline constexpr int32 MaxHearts = 10;

	// The price after the friendship discount: each heart takes DiscountPercentPerHeart off, hearts
	// are clamped to 0..MaxHearts, the result is rounded down but at least 1 when the base price is
	// above 0. A base of 0 or less gives 0.
	CHILLFARMGAME_API int32 Price(int32 InBasePrice, int32 InHearts);
}
