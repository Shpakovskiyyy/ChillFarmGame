#include "AnimalSubsystem.h"

#include "DayCycleSubsystem.h"
#include "FarmAnimal.h"

#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarmAnimals, Log, All);


bool UAnimalSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UAnimalSubsystem::Change(TFunctionRef<bool(FAnimalYard&)> InChange)
{
	if (!InChange(Yard)) return false;
	UpdateActors();
	OnChanged.Broadcast();
	return true;
}

void UAnimalSubsystem::Restore(const FAnimalYard& InYard)
{
	Yard = InYard;
	LastNight = FYardNight();
	UpdateActors();
	OnChanged.Broadcast();
}

void UAnimalSubsystem::RunNight(int32 InDay)
{
	LastNight = Yard.RunNight(InDay);
	if (!Yard.bBuilt) return;

	UE_LOG(LogFarmAnimals, Log, TEXT("Night of day %d: %d hens fed, %d hungry, %d eggs, %d hatched"),
		InDay, LastNight.Fed, LastNight.Hungry, LastNight.Laid, LastNight.Hatched);
	UpdateActors();
	OnChanged.Broadcast();
}

int32 UAnimalSubsystem::GetDay() const
{
	const auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	return DayCycle ? DayCycle->GetDay() : 1;
}

void UAnimalSubsystem::StartActors()
{
	bActorsStarted = true;
	UpdateActors();
}

void UAnimalSubsystem::UpdateActors()
{
	if (!bActorsStarted) return;

	for (auto It = HenActors.CreateIterator(); It; ++It)
	{
		if (Yard.FindHen(It.Key()) && It.Value().IsValid()) continue;
		if (auto* Actor = It.Value().Get()) Actor->Destroy();
		It.RemoveCurrent();
	}
	for (const auto& Hen : Yard.Hens)
	{
		auto& Actor = HenActors.FindOrAdd(Hen.Id);
		if (!Actor.IsValid()) Actor = SpawnAnimal(Hen.Id);
	}
	if (!Dog.IsValid()) Dog = SpawnAnimal(AFarmAnimal::DogId);
}

AFarmAnimal* UAnimalSubsystem::SpawnAnimal(int32 InId) const
{
	auto* Animal = GetWorld()->SpawnActorDeferred<AFarmAnimal>(AFarmAnimal::StaticClass(), FTransform::Identity, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Animal) return nullptr;
	Animal->SetAnimal(InId);
	Animal->FinishSpawning(FTransform::Identity);
	return Animal;
}
