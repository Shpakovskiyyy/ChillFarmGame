#include "WindGustShapes.h"


namespace WindGustShapesPrivate
{
	const FColor Sand(0xE7, 0xD4, 0xB6);
	const FColor Limestone(0xEC, 0xE1, 0xCD);
	const FColor Straw(0xD2, 0xAF, 0x86);

	constexpr int32 StepsPerCubic = 24;

	// Distance between the points of a built line, in cm: fine enough that a curl stays round.
	constexpr float PointSpacing = 12.f;

	TArray<FWindGustDesign> MakeBreeze()
	{
		return {
			{ TEXT("Whisper Arc"), false, {
				{ 1.65f, 0.54f, { {0, 0}, {24, -23}, {68, -23}, {96, 0} }, Limestone },
			} },
			{ TEXT("Lazy S"), false, {
				{ 1.57f, 0.55f, { {0, 0}, {45, -23}, {58, 21}, {112, 0} }, Sand },
			} },
			{ TEXT("Brush Dashes"), false, {
				{ 1.95f, 0.53f, { {0, 0}, {30, 2}, {66, -17}, {108, -11} }, Sand, INDEX_NONE, 1.f,
					{ {0.0, 0.30}, {0.41, 0.61}, {0.69, 0.88}, {0.94, 1.0} } },
			} },
			{ TEXT("Tip Curl"), true, {
				{ 1.72f, 0.55f, { {0, 0}, {25, 5}, {65, 3}, {83, -6}, {106, -17}, {109, 13}, {88, 11}, {81, 10}, {81, 4}, {88, 4} }, Sand, 1 },
			} },
		};
	}

	TArray<FWindGustDesign> MakeWindy()
	{
		return {
			{ TEXT("Long Sweep"), false, {
				{ 3.15f, 0.55f, { {0, -6.5}, {25, 12}, {48, 14.5}, {73, 3.5}, {99, -7.5}, {108.5, -14}, {131, -9.5},
					{151, -5.5}, {153, 12}, {139.5, 14}, {131, 15.5}, {125.5, 7}, {132, 4.5} }, Sand, 2 },
				{ 1.95f, 0.38f, { {13, -22.5}, {38, -6.5}, {54, -8.5}, {72.5, -17}, {87, -23.5}, {102, -29}, {115, -26.5} }, Limestone },
				{ 2.15f, 0.42f, { {20.5, 21}, {45, 30}, {59.5, 29}, {78, 21}, {93, 15}, {103.5, 10.5}, {120, 14.5} }, Sand },
			} },
			{ TEXT("Double Wave"), false, {
				{ 2.75f, 0.57f, { {0, 0}, {17, -29}, {46, -26}, {64, -6}, {85, 17}, {95, 14}, {111, 1}, {132, -20}, {144, -17}, {171, 4} }, Sand },
				{ 1.8f, 0.38f, { {31, 6}, {50, -9}, {60, 6}, {74, 16}, {94, 34}, {111, 28}, {127, 17} }, Limestone },
			} },
			{ TEXT("Midline Eddy"), true, {
				{ 2.85f, 0.55f, { {0, -1}, {32, 12}, {50, 15}, {76, 0}, {109, -19}, {84, -44}, {63, -28},
					{44, -15}, {67, -2}, {88, 0}, {113, 1}, {142, -14}, {163, -8} }, Sand, 1 },
				{ 1.75f, 0.41f, { {6, 13}, {40, 28}, {60, 23}, {85, 16}, {112, 10}, {129, 1}, {146, 4} }, Sand },
			} },
			{ TEXT("Sheared Pair"), false, {
				{ 2.75f, 0.55f, { {0, -14}, {48, -26}, {85, -9}, {114, -7}, {126, -6}, {136, -9}, {168, -13} }, Sand },
				{ 2.30f, 0.45f, { {32, 11}, {56, 1}, {73, -2}, {103, 1}, {128, 4}, {152, 15}, {179, 9} }, Limestone, INDEX_NONE, 0.71f },
			} },
		};
	}

	TArray<FWindGustDesign> MakeStorm()
	{
		return {
			{ TEXT("Frayed Fan"), false, {
				{ 5.8f, 0.66f, { {0, -1}, {65, 15}, {110, 22}, {159, 2}, {182, -7}, {201, -20}, {230, -23} }, Sand, INDEX_NONE, 0.46f },
				{ 3.5f, 0.47f, { {22, -13}, {88, 4}, {120, 6}, {160, -11}, {181, -20}, {203, -33}, {224, -35} }, Limestone, INDEX_NONE, 0.6f },
				{ 3.4f, 0.45f, { {36, 10}, {93, 28}, {123, 32}, {168, 17}, {199, 7}, {214, -3}, {226, -2} }, Sand, INDEX_NONE, 0.60f },
				{ 1.95f, 0.39f, { {150, 9}, {178, 1}, {195, -3}, {214, -10} }, Sand, INDEX_NONE, 0.3f },
			} },
			{ TEXT("Double Curl"), true, {
				{ 4.9f, 0.63f, { {0, -14}, {50, 5}, {116, -10}, {151, -25}, {177, -36}, {197, -13}, {179, 1}, {162, 14}, {143, -5}, {158, -11} }, Sand, 1, 0.42f },
				{ 3.85f, 0.55f, { {21, 3}, {59, 17}, {128, 14}, {179, 9}, {218, 1}, {230, 29}, {205, 38}, {193, 42}, {183, 34}, {190, 26} }, Sand, 1, 0.61f },
				{ 2.65f, 0.43f, { {42, 20}, {87, 30}, {128, 23}, {166, 25} }, Limestone, INDEX_NONE, 0.66f },
			} },
			{ TEXT("Rolling Eddy"), true, {
				{ 4.7f, 0.61f, { {0, 12}, {31, 15}, {48, 11}, {65, -1}, {92, -22}, {75, -48}, {57, -34},
					{38, -20}, {53, -2}, {82, 0}, {96, 2}, {115, 3}, {135, 0},
					{184, -7}, {193, -29}, {154, -25}, {111, -20}, {128, 13}, {177, 12}, {195, 12}, {210, 4}, {230, -7} }, Sand, 1, 0.57f },
				{ 3.15f, 0.46f, { {5, 25}, {39, 30}, {60, 19}, {79, 16}, {119, 8}, {156, 25}, {196, 10} }, Sand, INDEX_NONE, 0.65f },
				{ 2.3f, 0.40f, { {91, 25}, {130, 23}, {148, 32}, {184, 20} }, Limestone, INDEX_NONE, 0.61f },
			} },
			{ TEXT("Snap Hook"), false, {
				{ 5.45f, 0.65f, { {0, 9}, {52, -9}, {99, -14}, {152, -3}, {181, 3}, {202, 9}, {220, 4}, {229, 1}, {221, -7}, {219, -26} }, Sand, 2, 0.50f },
				{ 3.0f, 0.46f, { {19, -9}, {65, -23}, {105, -25}, {148, -17}, {179, -11}, {201, -1}, {214, -7} }, Limestone, INDEX_NONE, 0.5f },
				{ 3.45f, 0.47f, { {49, 12}, {103, -1}, {143, 3}, {181, 14} }, Sand, INDEX_NONE, 0.55f },
			} },
			{ TEXT("Ground Skim"), false, {
				{ 4.6f, 0.61f, { {0, 0}, {42, -7}, {84, -8}, {131, -6}, {161, -5}, {198, -12}, {230, -16} }, Sand, INDEX_NONE, 0.39f },
				{ 3.4f, 0.48f, { {20, -9}, {55, -16}, {105, -16}, {164, -17} }, Straw, INDEX_NONE, 0.47f },
				{ 3.0f, 0.51f, { {44, 6}, {90, 2}, {131, 3}, {183, -3} }, Sand, INDEX_NONE, 0.55f,
					{ {0.0, 0.35}, {0.40, 0.79}, {0.84, 1.0} } },
				{ 2.2f, 0.46f, { {103, 11}, {130, 6}, {171, 10}, {210, 0} }, Straw, INDEX_NONE, 1.f,
					{ {0.0, 0.28}, {0.32, 0.74}, {0.81, 1.0} } },
			} },
		};
	}
}


const TArray<FWindGustDesign>& WindGustShapes::GetPool(EWindGustTier InTier)
{
	using namespace WindGustShapesPrivate;

	static const TArray<FWindGustDesign> Breeze = MakeBreeze();
	static const TArray<FWindGustDesign> Windy = MakeWindy();
	static const TArray<FWindGustDesign> Storm = MakeStorm();

	switch (InTier)
	{
	case EWindGustTier::Breeze: return Breeze;
	case EWindGustTier::Windy: return Windy;
	default: return Storm;
	}
}

float WindGustShapes::GetRoughness(EWindGustTier InTier)
{
	switch (InTier)
	{
	case EWindGustTier::Breeze: return 0.11f;
	case EWindGustTier::Windy: return 0.24f;
	default: return 0.41f;
	}
}

FWindGustLine WindGustShapes::BuildLine(const FWindGustLineShape& InShape, const FWindGustVariation& InVariation, float InScale)
{
	using namespace WindGustShapesPrivate;

	// Walk the cubics into a fine polyline, scaling the curl about the point it starts from.
	TArray<FVector2D> Fine = { InShape.Path[0] };
	const int32 NumCubics = (InShape.Path.Num() - 1) / 3;
	for (int32 Cubic = 0; Cubic < NumCubics; ++Cubic)
	{
		const FVector2D Start = Fine.Last();
		FVector2D Control1 = InShape.Path[1 + Cubic * 3];
		FVector2D Control2 = InShape.Path[2 + Cubic * 3];
		FVector2D End = InShape.Path[3 + Cubic * 3];
		if (InShape.CurlSegment != INDEX_NONE && Cubic >= InShape.CurlSegment)
		{
			const FVector2D Pivot = InShape.Path[InShape.CurlSegment * 3];
			Control1 = Pivot + (Control1 - Pivot) * InVariation.Curl;
			Control2 = Pivot + (Control2 - Pivot) * InVariation.Curl;
			End = Pivot + (End - Pivot) * InVariation.Curl;
		}
		for (int32 Step = 1; Step <= StepsPerCubic; ++Step)
		{
			const double T = static_cast<double>(Step) / StepsPerCubic;
			const double S = 1.0 - T;
			Fine.Add(Start * (S * S * S) + Control1 * (3.0 * S * S * T) + Control2 * (3.0 * S * T * T) + End * (T * T * T));
		}
	}

	const double Side = InVariation.bMirrored ? -1.0 : 1.0;
	const double ToCm = InScale * UnitsToCm;
	for (FVector2D& Point : Fine)
	{
		Point = FVector2D(Point.X, (Point.Y * InVariation.Bend + Point.X * InVariation.Slope) * Side) * ToCm;
	}

	TArray<double> Distances = { 0.0 };
	for (int32 Index = 1; Index < Fine.Num(); ++Index)
	{
		Distances.Add(Distances.Last() + FVector2D::Distance(Fine[Index - 1], Fine[Index]));
	}

	// Even steps along the arc, so the drawing head moves at one speed through bends.
	FWindGustLine Line;
	Line.Length = static_cast<float>(Distances.Last());
	const int32 Steps = FMath::Max(2, FMath::CeilToInt(Line.Length / PointSpacing));
	int32 Segment = 0;
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const double Distance = Distances.Last() * Step / Steps;
		while (Segment < Fine.Num() - 2 && Distances[Segment + 1] < Distance) ++Segment;
		const double Span = Distances[Segment + 1] - Distances[Segment];
		const double Alpha = Span > UE_SMALL_NUMBER ? (Distance - Distances[Segment]) / Span : 0.0;
		Line.Points.Add(FMath::Lerp(Fine[Segment], Fine[Segment + 1], Alpha));
	}
	return Line;
}
