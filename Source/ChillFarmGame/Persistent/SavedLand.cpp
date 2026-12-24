#include "SavedLand.h"

#include "TileGrid.h"
#include "TileMutation.h"

#include "Misc/Compression.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"


namespace SavedLandPrivate
{
	// Far above any map the generator makes; keeps a broken save from asking for all the memory.
	constexpr int32 MaxMapSide = 8192;
	constexpr int32 MaxDataSize = 64 * 1024 * 1024;

	void SerializeTile(FArchive& InOutArchive, FTileData& InOutTile)
	{
		InOutArchive << InOutTile.Type << InOutTile.Biome << InOutTile.Height << InOutTile.Slope;
		InOutArchive << InOutTile.Fertility << InOutTile.Moisture << InOutTile.Flags << InOutTile.Water;
	}

	void SerializeResource(FArchive& InOutArchive, FTileResource& InOutResource, uint8& InOutType)
	{
		InOutArchive << InOutResource.Tile << InOutType << InOutResource.Variant << InOutResource.Seed << InOutResource.Growth;
	}

	bool IsValid(const FTileData& InTile)
	{
		return InTile.Type <= ETileType::ETileType_MAX && InTile.Biome <= EBiomeType::EBiomeType_MAX;
	}
}


FIntRect SavedLand::GetWindow(const FIntPoint& InMapSize, const FIntPoint& InCentre)
{
	const auto Chunk = FIntPoint(FMath::Clamp(InCentre.X, 0, InMapSize.X - 1), FMath::Clamp(InCentre.Y, 0, InMapSize.Y - 1)) / ChunkTiles;
	const auto Around = FIntPoint(ChunksAround, ChunksAround);
	return FIntRect(((Chunk - Around) * ChunkTiles).ComponentMax(FIntPoint::ZeroValue),
		((Chunk + Around + FIntPoint(1, 1)) * ChunkTiles).ComponentMin(InMapSize));
}

void SavedLand::Pack(const FTileGrid& InGrid, const TMap<FIntPoint, FTileResource>& InResources, const FIntRect& InWindow, FSavedLand& OutLand)
{
	OutLand = FSavedLand();
	if (InGrid.IsEmpty() || InWindow.IsEmpty()) return;

	const auto& Layout = InGrid.GetLayout();
	OutLand.MapSize = Layout.Size;
	OutLand.TileSize = Layout.TileSize;
	OutLand.LevelHeight = Layout.LevelHeight;
	OutLand.Origin = Layout.Origin;
	OutLand.First = InWindow.Min;
	OutLand.End = InWindow.Max;

	TArray<uint8> Raw;
	FMemoryWriter Writer(Raw);
	for (int32 Y = InWindow.Min.Y; Y < InWindow.Max.Y; ++Y)
	{
		for (int32 X = InWindow.Min.X; X < InWindow.Max.X; ++X)
		{
			auto Tile = InGrid.GetTile(FIntPoint(X, Y));
			SavedLandPrivate::SerializeTile(Writer, Tile);
		}
	}

	TArray<FTileResource> Kept;
	for (const auto& [Tile, Resource] : InResources) if (Resource.Type && OutLand.Contains(Tile)) Kept.Add(Resource);
	// The same state always gives the same save.
	Kept.Sort([](const FTileResource& A, const FTileResource& B) { return A.Tile.Y != B.Tile.Y ? A.Tile.Y < B.Tile.Y : A.Tile.X < B.Tile.X; });
	int32 Count = Kept.Num();
	Writer << Count;
	for (auto& Resource : Kept)
	{
		const int32 Index = OutLand.ResourceTypes.AddUnique(FSoftObjectPath(Resource.Type.Get()));
		check(Index <= MAX_uint8);
		auto Type = static_cast<uint8>(Index);
		SavedLandPrivate::SerializeResource(Writer, Resource, Type);
	}

	int32 Size = FCompression::CompressMemoryBound(NAME_Zlib, Raw.Num());
	OutLand.Data.SetNumUninitialized(Size);
	if (!FCompression::CompressMemory(NAME_Zlib, OutLand.Data.GetData(), Size, Raw.GetData(), Raw.Num()))
	{
		OutLand = FSavedLand();
		return;
	}
	OutLand.Data.SetNum(Size);
	OutLand.DataSize = Raw.Num();
}

bool SavedLand::Unpack(const FSavedLand& InLand, FTileGrid& OutGrid, TArray<FTileResource>& OutResources)
{
	using namespace SavedLandPrivate;
	OutResources.Reset();
	const auto& Size = InLand.MapSize;
	if (InLand.IsEmpty() || InLand.DataSize <= 0 || InLand.DataSize > MaxDataSize) return false;
	if (Size.X <= 0 || Size.Y <= 0 || Size.X > MaxMapSide || Size.Y > MaxMapSide || InLand.TileSize <= 0.f || InLand.LevelHeight <= 0.f) return false;
	if (InLand.First.X < 0 || InLand.First.Y < 0 || InLand.End.X > Size.X || InLand.End.Y > Size.Y) return false;
	if (InLand.First.X >= InLand.End.X || InLand.First.Y >= InLand.End.Y) return false;

	TArray<uint8> Raw;
	Raw.SetNumUninitialized(InLand.DataSize);
	if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), Raw.Num(), InLand.Data.GetData(), InLand.Data.Num())) return false;

	FTileGridLayout Layout;
	Layout.Size = Size;
	Layout.TileSize = InLand.TileSize;
	Layout.LevelHeight = InLand.LevelHeight;
	Layout.Origin = InLand.Origin;
	auto Grid = FTileGrid(Layout);

	FMemoryReader Reader(Raw);
	for (int32 Y = InLand.First.Y; Y < InLand.End.Y; ++Y)
	{
		for (int32 X = InLand.First.X; X < InLand.End.X; ++X)
		{
			FTileData Tile;
			SerializeTile(Reader, Tile);
			if (Reader.IsError() || !IsValid(Tile)) return false;
			Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetAll(Tile));
		}
	}

	TArray<UResourceTypeData*> Types;
	for (const auto& Path : InLand.ResourceTypes) Types.Add(Cast<UResourceTypeData>(Path.TryLoad()));
	int32 Count = 0;
	Reader << Count;
	for (int32 Index = 0; Index < Count && !Reader.IsError(); ++Index)
	{
		FTileResource Resource;
		uint8 Type = 0;
		SerializeResource(Reader, Resource, Type);
		// A type that no longer exists leaves its spot empty.
		if (Reader.IsError() || !Types.IsValidIndex(Type) || !Types[Type] || !InLand.Contains(Resource.Tile)) continue;
		Resource.Type = Types[Type];
		OutResources.Add(Resource);
	}
	if (Reader.IsError()) return false;

	OutGrid = MoveTemp(Grid);
	return true;
}
