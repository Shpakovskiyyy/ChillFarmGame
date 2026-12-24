#include "JournalMap.h"

#include "TileGrid.h"


namespace JournalMapPrivate
{
	enum class EWash : uint8 { None, Meadow, Forest, Sand, Rock, Water, Field, Road };

	EWash GetWash(const FTileData* InTile)
	{
		if (!InTile || !InTile->IsGenerated()) return EWash::None;
		switch (InTile->Type)
		{
			case ETileType::Water:    return EWash::Water;
			case ETileType::Farmland: return EWash::Field;
			case ETileType::Road:     return EWash::Road;
			case ETileType::Sand:     return EWash::Sand;
			case ETileType::Rock:     return EWash::Rock;
			default:                  return InTile->Biome == EBiomeType::Forest ? EWash::Forest : EWash::Meadow;
		}
	}

	FColor GetColor(EWash InWash)
	{
		switch (InWash)
		{
			case EWash::Meadow: return FColor(206, 211, 160);
			case EWash::Forest: return FColor(159, 178, 124);
			case EWash::Sand:   return FColor(232, 214, 168);
			case EWash::Rock:   return FColor(196, 188, 176);
			case EWash::Water:  return FColor(160, 189, 196);
			case EWash::Field:  return FColor(184, 144, 104);
			case EWash::Road:   return FColor(226, 204, 164);
			default:            return FColor(0, 0, 0, 0);
		}
	}

	const FColor Ink(84, 66, 50);
	// The small marks are lighter than the outlines.
	const FColor FaintInk(122, 112, 88);

	// The picture while it is being made: what each pixel is, and its colour.
	struct FMapCanvas
	{
		FIntPoint Size;
		TArray<EWash> Washes;
		TArray<FColor> Colors;

		EWash Get(int32 InX, int32 InY) const
		{
			return InX < 0 || InY < 0 || InX >= Size.X || InY >= Size.Y ? EWash::None : Washes[InX + InY * Size.X];
		}
	};

	// A tree, a peak or a ripple, as rows of a small drawing.
	TConstArrayView<const TCHAR*> GetMark(EWash InWash)
	{
		static const TCHAR* const Tree[] = { TEXT("..##..."), TEXT(".#..#.."), TEXT("#....#."), TEXT("#....#."), TEXT(".####.."), TEXT("..##..."), TEXT("..##...") };
		static const TCHAR* const Peak[] = { TEXT("...#..."), TEXT("..#.#.."), TEXT(".#...#."), TEXT("#.....#") };
		static const TCHAR* const Ripple[] = { TEXT(".##...##."), TEXT("#..###..#") };
		switch (InWash)
		{
			case EWash::Forest: return Tree;
			case EWash::Rock:   return Peak;
			case EWash::Water:  return Ripple;
			default:            return {};
		}
	}

	void DrawMark(FMapCanvas& InOutCanvas, const FIntPoint& InAt)
	{
		const auto Wash = InOutCanvas.Get(InAt.X, InAt.Y);
		const auto Mark = GetMark(Wash);
		if (Mark.IsEmpty()) return;

		// Only where the whole mark fits on its own ground.
		const FIntPoint Size(FCString::Strlen(Mark[0]), Mark.Num());
		const auto First = InAt - Size / 2;
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			for (int32 X = 0; X < Size.X; ++X) if (InOutCanvas.Get(First.X + X, First.Y + Y) != Wash) return;
		}
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			for (int32 X = 0; X < Size.X; ++X)
			{
				if (Mark[Y][X] == TEXT('#')) InOutCanvas.Colors[First.X + X + (First.Y + Y) * InOutCanvas.Size.X] = FaintInk;
			}
		}
	}
}


namespace JournalMap
{
	using namespace JournalMapPrivate;

	FWindow MakeWindow(TConstArrayView<FIntPoint> InPlaces, float InAspect, const FIntPoint& InMapSize)
	{
		// The places stay this share of the window away from its edges.
		constexpr float Room = 0.7f;

		FBox2f Box(ForceInit);
		for (const auto& Place : InPlaces) Box += FVector2f(Place) + 0.5f;
		if (!Box.bIsValid) Box = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);

		const auto Aspect = FMath::Max(InAspect, UE_KINDA_SMALL_NUMBER);
		const auto Span = Box.GetSize() / Room;
		const auto High = FMath::Max3(MinTilesHigh, Span.Y, Span.X / Aspect);
		FWindow Window;
		Window.Size = FVector2f(High * Aspect, High);
		Window.Min = Box.GetCenter() - Window.Size * 0.5f;
		auto KeepOnMap = [](float InMin, float InSize, int32 InMap)
		{
			const auto Spare = static_cast<float>(InMap) - InSize;
			return Spare > 0.f ? FMath::Clamp(InMin, 0.f, Spare) : Spare * 0.5f;
		};
		Window.Min.X = KeepOnMap(Window.Min.X, Window.Size.X, InMapSize.X);
		Window.Min.Y = KeepOnMap(Window.Min.Y, Window.Size.Y, InMapSize.Y);
		return Window;
	}

	TArray<FColor> Paint(const FTileGrid& InGrid, const FWindow& InWindow, const FIntPoint& InPixels)
	{
		if (InPixels.X <= 0 || InPixels.Y <= 0) return {};

		FMapCanvas Canvas;
		Canvas.Size = InPixels;
		Canvas.Washes.Reserve(InPixels.X * InPixels.Y);
		for (int32 Y = 0; Y < InPixels.Y; ++Y)
		{
			for (int32 X = 0; X < InPixels.X; ++X)
			{
				const auto Share = (FVector2f(FIntPoint(X, Y)) + 0.5f) / FVector2f(InPixels);
				const auto At = InWindow.Min + Share * InWindow.Size;
				Canvas.Washes.Add(GetWash(InGrid.FindTile(FIntPoint(FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y)))));
			}
		}

		// Ink where the ground changes, on one side of the change only. Woods run into meadows without a line.
		Canvas.Colors.Reserve(Canvas.Washes.Num());
		auto IsSoft = [](EWash InWash) { return InWash == EWash::Meadow || InWash == EWash::Forest; };
		for (int32 Y = 0; Y < InPixels.Y; ++Y)
		{
			for (int32 X = 0; X < InPixels.X; ++X)
			{
				const auto Wash = Canvas.Get(X, Y);
				auto IsEdge = [&](EWash InOther) { return InOther != Wash && !(IsSoft(InOther) && IsSoft(Wash)); };
				const auto bRight = X + 1 < InPixels.X && IsEdge(Canvas.Get(X + 1, Y));
				const auto bBelow = Y + 1 < InPixels.Y && IsEdge(Canvas.Get(X, Y + 1));
				Canvas.Colors.Add(bRight || bBelow ? Ink : GetColor(Wash));
			}
		}

		// Marks in loose rows, every second one shifted by half a step.
		constexpr int32 StepX = 26;
		constexpr int32 StepY = 17;
		for (int32 Row = 0; Row * StepY < InPixels.Y; ++Row)
		{
			for (int32 X = Row % 2 == 0 ? 0 : StepX / 2; X < InPixels.X; X += StepX) DrawMark(Canvas, FIntPoint(X, Row * StepY));
		}
		return MoveTemp(Canvas.Colors);
	}
}
