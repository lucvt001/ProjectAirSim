// Copyright (C) Microsoft Corporation.  
// Copyright (C) 2025 IAMAI CONSULTING CORP
//
// MIT License. All rights reserved.
#pragma once

#include <future>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <memory>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProcMeshActor.h"
#include "core_sim/earth_utils.hpp"
#include "core_sim/geodetic_converter.hpp"
#include "gltf_data_provider.hpp"
#include "mesh.hpp"
#include "mesh_data_provider.hpp"
#include "simserver.hpp"

// comment so that generated.h is always the last include file with clang-format
#include "GISRenderer.generated.h"

namespace mrrs = microsoft::projectairsim::rendering::scene;

class UProceduralMeshComponent;

class UnrealFileSystemReader : public mrrs::FileReaderInterface {
 public:
  UnrealFileSystemReader() {}
  std::string ReadFile(const std::string& FileName) const override;
};

UCLASS()
class AGISRenderer : public AActor {
  GENERATED_BODY()

 public:
  // Sets default values for this actor's properties
  AGISRenderer();

  ~AGISRenderer();

 protected:
  // Called when the game starts or when spawned
  void BeginPlay() override;

 public:
  // Called every frame
  void Tick(float DeltaTime) override;

  void UnloadAllProcMeshActors();

  void Init(std::shared_ptr<microsoft::projectairsim::SimServer> InSimServer,
            const FString& InputMeshDir,
            const microsoft::projectairsim::GeoPoint& GeoPoint,
            float AltitudeOffsetInMeters);

  // Check if all meshes have finished loading
  bool IsLoadingComplete() const { return bLoadingComplete; }

  // Get the number of meshes that were successfully loaded
  int32 GetLoadedMeshCount() const { return LoadedMeshCount; }

 private:
  UTexture2D* ConvertTextureToUnrealTexture(
      const mrrs::TexutureData& TextureData);

  void ConvertMeshToUnrealDataLocal(const mrrs::MeshData& Mesh,
                                     TArray<FVector>* OutVertices,
                                     TArray<int32>* OutTriangles,
                                     TArray<FVector2D>* OutUV0);

  AProcMeshActor* RenderMesh(const FString& MeshName,
                             const mrrs::MeshData* MeshData,
                             float SpawnOffsetZ = 0.f);

  void LoadAllMeshes(const FString& MeshDir);

  std::shared_ptr<microsoft::projectairsim::SimServer> SimServer;
  FString MeshDir;
  float AltitudeOffset;
  
  // Store loaded mesh actors by filename
  std::unordered_map<std::string, AProcMeshActor*> MeshActors;

  // Loading status
  bool bLoadingComplete = false;
  int32 LoadedMeshCount = 0;
};
