#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Bay.generated.h"

class UBoxComponent;
class UProceduralMeshComponent;
class USpotLightComponent;
class UMaterialInstanceDynamic;

struct FMidtownPedestrian {
    FVector From,To,Position;
    FVector SideStep=FVector::ZeroVector;
    int32 Crossing;
    float Pace,Delay,Phase;
    bool Moving;
    FVector HomeA{},HomeB{},Impact{},FallDir{},Stand{};
    int32 HomeGroup=0;
    bool Roaming=false;
    float Reaction=0,Cooldown=0,Injury=0;
    bool Stained=false;
};

UCLASS()
class ABayMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ABayMode();
    virtual void InitGame(const FString& MapName,const FString& Options,FString& Error) override;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Surface;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PoolFinish;
    UPROPERTY() TObjectPtr<class UTexture2D> DropMask;
    int32 ActivePools=0;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Facade;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PanoramicGlass;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> CoupePaint;
    UPROPERTY() TObjectPtr<class AExponentialHeightFog> Mist;
    UPROPERTY() TObjectPtr<class ADirectionalLight> Sun;
    UPROPERTY() TObjectPtr<class ASkyLight> Sky;
    UPROPERTY() TObjectPtr<AActor> Car;
    UPROPERTY() TObjectPtr<UBoxComponent> Body;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> Wheels;
    UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Lamps;
    UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Headlights;
    UPROPERTY() TArray<TObjectPtr<class UPointLightComponent>> Tails;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> StreetActors;
    TArray<FMidtownPedestrian> People;
    TSharedPtr<struct FCityAtlas> Atlas;
    UPROPERTY() TObjectPtr<class UTexture2D> Chart;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> Joints;
    FVector LastTrafficCar=FVector::ZeroVector;
    UFUNCTION() void CrashContact(UPrimitiveComponent* Part,AActor* Other,UPrimitiveComponent* OtherPart,FVector Impulse,const FHitResult& Hit);
    bool DebugImpacts=false;
    void AnimateImpact(FMidtownPedestrian& Ped,int32 Index,float Dt);
    TArray<FVector> CabPath;
    double CabLength=0, StopLine=0, YieldLine=0, CabAt=0, CabSpeed=0, Cycle=23.;
    void Traffic(FVector Player,float Dt);
    // Ground-floor edges in world centimetres. Only nearby barriers need physics bodies.
    struct FWall { FVector A, B; };
    TArray<FWall> Walls;
    TMap<FIntPoint,TArray<int32>> WallCells;
    UPROPERTY() TArray<TObjectPtr<UBoxComponent>> Barriers;
    FIntPoint ActiveCell=FIntPoint(MAX_int32,MAX_int32);
    void AddWall(FVector A,FVector B);
    bool LoadFootprints();
    void RefreshBarriers(const FVector& Location);
    bool Raining=true, Night=true, Ready=false;
    void Atmosphere();
    void InstallAtmosphere();
    void UpdateRoad(float Dt, FVector Eye, bool Driving, bool Exterior);
    void SimulateWater(float Dt, FVector Focus, bool Driving);
    UPROPERTY() TObjectPtr<class UTextureCube> NightSky;
    UPROPERTY() TObjectPtr<class UTextureCube> DaySky;
    void ReflectRoad(const FMinimalViewInfo& View);
    UPROPERTY() TObjectPtr<class USceneCaptureComponent2D> Mirror;
    UPROPERTY() TObjectPtr<class UTextureRenderTarget2D> RoadImage;
    UPROPERTY() TObjectPtr<class UVolumetricCloudComponent> Clouds;
    UPROPERTY() TObjectPtr<class UTexture2D> WaveMap;
    TArray<float> Water, Flow, Scratch;
    FIntPoint WaterOrigin=FIntPoint(MAX_int32,MAX_int32);
    FRandomStream Rainfall{324195};
    float WaterTime=0;
    bool PlanarEnabled=true, HardwareGI=false;
};

UCLASS()
class ABayWalker : public ACharacter
{
    GENERATED_BODY()
public:
    ABayWalker();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void CalcCamera(float DeltaTime,FMinimalViewInfo& Out) override;
    UPROPERTY() TObjectPtr<ABayMode> City;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> RainMesh;
    TArray<FVector> Drops, RainVertices;
    TArray<FColor> RainColors;
    void UpdateRain(float Dt);
    void ResetAt(bool Race);
    void EnterCar();
    void LeaveCar();
    void Drive(float Dt,int Gas,int Turn,bool Brake);
    void Visit();
    void TestFrame();
    bool Driving=false, Free=false, MapOpen=false, AmbientOcclusion=true, Help=false;
    bool Testing=false, Lights=true, Braking=false;
    void CarLights(bool Brake);
    int32 Room=0, View=0, Height=0, Step=-1, TestStep=0, Contacts=0;
    double Speed=0, Clock=0, Steer=0, Spin=0, LookSensitivity=.32, Orbit=0, Pitch=-12;
    void UpdateChase(double Dt);
    void SetSpeedRamp(bool Enabled);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    FVector ChaseFocus=FVector::ZeroVector;
    double ChaseYaw=0, SpeedBlend=0, FovKick=0, CameraTime=0, PrevSpeed=0, ImpactShake=0;
    double RampBlend=0, PreviousDilation=1;
    bool CameraReset=true, RampActive=false, ShakeEnabled=true;
    FVector ReturnPoint{};
    FVector LastCarPosition{};
    FQuat LastCarRotation=FQuat::Identity;
    void GuardWalls();
    void ImpactTest(FVector StartPoint, float Yaw, double InitialSpeed);
};

UCLASS()
class ABayHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
