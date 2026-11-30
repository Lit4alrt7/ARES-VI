#include "Core/MarsEditorScriptLibrary.h"

#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "MarsSurvival.h"
#include "Engine/StaticMesh.h"
#include "MaterialDomain.h"
#include "PhysicsEngine/BodySetup.h"
#if WITH_EDITOR
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

bool UMarsEditorScriptLibrary::ConnectWorldPositionOffset(UMaterial* Material, UMaterialExpression* Expression)
{
#if WITH_EDITORONLY_DATA
	if (!Material || !Expression)
	{
		return false;
	}
	Material->PreEditChange(nullptr);
	// Shadow depth passes render from the light's point of view, where the camera-relative PS1 vertex
	// snap lands elsewhere -> shimmering shadow acne. Route the offset through a "ShadowPassSwitch"
	// (UMaterialExpressionShadowReplace, not exported from Engine -> created and wired by reflection)
	// so shadow casters use the un-jittered surface.
	UMaterialExpression* Source = Expression;
	if (UClass* SwitchClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.MaterialExpressionShadowReplace")))
	{
		UMaterialExpression* Switch = NewObject<UMaterialExpression>(Material, SwitchClass);
		UMaterialExpressionConstant3Vector* Zero = NewObject<UMaterialExpressionConstant3Vector>(Material);
		Zero->Constant = FLinearColor::Black;
		Switch->MaterialExpressionEditorX = Expression->MaterialExpressionEditorX + 220;
		Switch->MaterialExpressionEditorY = Expression->MaterialExpressionEditorY;
		Zero->MaterialExpressionEditorX = Expression->MaterialExpressionEditorX;
		Zero->MaterialExpressionEditorY = Expression->MaterialExpressionEditorY + 160;
		Material->GetExpressionCollection().AddExpression(Switch);
		Material->GetExpressionCollection().AddExpression(Zero);
		auto Input = [Switch, SwitchClass](const TCHAR* Name) -> FExpressionInput*
		{
			const FStructProperty* Prop = FindFProperty<FStructProperty>(SwitchClass, Name);
			return Prop ? Prop->ContainerPtrToValuePtr<FExpressionInput>(Switch) : nullptr;
		};
		FExpressionInput* Default = Input(TEXT("Default"));
		FExpressionInput* Shadow = Input(TEXT("Shadow"));
		if (Default && Shadow)
		{
			Default->Connect(0, Expression);
			Shadow->Connect(0, Zero);
			Source = Switch;
		}
	}
	Material->GetEditorOnlyData()->WorldPositionOffset.Connect(0, Source);
	Material->PostEditChange();
	return true;
#else
	return false;
#endif
}

// ----------------------------------------------------------------------------
// Bevelled prop primitives
// ----------------------------------------------------------------------------

#if WITH_EDITOR
namespace BevelGeo
{
	/** Triangle soup with per-corner normals and UVs. */
	struct FSoup
	{
		TArray<FVector3f> Pos;
		TArray<FVector3f> Nrm;
		TArray<FVector2f> Uv;

		void Tri(FVector3f A, FVector3f B, FVector3f Cc, FVector3f NA, FVector3f NB, FVector3f NC, FVector2f UA, FVector2f UB, FVector2f UC)
		{
			// Same front-face rule as the procedural meshes in this project: (B-A)x(C-A) points away from the outside.
			if (FVector3f::DotProduct(FVector3f::CrossProduct(B - A, Cc - A), NA + NB + NC) > 0.0f)
			{
				Swap(B, Cc);
				Swap(NB, NC);
				Swap(UB, UC);
			}
			Pos.Append({ A, B, Cc });
			Nrm.Append({ NA, NB, NC });
			Uv.Append({ UA, UB, UC });
		}

		/** Planar convex quad, corners in perimeter order. */
		void Quad(const FVector3f P[4], const FVector3f Nn[4], const FVector2f T[4])
		{
			Tri(P[0], P[1], P[2], Nn[0], Nn[1], Nn[2], T[0], T[1], T[2]);
			Tri(P[0], P[2], P[3], Nn[0], Nn[2], Nn[3], T[0], T[2], T[3]);
		}

		void Fill(FMeshDescription& Desc) const
		{
			FStaticMeshAttributes Attr(Desc);
			Attr.Register();
			TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
			TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
			TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
			UVs.SetNumChannels(1);
			const FPolygonGroupID Group = Desc.CreatePolygonGroup();
			Attr.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Surface");
			for (int32 t = 0; t + 2 < Pos.Num(); t += 3)
			{
				FVertexInstanceID Corners[3];
				for (int32 k = 0; k < 3; ++k)
				{
					const FVertexID V = Desc.CreateVertex();
					Positions[V] = Pos[t + k];
					const FVertexInstanceID I = Desc.CreateVertexInstance(V);
					Normals[I] = Nrm[t + k];
					UVs.Set(I, 0, Uv[t + k]);
					Corners[k] = I;
				}
				Desc.CreateTriangle(Group, MakeArrayView(Corners, 3));
			}
		}
	};

	FVector3f Axes(int32 Axis, float OnAxis, float U, float W)
	{
		FVector3f P(0.0f);
		P[Axis] = OnAxis;
		P[(Axis + 1) % 3] = U;
		P[(Axis + 2) % 3] = W;
		return P;
	}

	/** 100 cm cube, centred, every edge chamfered by Cham (flat facets: 6 faces, 12 edge strips, 8 corner tris). */
	void Cube(FSoup& M, float Half, float Cham)
	{
		const float In = Half - Cham;
		auto FaceUv = [Half](float U, float W) { return FVector2f(0.5f + 0.5f * U / Half, 0.5f - 0.5f * W / Half); };
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			for (const float S : { -1.0f, 1.0f })
			{
				const FVector3f Nf = Axes(Axis, S, 0.0f, 0.0f);
				const FVector3f P[4] = { Axes(Axis, S * Half, -In, -In), Axes(Axis, S * Half, In, -In), Axes(Axis, S * Half, In, In), Axes(Axis, S * Half, -In, In) };
				const FVector3f Nn[4] = { Nf, Nf, Nf, Nf };
				const FVector2f T[4] = { FaceUv(-In, -In), FaceUv(In, -In), FaceUv(In, In), FaceUv(-In, In) };
				M.Quad(P, Nn, T);
			}
		}
		for (int32 A = 0; A < 3; ++A)
		{
			const int32 B = (A + 1) % 3;
			const int32 W = (A + 2) % 3;
			for (const float Sa : { -1.0f, 1.0f })
			{
				for (const float Sb : { -1.0f, 1.0f })
				{
					FVector3f P[4];
					for (FVector3f& Q : P)
					{
						Q = FVector3f(0.0f);
					}
					P[0][A] = Sa * Half; P[0][B] = Sb * In; P[0][W] = -In;
					P[1] = P[0]; P[1][W] = In;
					P[2][A] = Sa * In; P[2][B] = Sb * Half; P[2][W] = In;
					P[3] = P[2]; P[3][W] = -In;
					FVector3f Ne(0.0f);
					Ne[A] = Sa;
					Ne[B] = Sb;
					Ne.Normalize();
					const FVector3f Nn[4] = { Ne, Ne, Ne, Ne };
					const FVector2f T[4] = { FaceUv(P[0][B], P[0][W]), FaceUv(P[1][B], P[1][W]), FaceUv(P[2][B], P[2][W]), FaceUv(P[3][B], P[3][W]) };
					M.Quad(P, Nn, T);
				}
			}
		}
		for (const float Sx : { -1.0f, 1.0f })
		{
			for (const float Sy : { -1.0f, 1.0f })
			{
				for (const float Sz : { -1.0f, 1.0f })
				{
					const FVector3f Nc = FVector3f(Sx, Sy, Sz).GetSafeNormal();
					M.Tri(FVector3f(Sx * Half, Sy * In, Sz * In), FVector3f(Sx * In, Sy * Half, Sz * In), FVector3f(Sx * In, Sy * In, Sz * Half),
						Nc, Nc, Nc, FaceUv(Sy * In, Sz * In), FaceUv(Sy * Half, Sz * In), FaceUv(Sy * In, Sz * Half));
				}
			}
		}
	}

	/** 100 cm cylinder along Z, centred, both rims chamfered; smooth sides, flat caps. */
	void Cylinder(FSoup& M, float Radius, float Half, float Cham, int32 Sides)
	{
		const float Zt = Half - Cham;
		const FVector3f Up(0.0f, 0.0f, 1.0f);
		auto CapUv = [Radius](const FVector3f& P) { return FVector2f(0.5f + 0.5f * P.X / Radius, 0.5f - 0.5f * P.Y / Radius); };
		for (int32 i = 0; i < Sides; ++i)
		{
			const float A0 = 2.0f * PI * i / Sides;
			const float A1 = 2.0f * PI * (i + 1) / Sides;
			const FVector3f D0(FMath::Cos(A0), FMath::Sin(A0), 0.0f);
			const FVector3f D1(FMath::Cos(A1), FMath::Sin(A1), 0.0f);
			const float U0 = static_cast<float>(i) / Sides;
			const float U1 = static_cast<float>(i + 1) / Sides;
			auto V = [Half](float Z) { return 0.5f - 0.5f * Z / Half; };
			{
				const FVector3f P[4] = { D0 * Radius - Up * Zt, D1 * Radius - Up * Zt, D1 * Radius + Up * Zt, D0 * Radius + Up * Zt };
				const FVector3f Nn[4] = { D0, D1, D1, D0 };
				const FVector2f T[4] = { FVector2f(U0, V(-Zt)), FVector2f(U1, V(-Zt)), FVector2f(U1, V(Zt)), FVector2f(U0, V(Zt)) };
				M.Quad(P, Nn, T);
			}
			for (const float S : { -1.0f, 1.0f })
			{
				const FVector3f Rim0 = (D0 + Up * S).GetSafeNormal();
				const FVector3f Rim1 = (D1 + Up * S).GetSafeNormal();
				const FVector3f P[4] = { D0 * Radius + Up * (S * Zt), D1 * Radius + Up * (S * Zt), D1 * (Radius - Cham) + Up * (S * Half), D0 * (Radius - Cham) + Up * (S * Half) };
				const FVector3f Nn[4] = { Rim0, Rim1, Rim1, Rim0 };
				const FVector2f T[4] = { FVector2f(U0, V(S * Zt)), FVector2f(U1, V(S * Zt)), FVector2f(U1, V(S * Half)), FVector2f(U0, V(S * Half)) };
				M.Quad(P, Nn, T);
				const FVector3f Centre = Up * (S * Half);
				const FVector3f E0 = D0 * (Radius - Cham) + Centre;
				const FVector3f E1 = D1 * (Radius - Cham) + Centre;
				const FVector3f Nf = Up * S;
				M.Tri(Centre, E0, E1, Nf, Nf, Nf, CapUv(Centre), CapUv(E0), CapUv(E1));
			}
		}
	}

	UStaticMesh* Save(const FString& Name, const FSoup& Geo, TFunctionRef<void(UBodySetup&)> AddCollision)
	{
		const FString PackageName = TEXT("/Game/MarsSurvival/Meshes/") + Name;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(PackageName + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UPackage* Package = Mesh ? Mesh->GetOutermost() : CreatePackage(*PackageName);
		if (!Package)
		{
			return nullptr;
		}
		if (!Mesh)
		{
			Mesh = NewObject<UStaticMesh>(Package, FName(*Name), RF_Public | RF_Standalone | RF_Transactional);
		}
		Mesh->PreEditChange(nullptr);
		Mesh->GetStaticMaterials().Reset();
		Mesh->GetStaticMaterials().Add(FStaticMaterial(UMaterial::GetDefaultMaterial(MD_Surface), TEXT("Surface"), TEXT("Surface")));
		Mesh->SetNumSourceModels(1);
		FStaticMeshSourceModel& SourceModel = Mesh->GetSourceModel(0);
		SourceModel.BuildSettings.bRecomputeNormals = false;
		SourceModel.BuildSettings.bRecomputeTangents = true;
		SourceModel.BuildSettings.bGenerateLightmapUVs = false;
		SourceModel.BuildSettings.bRemoveDegenerates = true;
		FMeshDescription* Desc = Mesh->CreateMeshDescription(0);
		if (!Desc)
		{
			return nullptr;
		}
		Geo.Fill(*Desc);
		Mesh->CommitMeshDescription(0);
		Mesh->CreateBodySetup();
		if (UBodySetup* BodySetup = Mesh->GetBodySetup())
		{
			BodySetup->RemoveSimpleCollision();
			AddCollision(*BodySetup);
			BodySetup->CollisionTraceFlag = CTF_UseDefault;
			BodySetup->InvalidatePhysicsData();
			BodySetup->CreatePhysicsMeshes();
		}
		Mesh->Build(true);
		Mesh->PostEditChange();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Mesh, *File, Args))
		{
			UE_LOG(LogMarsSurvival, Warning, TEXT("Bevel shapes: could not save %s"), *File);
			return nullptr;
		}
		UE_LOG(LogMarsSurvival, Display, TEXT("Bevel shapes: %s (%d triangles)"), *PackageName, Geo.Pos.Num() / 3);
		return Mesh;
	}
}
#endif

bool UMarsEditorScriptLibrary::BuildBevelShapes()
{
#if WITH_EDITOR
	// The chamfer is 3.5 % of the side: on a 60 cm console that is a 2 cm bevel, on a 4 cm bracket 1.4 mm.
	BevelGeo::FSoup CubeSoup;
	BevelGeo::Cube(CubeSoup, 50.0f, 3.5f);
	const bool bCube = BevelGeo::Save(TEXT("SM_BevelCube"), CubeSoup, [](UBodySetup& Body)
	{
		Body.AggGeom.BoxElems.Add(FKBoxElem(100.0f));
	}) != nullptr;

	const int32 Sides = 24;
	BevelGeo::FSoup CylSoup;
	BevelGeo::Cylinder(CylSoup, 50.0f, 50.0f, 3.5f, Sides);
	const bool bCylinder = BevelGeo::Save(TEXT("SM_BevelCylinder"), CylSoup, [Sides](UBodySetup& Body)
	{
		FKConvexElem Hull;
		for (int32 i = 0; i < Sides; ++i)
		{
			const float A = 2.0f * PI * i / Sides;
			for (const float Z : { -50.0f, 50.0f })
			{
				Hull.VertexData.Add(FVector(50.0f * FMath::Cos(A), 50.0f * FMath::Sin(A), Z));
			}
		}
		Hull.UpdateElemBox();
		Body.AggGeom.ConvexElems.Add(Hull);
	}) != nullptr;
	return bCube && bCylinder;
#else
	return false;
#endif
}
