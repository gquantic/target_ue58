#include "TerrainGenerator.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"

ATerrainGenerator::ATerrainGenerator()
{
    bIsEditorOnlyActor = true;
}

void ATerrainGenerator::GenerateHeightmap()
{
#if WITH_EDITOR
    // V1: 16 components per axis, two 127-quad sections each, XY 200, Z 200.
    constexpr int32 Size = 4065;
    FRandomStream Random(Seed);
    FVector2D Offsets[8];
    for (FVector2D& Offset : Offsets)
    {
        Offset.X = Random.FRand() * 250;
        Offset.Y = Random.FRand() * 250;
    }

    TArray<uint16> Heights;
    Heights.SetNumUninitialized(Size * Size);
    const float Spacing = FMath::Max(400.f, MountainSpacingMeters);
    for (int32 Y = 0; Y < Size; ++Y)
    {
        for (int32 X = 0; X < Size; ++X)
        {
            const FVector2D P(X * 2, Y * 2);
            auto Noise = [&](int32 Layer, float Wavelength)
            {
                return FMath::PerlinNoise2D(P / Wavelength + Offsets[Layer]);
            };

            const float Region = Noise(0, Spacing) + 0.22f * Noise(1, Spacing * 0.35f);
            const float Hills = FMath::SmoothStep(PlainThreshold - 0.25f, PlainThreshold, Region);
            const float Mountains = FMath::SmoothStep(PlainThreshold, PlainThreshold + 0.45f, Region);
            const float Ridge = 1.f - FMath::Abs(Noise(2, 420));
            const float Peaks = 0.28f + 0.62f * Ridge * Ridge + 0.10f * Noise(3, 95);
            const float Meters = 5.f * Noise(4, 600) + 0.6f * Noise(5, 85)
                + Hills * HillHeightMeters * (0.8f * Noise(6, 250) + 0.2f * Noise(7, 75))
                + Mountains * MountainHeightMeters * Peaks;
            // Landscape encodes 128 units per local cm before actor scaling.
            Heights[Y * Size + X] = FMath::Clamp(FMath::RoundToInt(32768.f + Meters * 64.f), 0, 65535);
        }
    }

    const FString Folder = FPaths::ProjectSavedDir() / TEXT("Heightmaps");
    IFileManager::Get().MakeDirectory(*Folder, true);
    const FString Path = Folder / FString::Printf(TEXT("Terrain_v1_%d_%s.r16"), Seed, *FGuid::NewGuid().ToString());
    const TArrayView<const uint8> Bytes(reinterpret_cast<const uint8*>(Heights.GetData()), Heights.Num() * sizeof(uint16));
    const bool bSaved = FFileHelper::SaveArrayToFile(Bytes, *Path);
    FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(
        FString(bSaved ? TEXT("Saved heightmap\n") : TEXT("Could not save heightmap\n")) + FPaths::ConvertRelativePathToFull(Path)));
#endif
}
