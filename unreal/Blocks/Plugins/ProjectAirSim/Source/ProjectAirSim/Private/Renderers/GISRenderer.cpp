// Copyright (C) Microsoft Corporation.  
// Copyright (C) 2025 IAMAI CONSULTING CORP
//
// MIT License. All rights reserved.

#include "GISRenderer.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Constant.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "UObject/Object.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectIterator.h"
#include "UnrealLogger.h"
#include "bing_maps_utils.hpp"
#include "core_sim/math_utils.hpp"
#include "gltf_data_provider.hpp"

// Includes for filesystem
#include <filesystem>
#include <fstream>

#include "core_sim/log_level.hpp"

// Custom file reader that loads a specific file directly by its full path
class DirectGLBFileReader : public mrrs::FileReaderInterface {
 public:
  DirectGLBFileReader(const std::string& fullFilePath) 
      : filePath_(fullFilePath) {}
  
  std::string ReadFile(const std::string& FileName) const override {
    // Ignore the FileName parameter and use our stored path instead
    std::ifstream file(filePath_, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
      return "";
    }
    
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    
    std::string buffer(size, '\0');
    if (!file.read(&buffer[0], size)) {
      return "";
    }
    
    return buffer;
  }
  
 private:
  std::string filePath_;
};

AGISRenderer::AGISRenderer()
    : SimServer(nullptr),
      AltitudeOffset(0.f) {
  PrimaryActorTick.bCanEverTick = true;
}

AGISRenderer::~AGISRenderer() {
}

// Called when the game starts or when spawned
void AGISRenderer::BeginPlay() { 
  Super::BeginPlay(); 
}

void AGISRenderer::Init(
    std::shared_ptr<microsoft::projectairsim::SimServer> InSimServer,
    const FString& InputMeshDir,
    const microsoft::projectairsim::GeoPoint& GeoPoint,
    float AltitudeOffsetInMeters) {
  SimServer = InSimServer;
  MeshDir = InputMeshDir;

  AltitudeOffset = AltitudeOffsetInMeters * 100;  // UE cm

  if (!FPaths::DirectoryExists(MeshDir)) {
    UnrealLogger::Log(microsoft::projectairsim::LogLevel::kError,
                      TEXT("[GISRenderer] Mesh directory '%s' not found."),
                      *MeshDir);
    return;
  }

  UnrealLogger::Log(microsoft::projectairsim::LogLevel::kTrace,
                    TEXT("[GISRenderer] Loading meshes from directory: '%s'"),
                    *MeshDir);

  // Load all meshes from the directory
  LoadAllMeshes(MeshDir);
}

UTexture2D* AGISRenderer::ConvertTextureToUnrealTexture(
    const mrrs::TexutureData& TextureData) {
  if (TextureData.width <= 0 || TextureData.height <= 0 ||
      TextureData.buffer.empty()) {
    return nullptr;
  }

  UTexture2D* Texture = UTexture2D::CreateTransient(
      TextureData.width, TextureData.height, EPixelFormat::PF_R8G8B8A8);
  FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];

  void* MipData = Mip.BulkData.Lock(LOCK_READ_WRITE);
  FMemory::Memcpy(MipData, TextureData.buffer.data(),
                  TextureData.buffer.size());
  Mip.BulkData.Unlock();

#undef UpdateResource
  Texture->UpdateResource();
#ifdef UNICODE
#define UpdateResource UpdateResourceW
#else
#define UpdateResource UpdateResourceA
#endif  // !UNICODE

  return Texture;
}

void AGISRenderer::ConvertMeshToUnrealDataLocal(const mrrs::MeshData& Mesh,
                                                TArray<FVector>* OutVertices,
                                                TArray<int32>* OutTriangles,
                                                TArray<FVector2D>* OutUV0) {
  // Vertices are in local coordinates - convert to Unreal coordinate system
  // Assuming input is in meters, convert to Unreal's centimeters
  for (uint64_t Idx = 0; Idx < Mesh.vertices.size(); ++Idx) {
    const float LocalX = Mesh.vertices[Idx].x();
    const float LocalY = Mesh.vertices[Idx].y();
    const float LocalZ = Mesh.vertices[Idx].z();

    // Convert from meters to centimeters
    // Standard GLB coordinate system: X=right, Y=up, Z=forward
    // Unreal coordinate system: X=forward, Y=right, Z=up
    // So we need to remap: GLB_X -> UE_Y, GLB_Y -> UE_Z, GLB_Z -> UE_X
    const float UeX = LocalZ * 100;  // Forward (from GLB Z)
    const float UeY = LocalX * 100;  // Right (from GLB X)
    const float UeZ = LocalY * 100;  // Up (from GLB Y)
    
    OutVertices->Add(FVector(UeX, UeY, UeZ));

    if (Idx < Mesh.uvs.size()) {
      const float U = Mesh.uvs[Idx].x();
      const float V = Mesh.uvs[Idx].y();
      OutUV0->Add(FVector2D(U, V));
    } else {
      OutUV0->Add(FVector2D(0, 0));
    }
  }

  for (uint64_t Idx = 0; Idx < Mesh.triangle_indices.size(); ++Idx) {
    OutTriangles->Add(Mesh.triangle_indices[Idx]);
  }
}

AProcMeshActor* AGISRenderer::RenderMesh(
    const FString& MeshName,
    const mrrs::MeshData* MeshData,
    float SpawnOffsetZ) {
  FActorSpawnParameters ProcMeshActorSpawnInfo;
  ProcMeshActorSpawnInfo.SpawnCollisionHandlingOverride =
      ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

  FVector SpawnLocation(0, 0, SpawnOffsetZ);
  FRotator SpawnRotation(0, 0, 0);

  auto ProcMesh = GetWorld()->SpawnActor<AProcMeshActor>(
      FVector::ZeroVector, FRotator::ZeroRotator, ProcMeshActorSpawnInfo);

  FTransform transform(SpawnRotation, SpawnLocation);
  ProcMesh->Init(1, transform, std::vector<float>({1, 1, 1}), false);

  TArray<FVector> Vertices;
  TArray<int32> Triangles;
  TArray<FVector2D> UV0;
  TArray<FVector> Normals;
  TArray<FProcMeshTangent> Tangents;
  ConvertMeshToUnrealDataLocal(*MeshData, &Vertices, &Triangles, &UV0);

  // Set color values for mesh materials
  const FLinearColor BaseColor(1.0f, 1.0f, 1.0f, 1.0f);
  const FLinearColor EmissiveColor(0.0f, 0.0f, 0.0f, 0.0f);
  const float MetallicFactor = 0.0f;
  const float RoughnessFactor = 1.0f;
  const float SpecularFactor = 0.5f;

  UTexture2D* BaseColorTexture =
      ConvertTextureToUnrealTexture(MeshData->texture);

  ProcMesh->UpdateMesh(0, Vertices, Triangles, UV0, Normals, Tangents,
                       BaseColor, EmissiveColor, MetallicFactor,
                       RoughnessFactor, SpecularFactor, BaseColorTexture);
  
  UnrealLogger::Log(microsoft::projectairsim::LogLevel::kTrace,
                    TEXT("[GISRenderer] Rendered mesh: '%s' with %d vertices"),
                    *MeshName, Vertices.Num());
  
  return ProcMesh;
}

void AGISRenderer::LoadAllMeshes(const FString& MeshDirectory) {
  std::string MeshDirStdString = std::string(TCHAR_TO_UTF8(*MeshDirectory));
  
  int LoadedCount = 0;
  int FailedCount = 0;
  
  // Iterate through all GLB files in the directory
  for (const auto& file : std::filesystem::directory_iterator(MeshDirStdString)) {
    if (!file.is_regular_file()) continue;
    
    auto filePath = file.path();
    auto extension = filePath.extension().string();
    
    // Only process .glb files
    if (extension != ".glb" && extension != ".GLB") continue;
    
    std::string filename = filePath.filename().string();
    std::string filenameWithoutExt = filePath.stem().string();
    std::string fullPath = filePath.string();
    
    UnrealLogger::Log(microsoft::projectairsim::LogLevel::kTrace,
                      TEXT("[GISRenderer] Loading mesh file: '%s'"),
                      *FString(filename.c_str()));
    
    try {
      // Create a file reader that points directly to this specific GLB file
      auto LocalFileReader = std::make_unique<DirectGLBFileReader>(fullPath);
      auto LocalMeshProvider = std::make_unique<mrrs::GLTFDataProvider>(std::move(LocalFileReader));
      
      // Create a dummy tile key - the DirectGLBFileReader will ignore it
      mrrs::TileKey dummyKey(0, 0, 0);
      
      // Load the mesh data
      auto MeshData = LocalMeshProvider->GetTileMeshData(dummyKey);
      
      UnrealLogger::Log(microsoft::projectairsim::LogLevel::kTrace,
                        TEXT("[GISRenderer] Loaded mesh data: %d vertices, %d triangles"),
                        (int)MeshData.vertices.size(), 
                        (int)MeshData.triangle_indices.size() / 3);
      
      if (MeshData.vertices.size() > 0) {
        AProcMeshActor* ProcMesh = RenderMesh(
            FString(filenameWithoutExt.c_str()), 
            &MeshData, 
            AltitudeOffset);
        
        MeshActors[filename] = ProcMesh;
        LoadedCount++;
        
        UnrealLogger::Log(microsoft::projectairsim::LogLevel::kTrace,
                          TEXT("[GISRenderer] Successfully loaded and rendered mesh '%s'"),
                          *FString(filename.c_str()));
      } else {
        FailedCount++;
        UnrealLogger::Log(microsoft::projectairsim::LogLevel::kWarning,
                          TEXT("[GISRenderer] Mesh file '%s' has no vertices - GLB may be empty or malformed"),
                          *FString(filename.c_str()));
      }
    } catch (const std::exception& e) {
      FailedCount++;
      UnrealLogger::Log(microsoft::projectairsim::LogLevel::kError,
                        TEXT("[GISRenderer] Failed to load mesh '%s': %s"),
                        *FString(filename.c_str()),
                        *FString(e.what()));
    }
  }
  
  UnrealLogger::Log(microsoft::projectairsim::LogLevel::kTrace,
                    TEXT("[GISRenderer] Mesh loading complete: %d succeeded, %d failed"),
                    LoadedCount, FailedCount);
}

// Called every frame
void AGISRenderer::Tick(float DeltaTime) {
  Super::Tick(DeltaTime);
  // No dynamic tile loading/unloading - all meshes loaded at initialization
}

void AGISRenderer::UnloadAllProcMeshActors() {
  for (auto& MeshPair : MeshActors) {
    MeshPair.second->Destroy();
  }
  MeshActors.clear();
}

std::string UnrealFileSystemReader::ReadFile(
    const std::string& FileName) const {
  auto FilePath = FPaths::ProjectContentDir() + Constant::GltfTilesToPakPath +
                  "/" + FString(FileName.c_str());

  TArray<uint8> OutBytes;
  if (FFileHelper::LoadFileToArray(OutBytes, *FilePath, FILEREAD_Silent)) {
    return std::string(OutBytes.GetData(), OutBytes.GetData() + OutBytes.Num());
  } else {
    return "";
  }
}