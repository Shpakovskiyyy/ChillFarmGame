#include "SnowTrailComponent.h"

#include "SnowRules.h"
#include "TerrainSettings.h"
#include "TileVisualGrid.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"


namespace SnowTrailComponentPrivate
{
	constexpr int32 RecenterTexels = 64;
}


USnowTrailComponent::USnowTrailComponent()
{
	UpdateMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SnowRules::TrailUpdateMaterialPath));
}

void USnowTrailComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!FApp::CanEverRender() || GetNetMode() == NM_DedicatedServer || UpdateMaterial.IsNull()) return;

	UpdateMaterialHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(UpdateMaterial.ToSoftObjectPath());
}

void USnowTrailComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	BindTerrain(true);
	Super::EndPlay(EndPlayReason);
}

bool USnowTrailComponent::InitializeMasks()
{
	if (Terrain) return true;

	auto* Brush = UpdateMaterialHandle ? UpdateMaterial.Get() : nullptr;
	if (!Brush) return false;

	auto* Parent = GetDefault<UTerrainSettings>()->TerrainMaterial.LoadSynchronous();
	UTexture* DefaultMask = nullptr;
	const FHashedMaterialParameterInfo MaskParameter(SnowRules::TrailMaskParameter);
	if (!Parent || !Parent->GetTextureParameterValue(MaskParameter, DefaultMask)) return false;

	for (auto& Mask : Masks)
	{
		Mask = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
		Mask->RenderTargetFormat = RTF_RG32f;
		Mask->AddressX = Mask->AddressY = TA_Clamp;
		Mask->Filter = TF_Bilinear;
		Mask->InitAutoFormat(SnowRules::TrailResolution, SnowRules::TrailResolution);
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Updates); ++Index)
	{
		Updates[Index] = UMaterialInstanceDynamic::Create(Brush, this);
		Updates[Index]->SetTextureParameterValue(SnowRules::TrailMaskParameter, Masks[1 - Index]);
	}
	Terrain = UMaterialInstanceDynamic::Create(Parent, this);
	return true;
}

void USnowTrailComponent::BindTerrain(bool bInRestore) const
{
	auto* World = GetWorld();
	if (!Terrain || !World) return;

	// All streamed ground chunks in this world share the same override. New chunks start
	// with the terrain settings' material, so they pick up the mask here as they appear.
	UMaterialInterface* Parent = Terrain->Parent.Get();
	UMaterialInterface* Override = Terrain.Get();
	for (TActorIterator<ATileVisualGrid> It(World); It; ++It)
	{
		const TInlineComponentArray<UProceduralMeshComponent*> Chunks(*It);
		for (auto* Chunk : Chunks)
		{
			if (Chunk->GetMaterial(0) == (bInRestore ? Override : Parent))
			{
				Chunk->SetMaterial(0, bInRestore ? Parent : Override);
			}
		}
	}
}

FLinearColor USnowTrailComponent::UpdateTrail(float InDeltaSeconds, float InCover, bool bInSnowing)
{
	using namespace SnowTrailComponentPrivate;
	using namespace SnowRules;

	if (InCover <= 0.f)
	{
		PreviousFarmer.Reset();
		bWasGrounded = false;
		RemainingSnowSeconds = 0.f;
		return FLinearColor::Transparent;
	}

	const auto* World = GetWorld();
	const auto* Player = World ? World->GetFirstPlayerController() : nullptr;
	const auto* Farmer = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
	const auto* Movement = Farmer ? Farmer->GetCharacterMovement() : nullptr;
	const auto bGrounded = Movement && Movement->IsMovingOnGround()
		&& Cast<ATileVisualGrid>(Movement->CurrentFloor.HitResult.GetActor());
	const auto Position = Farmer ? FVector2D(Farmer->GetActorLocation()) : PreviousPosition;
	const auto Start = PreviousPosition;
	const auto bWalked = Farmer && PreviousFarmer.Get() == Farmer
		&& CanStampTrail(InCover, bWasGrounded, bGrounded, FVector2D::Distance(Start, Position));
	PreviousFarmer = Farmer;
	PreviousPosition = Position;
	bWasGrounded = bGrounded;
	const auto Print = bWalked ? AdvanceStride(Stride, Start, Position) : TOptional<FFootprint>();
	const auto bStamp = Print.IsSet();

	const auto bHadMarks = RemainingSnowSeconds > 0.f;
	const auto Fade = GetTrailFade(InDeltaSeconds, bInSnowing);
	if (bStamp && InitializeMasks())
	{
		RemainingSnowSeconds = TrailFillSeconds;
	}
	else
	{
		RemainingSnowSeconds = FMath::Max(0.f, RemainingSnowSeconds - Fade * TrailFillSeconds);
	}
	if (RemainingSnowSeconds <= 0.f) return FLinearColor::Transparent;

	const auto TargetCenter = Farmer ? SnapTrailCenter(Position) : CenterTexel;
	const auto Delta = GetTrailReadOffset(CenterTexel, TargetCenter);
	auto ReadOffset = FIntPoint::ZeroValue;
	if (!bHadMarks || FMath::Abs(Delta.X) >= RecenterTexels || FMath::Abs(Delta.Y) >= RecenterTexels)
	{
		CenterTexel = TargetCenter;
		ReadOffset = bHadMarks ? Delta : FIntPoint(TrailResolution, 0);
	}

	if (bStamp || Fade > 0.f || ReadOffset != FIntPoint::ZeroValue)
	{
		const int32 NextMask = 1 - CurrentMask;
		auto* Update = Updates[NextMask].Get();
		const auto Center = bStamp ? GetTrailUV(Print->Center, CenterTexel) : FVector2D::ZeroVector;
		const auto Forward = bStamp ? Print->Forward : FVector2D::ZeroVector;
		const auto HalfLength = bStamp ? static_cast<float>(FootprintHalfLength / TrailWindowSize) : 0.f;
		Update->SetVectorParameterValue(TrailStrokeParameter, FLinearColor(static_cast<float>(Center.X),
			static_cast<float>(Center.Y), static_cast<float>(Forward.X), static_cast<float>(Forward.Y)));
		const FLinearColor Settings(static_cast<float>(ReadOffset.X), static_cast<float>(ReadOffset.Y), Fade, HalfLength);
		Update->SetVectorParameterValue(TrailUpdateParameter, Settings);
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, Masks[NextMask], Update);
		CurrentMask = NextMask;
		Terrain->SetTextureParameterValue(TrailMaskParameter, Masks[CurrentMask]);
	}

	BindTerrain(false);
	const auto Center = GetTrailCenter(CenterTexel);
	return FLinearColor(static_cast<float>(Center.X), static_cast<float>(Center.Y),
		static_cast<float>(1.0 / TrailWindowSize), 1.f);
}
