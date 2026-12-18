#include "ShortNumberText.h"

namespace ShortNumberText
{
	// Where the short text switches: below Thousand the number itself, from Thousand "k", from
	// Million "M". Both are int32-safe, so the sign and the digits go through an int64.
	constexpr int32 Thousand = 1000;
	constexpr int32 Million = 1000000;

	FString Format(int32 InValue)
	{
		const auto Value = static_cast<int64>(InValue);
		const auto Magnitude = FMath::Abs(Value);

		if (Magnitude < Thousand) return FString::Printf(TEXT("%d"), InValue);

		const auto Scale = Magnitude >= Million ? Million : Thousand;
		const TCHAR* Suffix = Magnitude >= Million ? TEXT("M") : TEXT("k");
		const auto Whole = Magnitude / Scale;
		const auto Fraction = (Magnitude % Scale) / (Scale / 10);

		auto Text = FString::Printf(TEXT("%lld"), Whole);
		if (Fraction != 0) Text += FString::Printf(TEXT(".%lld"), Fraction);
		Text += Suffix;

		if (Value < 0) Text = FString::Printf(TEXT("-%s"), *Text);
		return Text;
	}
}
