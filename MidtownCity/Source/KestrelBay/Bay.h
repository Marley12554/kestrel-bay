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

// A vehicle Blueprint is the actor the player and AI actually possess.
// Mesh data contains the trim, glass, hinges, wheels and the reduced body.
UCLASS(Blueprintable)
class AMidtownVehicle : public AActor
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet") int32 ModelId=0;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet") FString MeshSource;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet") FString VehicleName;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet") TObjectPtr<UMaterialInterface> BodyMaterial;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet") TObjectPtr<UMaterialInterface> GlassMaterial;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") float MassKg=1650;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") float FrontWeight=.48f;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") FVector CenterOffset=FVector::ZeroVector;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") FVector CollisionExtent=FVector(234,92,39);
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") float WheelRadius=34.5f;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") float Wheelbase=287.5f;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") float WheelTrack=159.6f;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") float FrontAxle=149.2f;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") float SpringRate=205;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Physics") float DamperRate=23;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Power") float PeakTorque=445;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Power") float FinalDrive=9;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Power") float TopMph=130;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Power") float SteeringLimit=34;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Power") float AudioGain=1;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Cabin") FVector CameraOffset=FVector::ZeroVector;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Cabin") FVector DriverSeat=FVector::ZeroVector;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Cabin") FVector PassengerSeat=FVector::ZeroVector;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Cabin") TArray<FVector> Pivots;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Cabin") TArray<FVector> LampSockets;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Fleet|Cabin") float DoorDegrees=64;
    UFUNCTION(BlueprintCallable,Category="Fleet") void ApplyFleetDefaults(int32 Slot);
};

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
    UPROPERTY() TArray<TSubclassOf<AMidtownVehicle>> VehicleClasses;
    UPROPERTY() TObjectPtr<UMaterialInterface> FleetFinish;
    UPROPERTY() TObjectPtr<UMaterialInterface> FleetGlass;
    UPROPERTY() TObjectPtr<UMaterialInterface> ScanFinish;
    UPROPERTY() TObjectPtr<UMaterialInterface> FleetSpray;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Spindrift;
    UPROPERTY() TObjectPtr<class USceneCaptureComponent2D> RearCamera;
    UPROPERTY() TObjectPtr<class UTextureRenderTarget2D> RearImage;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RearMaterial;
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
    void Interact();
    void Transition(double Dt);
    bool FindExit(int Side,FVector& Destination);
    int32 Transfer=0,EntrySide=0;
    double TransferTime=0.,TransferDuration=1.;
    bool ChangeDriver=false,AccessoryCombo=false;
    FVector EntryFoot{},StartEye{},EndEye{};
    FRotator StartAim{};
    bool Transferring()const{return Transfer!=0;}
    void Drive(float Dt,double Gas,double Turn,bool Brake);
    void Visit();
    void TestFrame();
    bool Driving=false, Free=false, MapOpen=false, AmbientOcclusion=true, Help=false;
    bool UsingGamepad=false, WaitForPedals=false;
    bool Testing=false, Lights=true, Braking=false;
    void CarLights(bool Brake);
    int32 Room=0, View=0, Height=0, Step=-1, TestStep=0, Contacts=0;
    static constexpr double RestPitch=-12.;
    double Speed=0, Clock=0, Steer=0, Spin=0, LookSensitivity=.32, Orbit=0, Pitch=RestPitch;
    FVector2D StickView=FVector2D::ZeroVector;
    double ReturnTime=0.;
    void CenterView();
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
