#include "ContentRulesSettings.h"

UContentRulesSettings::UContentRulesSettings()
{
	// World Partition maps keep their actors in separate packages under __ExternalActors__ / __ExternalObjects__.
	CheckedRoots = {
		TEXT("/Game/ChillFarmGame/"),
		TEXT("/Game/__ExternalActors__/ChillFarmGame/"),
		TEXT("/Game/__ExternalObjects__/ChillFarmGame/"),
	};

	ForbiddenReferenceRoots = {
		TEXT("/Game/StarterContent/"),
		TEXT("/Game/CartoonWaterShader/"),
		TEXT("/Game/Emberlight/"),
		TEXT("/Game/Fantastic_Village_Pack/"),
		TEXT("/Game/LUSH_StylizedEnvironmentSet/"),
		TEXT("/Game/Stylized_Forest/"),
		TEXT("/Game/Stylized_Village/"),
		TEXT("/Game/VRS_LowPolyNature/"),
		TEXT("/Game/Developers/"),
	};

	SoftOnlyFromData = {
		TEXT("StaticMesh"), TEXT("SkeletalMesh"), TEXT("Texture2D"), TEXT("TextureCube"),
		TEXT("Material"), TEXT("MaterialInstanceConstant"),
		TEXT("SoundWave"), TEXT("SoundCue"), TEXT("MetaSoundSource"),
		TEXT("NiagaraSystem"), TEXT("WidgetBlueprint"),
	};

	NamePrefixes = {
		{ TEXT("StaticMesh"), TEXT("SM_") },
		{ TEXT("SkeletalMesh"), TEXT("SK_") },
		// The importer names these <Mesh>_Skeleton and <Mesh>_PhysicsAsset, so SK_ is accepted too.
		{ TEXT("Skeleton"), TEXT("SKEL_|SK_") },
		{ TEXT("PhysicsAsset"), TEXT("PHYS_|PA_|SK_") },
		{ TEXT("Texture2D"), TEXT("T_") },
		{ TEXT("TextureCube"), TEXT("T_|HDR_") },
		{ TEXT("Material"), TEXT("M_") },
		{ TEXT("MaterialInstanceConstant"), TEXT("MI_") },
		{ TEXT("MaterialFunction"), TEXT("MF_") },
		{ TEXT("MaterialParameterCollection"), TEXT("MPC_") },
		{ TEXT("Blueprint"), TEXT("BP_") },
		{ TEXT("AnimBlueprint"), TEXT("ABP_") },
		{ TEXT("AnimSequence"), TEXT("A_|MM_") },
		{ TEXT("AnimMontage"), TEXT("AM_") },
		{ TEXT("BlendSpace"), TEXT("BS_") },
		{ TEXT("IKRigDefinition"), TEXT("IK_") },
		{ TEXT("IKRetargeter"), TEXT("RTG_") },
		{ TEXT("DataAsset"), TEXT("DA_") },
		{ TEXT("DataTable"), TEXT("DT_") },
		{ TEXT("CurveFloat"), TEXT("C_") },
		{ TEXT("InputAction"), TEXT("IA_") },
		{ TEXT("InputMappingContext"), TEXT("IMC_") },
		{ TEXT("NiagaraSystem"), TEXT("NS_") },
		{ TEXT("NiagaraEmitter"), TEXT("NE_") },
		{ TEXT("PCGGraph"), TEXT("PCG_") },
		{ TEXT("SoundWave"), TEXT("S_") },
		{ TEXT("SoundCue"), TEXT("SC_") },
		{ TEXT("WidgetBlueprint"), TEXT("WBP_") },
	};
}
