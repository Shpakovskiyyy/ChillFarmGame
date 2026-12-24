#include "FaunaSubsystem.h"

#include "FaunaGroupActor.h"

#include "ChillFarmGameCharacter.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmerComponent.h"
#include "PlaceableSubsystem.h"
#include "ResourceSubsystem.h"
#include "TerrainSettings.h"
#include "TileReachability.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ScopeExit.h"


namespace FaunaSubsystemPrivate
{
	TAutoConsoleVariable<int32> CVarEnabled(TEXT("CFG.Wildlife.Enabled"), 1, TEXT("Wild animals: 0 takes them all away."));

	// Resources and buildings settle on a new map before anything is put on it.
	constexpr float NewMapSettleSeconds = 2.f;
	constexpr float StreamingSeconds = 0.4f;
	// The most time one streaming pass spends looking for homes, unless the world is seen for the first time.
	constexpr double SearchSeconds = 0.0015;
	// A clock that moved more than this in one tick was set, not run.
	constexpr float ClockJumpHours = 1.f;
	// How long a frightened group stays away once it is gone.
	constexpr double ShySeconds = 150.0;

	// Groups this near, or in the picture, take a step every frame; the others a few times a second.
	constexpr double NearDistance = 3500.0;
	constexpr float FarStepSeconds = 0.25f;
	constexpr double ShownRadius = 600.0;

	constexpr float StillSpeed = 30.f;
	// Room round a group for the view test, beyond its members.
	constexpr double GroupMargin = 120.0;
	// With the budget full, a group makes way for one at least this much nearer.
	constexpr double MakeWayMargin = 1500.0;
	// Nothing is put down nearer the farmer than this share of what would scare it.
	constexpr float KeepOffShare = 1.2f;
	// The side of a square of ground heights, in tiles, and how many are kept.
	constexpr int32 GroundBlockTiles = 4;
	constexpr int32 MaxGroundBlocks = 512;
	// Trees and rocks within this many tiles of a spot, at most, for the debug commands to call it open.
	constexpr int32 OpenRadius = 5;
	constexpr int32 OpenAtMost = 6;

	// Where a brought group goes: this far ahead of the farmer, in centimetres, inside the picture.
	constexpr float BringDistance = 600.f;
	constexpr int32 BringRadiusTiles = 45;
	// GoTo stops this many tiles from the group's home, looking for cells this far out.
	constexpr int32 GoToAwayTiles = 7;
	constexpr int32 GoToCells = 64;

	// Whether the camera can see an animal here, not only the tree tops.
	bool IsOpen(const FFaunaGround& InGround, const FIntPoint& InTile)
	{
		int32 Standing = 0;
		for (int32 Y = -OpenRadius; Y <= OpenRadius; ++Y)
		{
			for (int32 X = -OpenRadius; X <= OpenRadius; ++X)
			{
				const auto Near = InTile + FIntPoint(X, Y);
				const auto* Tile = InGround.Grid.FindTile(Near);
				Standing += Tile && Tile->HasFlag(ETileFlags::Occupied) && !InGround.IsManMade(Near) ? 1 : 0;
			}
		}
		return Standing <= OpenAtMost;
	}

	uint32 ColorKey(const FLinearColor& InColor)
	{
		return InColor.ToFColor(true).DWColor();
	}
}


bool UFaunaSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UFaunaSubsystem::Deinitialize()
{
	Groups.Reset();
	Plans.Reset();
	Spots.Reset();
	GroundBlocks.Reset();
	Shy.Reset();
	Super::Deinitialize();
}

TStatId UFaunaSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFaunaSubsystem, STATGROUP_Tickables);
}

int32 UFaunaSubsystem::NumAnimalsInView() const
{
	const auto Frame = MakeFrame();
	int32 Count = 0;
	if (!Frame) return Count;
	for (const auto& Group : Groups)
	{
		for (const auto& Member : Group->Sim.GetMembers())
		{
			Count += FaunaView::IsInView(Frame->View, FVector(Member.Position, Frame->FarmerAt.Z), 0.f) ? 1 : 0;
		}
	}
	return Count;
}

int32 UFaunaSubsystem::NumAnimals() const
{
	int32 Count = 0;
	for (const auto& Group : Groups) Count += Group->Sim.GetMembers().Num();
	return Count;
}

void UFaunaSubsystem::Clear()
{
	for (int32 Index = Groups.Num() - 1; Index >= 0; --Index) RemoveAt(Index);
	Shy.Reset();
	bFirstSight = true;
}

float UFaunaSubsystem::TakeWorstTickMs()
{
	const float Worst = WorstTickMs;
	WorstTickMs = 0.f;
	return Worst;
}

bool UFaunaSubsystem::IsManMade(const FIntPoint& InTile) const
{
	const auto* World = GetWorld();
	const auto* Placeables = World->GetSubsystem<UPlaceableSubsystem>();
	if (Placeables && Placeables->HasThing(InTile)) return true;

	const auto* Resources = World->GetSubsystem<UResourceSubsystem>();
	if (Resources && Resources->GetKeepClear().Contains(InTile)) return true;

	// Something stands there and it did not grow there: a building or a station.
	const auto* Tiles = World->GetSubsystem<UTileWorldSubsystem>();
	const auto* Tile = Tiles->GetGrid().FindTile(InTile);
	return Tile && Tile->HasFlag(ETileFlags::Occupied) && !(Resources && Resources->HasResource(InTile));
}

TOptional<UFaunaSubsystem::FFrame> UFaunaSubsystem::MakeFrame() const
{
	const auto* World = GetWorld();
	const auto* Tiles = World->GetSubsystem<UTileWorldSubsystem>();
	const auto* DayCycle = World->GetSubsystem<UDayCycleSubsystem>();
	const auto* Weather = World->GetSubsystem<UWeatherSubsystem>();
	if (!Tiles || !Tiles->HasTiles() || !DayCycle || !Weather || !Weather->HasSeed()) return {};

	const auto* Controller = World->GetFirstPlayerController();
	auto* Farmer = Controller ? Cast<AChillFarmGameCharacter>(Controller->GetPawn()) : nullptr;
	if (!Farmer || !Controller->PlayerCameraManager) return {};

	FFaunaViewpoint View;
	Controller->PlayerCameraManager->GetCameraViewPoint(View.Location, View.Rotation);
	View.FieldOfView = Controller->PlayerCameraManager->GetFOVAngle();
	int32 Width = 0;
	int32 Height = 0;
	Controller->GetViewportSize(Width, Height);
	if (Width > 0 && Height > 0) View.AspectRatio = static_cast<float>(Width) / Height;

	FFaunaMoment Moment;
	Moment.Day = DayCycle->GetDay();
	Moment.Hour = FarmCalendar::ToClockHour(DayCycle->GetTimeOfDay01());
	const auto Now = Weather->GetNow();
	Moment.bRaining = Now.bRaining;
	Moment.bStorm = Now.bRaining && Now.To == EWeatherType::Storm;

	auto Pace = EFarmerPace::Still;
	if (Farmer->GetVelocity().Size2D() > FaunaSubsystemPrivate::StillSpeed)
	{
		const auto* FarmerState = Controller->FindComponentByClass<UFarmerComponent>();
		Pace = FarmerState && FarmerState->IsSprinting() ? EFarmerPace::Running : EFarmerPace::Walking;
	}
	return FFrame{ Tiles->GetGrid(), *Farmer, View, Moment, Farmer->GetActorLocation(), Pace, Weather->GetSeed() };
}

void UFaunaSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	using namespace FaunaSubsystemPrivate;

	const double Started = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		LastTickMs = static_cast<float>((FPlatformTime::Seconds() - Started) * 1000.0);
		WorstTickMs = FMath::Max(WorstTickMs, LastTickMs);
	};

	const auto Frame = CVarEnabled.GetValueOnGameThread() != 0 ? MakeFrame() : TOptional<FFrame>();
	if (!Frame)
	{
		if (!Groups.IsEmpty()) Clear();
		bFirstSight = true;
		return;
	}

	const auto* Tiles = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (Tiles->GetMapVersion() != MapVersion)
	{
		Clear();
		Plans.Reset();
		Spots.Reset();
		GroundBlocks.Reset();
		MapVersion = Tiles->GetMapVersion();
		SettleSeconds = NewMapSettleSeconds;
	}
	if (SettleSeconds > 0.f)
	{
		SettleSeconds -= DeltaTime;
		return;
	}

	// The night can pass while the player looks: the new day's groups arrive as any others do, and those
	// already here stay until they leave. Only a clock someone set shows the world afresh.
	if (Frame->Moment.Day != Day)
	{
		Plans.Reset();
		Spots.Reset();
		Shy.Reset();
		Day = Frame->Moment.Day;
	}
	else if (FMath::Abs(Frame->Moment.Hour - Hour) > ClockJumpHours)
	{
		Clear();
	}
	Hour = Frame->Moment.Hour;

	SinceStreaming += DeltaTime;
	if (bFirstSight || SinceStreaming >= StreamingSeconds)
	{
		SinceStreaming = 0.f;
		UpdateGroups(*Frame);
		RemoveUnseen(*Frame);
		FindPlans(*Frame);
		AddNearest(*Frame);
		bFirstSight = false;
	}

	const auto* Self = this;
	const auto ManMade = [Self](const FIntPoint& InTile) { return Self->IsManMade(InTile); };
	const FFaunaGround Ground{ Frame->Grid, ManMade };
	const FFaunaThreat Threat{ FVector2D(Frame->FarmerAt), Frame->Pace };
	// One new member's shapes a frame.
	for (auto& Group : Groups) if (BuildBody(*Frame, *Group)) break;

	for (auto& Group : Groups)
	{
		const auto Centre = Group->Sim.GetCentre();
		const auto bNear = FVector2D::Distance(Centre, Threat.Position) < NearDistance;
		const auto bSeen = FaunaView::IsInView(Frame->View, FVector(Centre, Frame->FarmerAt.Z), ShownRadius);
		Group->Waiting += DeltaTime;
		if (!bNear && !bSeen && Group->Waiting < FarStepSeconds) continue;

		const float Step = Group->Waiting;
		Group->Waiting = 0.f;
		Group->Sim.Advance(Ground, Step, Threat);
		if (bSeen) ShowGroup(*Frame, *Group, Step);
	}
}

void UFaunaSubsystem::UpdateGroups(const FFrame& InFrame)
{
	using namespace FaunaSubsystemPrivate;

	const auto ManMade = [this](const FIntPoint& InTile) { return IsManMade(InTile); };
	const FFaunaGround Ground{ InFrame.Grid, ManMade };
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto& Group : Groups)
	{
		auto& Sim = Group->Sim;
		if (Sim.GetScares() > Group->ScaresSeen)
		{
			Group->ScaresSeen = Sim.GetScares();
			if (!Group->bBrought) Shy.Add(Group->Plan.Key, Now + ShySeconds);
		}
		if (Sim.IsLeaving()) continue;

		const auto& Kind = Sim.GetKind();
		auto Activity = FaunaPlaces::GetActivity(Kind, Group->Plan.Seed, InFrame.Moment);
		if (Group->bBrought) Activity = EFaunaActivity::Busy;
		if (Activity == EFaunaActivity::Away)
		{
			Sim.Leave(Ground, FVector2D(InFrame.FarmerAt));
			continue;
		}
		Sim.SetActivity(Activity);

		const int32 Leg = FaunaPlaces::GetLeg(Group->Plan.Seed, InFrame.Moment.Day, InFrame.Moment.Hour);
		if (InFrame.Moment.bStorm)
		{
			if (!Sim.IsSheltering()) Sim.TakeCover(Ground, FaunaPlaces::GetCover(Ground, Kind, Sim.GetSpot()));
			continue;
		}
		const auto bCalmed = Sim.IsSheltering();
		if (bCalmed) Sim.EndCover();
		if ((Leg == Group->Leg && !bCalmed) || Sim.IsAlarmed() || Group->bBrought) continue;
		Group->Leg = Leg;
		// A group that was frightened lives on from where it ended up, not back beside the fright.
		if (Group->ScaresSeen > 0) Group->Plan.Home = Sim.GetSpot();
		Sim.MoveTo(Ground, FaunaPlaces::GetSpot(Ground, Group->Plan, InFrame.Moment.Day, Leg));
	}
}

void UFaunaSubsystem::RemoveUnseen(const FFrame& InFrame)
{
	using namespace FaunaSubsystemPrivate;

	for (int32 Index = Groups.Num() - 1; Index >= 0; --Index)
	{
		const auto& Sim = Groups[Index]->Sim;
		const auto Centre = Sim.GetCentre();
		auto Radius = 0.0;
		auto bAllUnder = true;
		for (const auto& Member : Sim.GetMembers())
		{
			Radius = FMath::Max(Radius, FVector2D::Distance(Member.Position, Centre));
			bAllUnder &= Member.State == EFaunaState::Under;
		}
		const auto Point = FVector(Centre, InFrame.FarmerAt.Z);
		if ((Sim.IsLeaving() && bAllUnder)
			|| FaunaView::CanRemove(InFrame.View, InFrame.FarmerAt, Point, Radius + GroupMargin, Sim.IsLeaving()))
		{
			RemoveAt(Index);
		}
	}
}

void UFaunaSubsystem::FindPlans(const FFrame& InFrame)
{
	using namespace FaunaSubsystemPrivate;

	const auto ManMade = [this](const FIntPoint& InTile) { return IsManMade(InTile); };
	const FFaunaGround Ground{ InFrame.Grid, ManMade };
	const auto& Layout = InFrame.Grid.GetLayout();
	const auto Here = Layout.WorldToTile(InFrame.FarmerAt);
	const auto Cell = FIntPoint(Here.X / FaunaPlaces::CellTiles, Here.Y / FaunaPlaces::CellTiles);
	const int32 Reach = FMath::CeilToInt32(FaunaView::AppearDistance / (Layout.TileSize * FaunaPlaces::CellTiles));

	const double Started = FPlatformTime::Seconds();
	// The nearest cells first: rings around the farmer's.
	for (int32 Ring = 0; Ring <= Reach; ++Ring)
	{
		for (int32 Y = -Ring; Y <= Ring; ++Y)
		{
			for (int32 X = -Ring; X <= Ring; ++X)
			{
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) continue;
				const auto At = Cell + FIntPoint(X, Y);
				if (At.X < 0 || At.Y < 0) continue;
				for (int32 Species = 0; Species < FaunaSpecies::GetAll().Num(); ++Species)
				{
					const FFaunaKey Key{ Species, At };
					if (Plans.Contains(Key)) continue;
					Plans.Add(Key, FaunaPlaces::GetGroup(Ground, InFrame.Seed, InFrame.Moment.Day, Key));
					if (!bFirstSight && FPlatformTime::Seconds() - Started > SearchSeconds) return;
				}
			}
		}
	}
}

void UFaunaSubsystem::AddNearest(const FFrame& InFrame)
{
	using namespace FaunaSubsystemPrivate;

	const auto ManMade = [this](const FIntPoint& InTile) { return IsManMade(InTile); };
	const FFaunaGround Ground{ InFrame.Grid, ManMade };
	const auto& Layout = InFrame.Grid.GetLayout();
	const double Now = GetWorld()->GetTimeSeconds();

	TArray<TPair<double, const FFaunaGroupPlan*>> Candidates;
	for (const auto& [Key, Plan] : Plans)
	{
		if (!Plan) continue;
		const auto& Species = FaunaSpecies::GetAll()[Key.Species];
		const auto Distance = FVector::Dist2D(InFrame.FarmerAt, Layout.TileCenter(Plan->Home));
		// The group may have moved from its home towards the farmer.
		if (Distance > FaunaView::AppearDistance + Species.RangeTiles * Layout.TileSize) continue;
		if (const auto* Until = Shy.Find(Key); Until && Now < *Until) continue;
		if (FaunaPlaces::GetActivity(Species, Plan->Seed, InFrame.Moment) == EFaunaActivity::Away) continue;
		if (Groups.ContainsByPredicate([&Key](const TUniquePtr<FGroup>& InGroup) { return InGroup->Plan.Key == Key; })) continue;
		Candidates.Emplace(Distance, &Plan.GetValue());
	}
	Candidates.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });

	for (const auto& [Distance, Plan] : Candidates)
	{
		const auto& Species = FaunaSpecies::GetAll()[Plan->Key.Species];
		const int32 Leg = FaunaPlaces::GetLeg(Plan->Seed, InFrame.Moment.Day, InFrame.Moment.Hour);
		auto Spot = FindSpot(Ground, *Plan, InFrame.Moment.Day, Leg);
		if (InFrame.Moment.bStorm) Spot = FaunaPlaces::GetCover(Ground, Species, Spot);
		// Something may have been built or tilled beside it since this morning.
		if (!FaunaGround::IsClearOfPeople(Ground, Spot, Species.KeepAwayTiles)) continue;

		const auto Point = Layout.TileCenter(Spot, InFrame.Grid.GetTile(Spot).Height);
		const auto Radius = (Species.SpreadTiles + 1) * Layout.TileSize;
		if (!FaunaView::CanAppear(InFrame.View, InFrame.FarmerAt, Point, Radius, Species.RunScare * KeepOffShare, bFirstSight)) continue;
		if (!MakeRoom(InFrame, FVector::Dist2D(InFrame.FarmerAt, Point), Plan->Count)) continue;
		// One at a time, so that no frame pays for several.
		if (Add(InFrame, *Plan, Spot, Leg, false) && !bFirstSight) return;
	}
}

FIntPoint UFaunaSubsystem::FindSpot(const FFaunaGround& InGround, const FFaunaGroupPlan& InPlan, int32 InDay, int32 InLeg)
{
	if (const auto* Found = Spots.Find(InPlan.Key); Found && Found->Key == InLeg) return Found->Value;
	const auto Spot = FaunaPlaces::GetSpot(InGround, InPlan, InDay, InLeg);
	Spots.Add(InPlan.Key, { InLeg, Spot });
	return Spot;
}

bool UFaunaSubsystem::MakeRoom(const FFrame& InFrame, double InDistance, int32 InCount)
{
	using namespace FaunaSubsystemPrivate;

	int32 NumLeft = NumAnimals();
	if (Groups.Num() < MaxGroups && NumLeft + InCount <= MaxAnimals) return true;

	// Those that could make way: unseen, and much farther than the new one. The farthest go first.
	TArray<TPair<double, int32>> Farther;
	for (int32 Index = 0; Index < Groups.Num(); ++Index)
	{
		if (Groups[Index]->bBrought) continue;
		const auto Centre = Groups[Index]->Sim.GetCentre();
		const auto Distance = FVector2D::Distance(Centre, FVector2D(InFrame.FarmerAt));
		if (Distance <= InDistance + MakeWayMargin) continue;
		if (FaunaView::IsInView(InFrame.View, FVector(Centre, InFrame.FarmerAt.Z), ShownRadius)) continue;
		Farther.Emplace(Distance, Index);
	}
	Farther.Sort([](const auto& A, const auto& B) { return A.Key > B.Key; });

	// Nobody leaves unless that is enough for the new one.
	TArray<int32> Leaving;
	for (const auto& [Distance, Index] : Farther)
	{
		Leaving.Add(Index);
		NumLeft -= Groups[Index]->Sim.GetMembers().Num();
		if (Groups.Num() - Leaving.Num() < MaxGroups && NumLeft + InCount <= MaxAnimals) break;
	}
	if (Groups.Num() - Leaving.Num() >= MaxGroups || NumLeft + InCount > MaxAnimals) return false;

	// From the end, so that the other indices stay right.
	Leaving.Sort([](int32 A, int32 B) { return A > B; });
	for (const int32 Index : Leaving) RemoveAt(Index);
	return true;
}

bool UFaunaSubsystem::Add(const FFrame& InFrame, const FFaunaGroupPlan& InPlan, const FIntPoint& InSpot, int32 InLeg, bool bInBrought)
{
	const auto ManMade = [this](const FIntPoint& InTile) { return IsManMade(InTile); };
	const FFaunaGround Ground{ InFrame.Grid, ManMade };
	const auto& Species = FaunaSpecies::GetAll()[InPlan.Key.Species];

	auto* Actor = GetWorld()->SpawnActor<AFaunaGroupActor>();
	if (!Actor) return false;

	auto Group = MakeUnique<FGroup>();
	Group->Plan = InPlan;
	Group->Actor = Actor;
	Group->Leg = InLeg;
	Group->bBrought = bInBrought;
	const auto Activity = bInBrought ? EFaunaActivity::Busy : FaunaPlaces::GetActivity(Species, InPlan.Seed, InFrame.Moment);
	Group->Sim.Start(Ground, InPlan.Key.Species, InPlan.Count, InSpot, InPlan.Seed ^ static_cast<uint32>(InLeg * 92821), Activity);
	// Seen at once, it has to be whole at once; otherwise the members follow frame by frame.
	while ((bFirstSight || bInBrought) && BuildBody(InFrame, *Group)) {}
	Groups.Add(MoveTemp(Group));
	return true;
}

void UFaunaSubsystem::RemoveAt(int32 InIndex)
{
	if (auto* Actor = Groups[InIndex]->Actor.Get()) Actor->Destroy();
	Groups.RemoveAt(InIndex);
}

void UFaunaSubsystem::ShowGroup(const FFrame& InFrame, FGroup& InOutGroup, float InDeltaSeconds)
{
	if (auto* Actor = InOutGroup.Actor.Get())
	{
		Actor->Show(InOutGroup.Sim, [&](const FVector2D& InPosition) { return GetGroundZ(InFrame, InPosition); }, InDeltaSeconds);
	}
}

bool UFaunaSubsystem::BuildBody(const FFrame& InFrame, FGroup& InOutGroup)
{
	auto* Actor = InOutGroup.Actor.Get();
	if (!Actor || Actor->NumBodies() >= InOutGroup.Sim.GetMembers().Num()) return false;
	Actor->BuildNext(InOutGroup.Sim.GetKind(), [this](const FLinearColor& InColor) { return GetMaterial(InColor); });
	ShowGroup(InFrame, InOutGroup, 0.f);
	return true;
}

double UFaunaSubsystem::GetGroundZ(const FFrame& InFrame, const FVector2D& InPosition)
{
	using namespace FaunaSubsystemPrivate;

	const auto& Layout = InFrame.Grid.GetLayout();
	const auto Tile = Layout.WorldToTile(FVector(InPosition, 0.0));
	const auto* Data = InFrame.Grid.FindTile(Tile);
	// A bird may fly off the map.
	if (!Data) return InFrame.FarmerAt.Z - InFrame.Farmer.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

	const auto bSmooth = UTerrainSettings::UseSmoothTerrain();
	if (Data->IsWater())
	{
		const float Drop = bSmooth ? GetDefault<UTerrainSettings>()->Shape.WaterSurfaceDrop * Layout.LevelHeight : 0.f;
		return Layout.LevelToZ(Data->Height) - Drop;
	}
	if (!bSmooth) return Layout.LevelToZ(Data->Height);

	const auto Block = FIntPoint(Tile.X / GroundBlockTiles, Tile.Y / GroundBlockTiles);
	const auto* Patch = GroundBlocks.Find(Block);
	if (!Patch)
	{
		if (GroundBlocks.Num() >= MaxGroundBlocks) GroundBlocks.Reset();
		const auto First = Block * GroundBlockTiles;
		const auto End = (First + FIntPoint(GroundBlockTiles, GroundBlockTiles)).ComponentMin(Layout.Size);
		Patch = &GroundBlocks.Add(Block,
			TileTerrain::FSurfacePatch(InFrame.Grid, GetDefault<UTerrainSettings>()->Shape, FIntRect(First, End)));
	}
	return Patch->GetZ(InPosition);
}

UMaterialInstanceDynamic* UFaunaSubsystem::GetMaterial(const FLinearColor& InColor)
{
	const uint32 Key = FaunaSubsystemPrivate::ColorKey(InColor);
	if (const auto* Found = Materials.Find(Key)) return *Found;

	auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Base) return nullptr;
	auto* Material = UMaterialInstanceDynamic::Create(Base, this);
	Material->SetVectorParameterValue(TEXT("Color"), InColor);
	Materials.Add(Key, Material);
	return Material;
}

TArray<FString> UFaunaSubsystem::Describe() const
{
	TArray<FString> Lines;
	const auto Frame = MakeFrame();
	if (!Frame) return Lines;

	TArray<TPair<double, FString>> Sorted;
	for (const auto& Group : Groups)
	{
		const auto& Sim = Group->Sim;
		const auto Centre = Sim.GetCentre();
		const auto Distance = FVector2D::Distance(Centre, FVector2D(Frame->FarmerAt));
		const auto Tile = Frame->Grid.GetLayout().WorldToTile(FVector(Centre, 0.0));
		int32 Away = 0;
		int32 Resting = 0;
		for (const auto& Member : Sim.GetMembers())
		{
			Away += Member.IsGettingAway() ? 1 : 0;
			Resting += Member.State == EFaunaState::Rest ? 1 : 0;
		}
		Sorted.Emplace(Distance, FString::Printf(TEXT("%-8s x%d at (%d, %d), %.0f m, %d resting, %d getting away%s%s%s%s"),
			*Sim.GetKind().Id.ToString(), Sim.GetMembers().Num(), Tile.X, Tile.Y, Distance / 100.0, Resting, Away,
			Sim.IsSheltering() ? TEXT(", in cover") : TEXT(""), Sim.IsLeaving() ? TEXT(", leaving") : TEXT(""),
			Group->bBrought ? TEXT(", brought") : TEXT(""),
			FaunaView::IsInView(Frame->View, FVector(Centre, Frame->FarmerAt.Z), 0.f) ? TEXT(", in view") : TEXT("")));
	}
	Sorted.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	for (const auto& Line : Sorted) Lines.Add(Line.Value);
	return Lines;
}

bool UFaunaSubsystem::Bring(int32 InSpecies)
{
	using namespace FaunaSubsystemPrivate;

	const auto Frame = MakeFrame();
	if (!Frame || !FaunaSpecies::GetAll().IsValidIndex(InSpecies)) return false;

	const auto ManMade = [this](const FIntPoint& InTile) { return IsManMade(InTile); };
	const FFaunaGround Ground{ Frame->Grid, ManMade };
	const auto& Species = FaunaSpecies::GetAll()[InSpecies];
	const auto& Layout = Frame->Grid.GetLayout();

	// A little up the screen from the farmer.
	const auto Ahead = FVector2D(Frame->View.Rotation.Vector()).GetSafeNormal();
	const auto Wanted = FVector2D(Frame->FarmerAt) + Ahead * BringDistance;
	const auto Middle = Layout.WorldToTile(FVector(Wanted, 0.0));

	// Ground that suits it if there is any near, otherwise any it can stand on.
	auto Spot = FIntPoint::NoneValue;
	// In the open first: under the trees it could not be seen.
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		const bool bStrict = Pass < 2;
		for (int32 Ring = 0; Ring <= BringRadiusTiles && Spot == FIntPoint::NoneValue; ++Ring)
		{
			auto Best = TNumericLimits<double>::Max();
			for (int32 Y = -Ring; Y <= Ring; ++Y)
			{
				for (int32 X = -Ring; X <= Ring; ++X)
				{
					if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) continue;
					const auto Tile = Middle + FIntPoint(X, Y);
					const auto bGood = bStrict ? FaunaPlaces::Suits(Ground, Species, Tile)
						: FaunaGround::CanStand(Ground, Tile, FaunaPlaces::GetFooting(Species));
					if (!bGood || (Pass == 0 && !IsOpen(Ground, Tile))) continue;
					const auto Distance = FVector2D::DistSquared(FVector2D(Layout.TileCenter(Tile)), Wanted);
					if (Distance >= Best) continue;
					Best = Distance;
					Spot = Tile;
				}
			}
		}
		if (Spot != FIntPoint::NoneValue) break;
	}
	if (Spot == FIntPoint::NoneValue) return false;

	// Room in the budget: the farthest make way.
	while (!Groups.IsEmpty() && (Groups.Num() >= MaxGroups || NumAnimals() + Species.MaxCount > MaxAnimals))
	{
		int32 Farthest = 0;
		for (int32 Index = 1; Index < Groups.Num(); ++Index)
		{
			if (FVector2D::DistSquared(Groups[Index]->Sim.GetCentre(), Wanted)
				> FVector2D::DistSquared(Groups[Farthest]->Sim.GetCentre(), Wanted)) Farthest = Index;
		}
		RemoveAt(Farthest);
	}

	FFaunaGroupPlan Plan;
	// A cell no real group has.
	Plan.Key = FFaunaKey{ InSpecies, FIntPoint(INDEX_NONE, ++NextBroughtId) };
	Plan.Home = Spot;
	Plan.Count = Species.MaxCount;
	Plan.Seed = static_cast<uint32>(FMath::Rand());
	return Add(*Frame, Plan, Spot, 0, true);
}

bool UFaunaSubsystem::GoTo(int32 InSpecies)
{
	using namespace FaunaSubsystemPrivate;

	const auto Frame = MakeFrame();
	if (!Frame || !FaunaSpecies::GetAll().IsValidIndex(InSpecies)) return false;

	const auto ManMade = [this](const FIntPoint& InTile) { return IsManMade(InTile); };
	const FFaunaGround Ground{ Frame->Grid, ManMade };
	const auto& Layout = Frame->Grid.GetLayout();
	const auto Here = Layout.WorldToTile(Frame->FarmerAt);
	const auto Cell = FIntPoint(Here.X / FaunaPlaces::CellTiles, Here.Y / FaunaPlaces::CellTiles);

	// A group in the open if there is one, any that is out otherwise.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	for (int32 Ring = 0; Ring <= GoToCells; ++Ring)
	{
		for (int32 Y = -Ring; Y <= Ring; ++Y)
		{
			for (int32 X = -Ring; X <= Ring; ++X)
			{
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) continue;
				const auto Plan = FaunaPlaces::GetGroup(Ground, Frame->Seed, Frame->Moment.Day, FFaunaKey{ InSpecies, Cell + FIntPoint(X, Y) });
				const auto& Species = FaunaSpecies::GetAll()[InSpecies];
				if (!Plan || FaunaPlaces::GetActivity(Species, Plan->Seed, Frame->Moment) == EFaunaActivity::Away) continue;

				// Stand a little way off, down the screen from where they are at this hour.
				const int32 Leg = FaunaPlaces::GetLeg(Plan->Seed, Frame->Moment.Day, Frame->Moment.Hour);
				const auto Spot = FaunaPlaces::GetSpot(Ground, *Plan, Frame->Moment.Day, Leg);
				if (Pass == 0 && !IsOpen(Ground, Spot)) continue;
				const auto Behind = -FVector2D(Frame->View.Rotation.Vector()).GetSafeNormal();
				const auto Wanted = FVector2D(Layout.TileCenter(Spot)) + Behind * GoToAwayTiles * Layout.TileSize;
				const auto Middle = Layout.WorldToTile(FVector(Wanted, 0.0));
				for (int32 Out = 0; Out <= GoToAwayTiles; ++Out)
				{
					for (int32 DY = -Out; DY <= Out; ++DY)
					{
						for (int32 DX = -Out; DX <= Out; ++DX)
						{
							const auto Tile = Middle + FIntPoint(DX, DY);
							const auto* Data = Frame->Grid.FindTile(Tile);
							if (!Data || !TileReachability::IsWalkable(*Data) || Data->HasFlag(ETileFlags::Occupied)) continue;

							auto& Farmer = Frame->Farmer;
							const double Lift = Farmer.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Layout.LevelHeight * 0.5f;
							const auto Feet = Layout.TileCenter(Tile, Data->Height);
							if (!Farmer.TeleportTo(Feet + FVector(0.0, 0.0, Lift), Farmer.GetActorRotation(), false, true)) return false;

							// Put out at once: a timid one this near would never appear by itself.
							Clear();
							return Add(*Frame, *Plan, Spot, Leg, false);
						}
					}
				}
			}
		}
	}
	return false;
}

void UFaunaSubsystem::ScareAll()
{
	const auto Frame = MakeFrame();
	if (!Frame) return;
	for (auto& Group : Groups) Group->Sim.Scare(FVector2D(Frame->FarmerAt));
}
