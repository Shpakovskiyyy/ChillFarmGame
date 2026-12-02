#include "PCGWorldFillCommon.h"

#include "PCGContext.h"
#include "PCGGraphExecutionStateInterface.h"


UWorld* PCGWorldFill::GetWorld(const FPCGContext& InContext)
{
	return InContext.ExecutionSource.IsValid() ? InContext.ExecutionSource->GetExecutionState().GetWorld() : nullptr;
}

FBox PCGWorldFill::GetBounds(const FPCGContext& InContext)
{
	return InContext.ExecutionSource.IsValid() ? InContext.ExecutionSource->GetExecutionState().GetBounds() : FBox(ForceInit);
}

UPCGBasePointData* PCGWorldFill::NewPoints(FPCGContext& InContext, int32 InNum)
{
	UPCGBasePointData* Data = FPCGContext::NewPointData_AnyThread(&InContext);
	Data->SetNumPoints(InNum);
	Data->AllocateProperties(EPCGPointNativeProperties::Transform | EPCGPointNativeProperties::Seed | EPCGPointNativeProperties::MetadataEntry);

	TPCGValueRange<int64> Entries = Data->GetMetadataEntryValueRange();
	UPCGMetadata* Metadata = Data->MutableMetadata();
	for (int32 Index = 0; Index < InNum; ++Index)
	{
		Entries[Index] = PCGInvalidEntryKey;
		Metadata->InitializeOnSet(Entries[Index]);
	}
	return Data;
}
