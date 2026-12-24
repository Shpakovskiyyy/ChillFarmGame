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
	// The same id can be another kind of animal in that save, and an actor gets its look only once.
	for (const auto& Pair : Actors) if (auto* Actor = Pair.Value.Get()) Actor->Destroy();
	Actors.Reset();
	UpdateActors();
	OnChanged.Broadcast();
}

void UAnimalSubsystem::RunNight(int32 InDay)
{
	LastNight = Yard.RunNight(InDay);
	if (!Yard.bBuilt && !Yard.bBarnBuilt) return;

	UE_LOG(LogFarmAnimals, Log, TEXT("Night of day %d: %d animals fed, %d hungry, %d eggs, %d hatched, %d litres of milk, %d wool to shear"),
		InDay, LastNight.Fed, LastNight.Hungry, LastNight.Laid, LastNight.Hatched, LastNight.Milk, Yard.GetWool());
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

	for (auto It = Actors.CreateIterator(); It; ++It)
	{
		if (Yard.FindAnimal(It.Key()) && It.Value().IsValid()) continue;
		if (auto* Actor = It.Value().Get()) Actor->Destroy();
		It.RemoveCurrent();
	}
	auto Show = [this](int32 InId)
	{
		auto& Actor = Actors.FindOrAdd(InId);
		if (!Actor.IsValid()) Actor = SpawnAnimal(InId);
	};
	for (const auto& Hen : Yard.Hens) Show(Hen.Id);
	for (const auto& Animal : Yard.Herd) Show(Animal.Id);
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
