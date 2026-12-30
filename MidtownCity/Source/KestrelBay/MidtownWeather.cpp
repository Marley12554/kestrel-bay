#include "Bay.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/SkyLight.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHI.h"

namespace Storm {
    constexpr int32 Size=192;
    constexpr int32 Area=Size*Size;
    constexpr float Cell=10.f;  // centimetres, centred on the active street view
    constexpr float Step=1.f/90.f;
}

void ABayMode::InstallAtmosphere(){
    auto* Light=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Light->ContactShadowLengthInWS=true;
    Light->ContactShadowLength=68.f;
    Light->ContactShadowCastingIntensity=.84f;
    Light->bCastCloudShadows=true;
    Light->CloudShadowStrength=.67f;
    Light->CloudShadowExtent=4.f;
    Light->CloudShadowMapResolutionScale=1.f;
    Light->CloudShadowRaySampleCountScale=.68f;
    Light->SetCastVolumetricShadow(true);
    Light->MarkRenderStateDirty();

    DaySky=LoadObject<UTextureCube>(nullptr,TEXT("/Game/Midtown/MidtownDay.MidtownDay"));
    NightSky=LoadObject<UTextureCube>(nullptr,TEXT("/Game/Midtown/MidtownNight.MidtownNight"));
    if(DaySky&&NightSky){
        auto* Dome=Sky->GetLightComponent();
        Dome->SourceType=SLS_SpecifiedCubemap;
        Dome->CubemapResolution=256;
        Dome->MarkRenderStateDirty();
    }
    auto* CloudActor=GetWorld()->SpawnActor<AVolumetricCloud>();
    Clouds=CloudActor->FindComponentByClass<UVolumetricCloudComponent>();
    auto* CloudMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
    if(Clouds&&CloudMaterial){
        Clouds->SetMobility(EComponentMobility::Movable);
        Clouds->SetMaterial(CloudMaterial);
        Clouds->SetLayerBottomAltitude(1.18f);
        Clouds->SetLayerHeight(2.6f);
        Clouds->SetTracingMaxDistance(38.f);
        Clouds->SetViewSampleCountScale(1.1f);
        Clouds->SetShadowViewSampleCountScale(.65f);
        Clouds->SetReflectionViewSampleCountScale(.25f);
        Clouds->SetShadowReflectionViewSampleCountScale(.25f);
    }
    // Mirror the player's view in the street plane. The pavement itself is
    // excluded in FBatch::Install so this texture is never sampled recursively.
    RoadImage=NewObject<UTextureRenderTarget2D>(this);
    RoadImage->ClearColor=FLinearColor::Black;
    RoadImage->AddressX=TA_Clamp;
    RoadImage->AddressY=TA_Clamp;
    RoadImage->bAutoGenerateMips=true;
    RoadImage->InitCustomFormat(576,324,PF_FloatRGBA,true);
    RoadImage->UpdateResourceImmediate(true);
    auto* Capture=GetWorld()->SpawnActor<AActor>();
    Mirror=NewObject<USceneCaptureComponent2D>(Capture);
    Capture->SetRootComponent(Mirror);
    Mirror->SetMobility(EComponentMobility::Movable);
    Mirror->bCaptureEveryFrame=false;
    Mirror->bCaptureOnMovement=false;
    Mirror->bAlwaysPersistRenderingState=true;
    Mirror->TextureTarget=RoadImage;
    Mirror->CaptureSource=ESceneCaptureSource::SCS_SceneColorHDR;
    Mirror->bEnableClipPlane=true;
    Mirror->ClipPlaneBase=FVector(0,0,1.);
    Mirror->ClipPlaneNormal=FVector::UpVector;
    Mirror->LODDistanceFactor=2.f;
    Mirror->MaxViewDistanceOverride=18500.f;
    TArray<FEngineShowFlagsSetting> Excluded;
    for(const TCHAR* Name:{TEXT("VolumetricCloud"),TEXT("VolumetricFog"),TEXT("MotionBlur"),TEXT("LumenGlobalIllumination"),TEXT("LumenReflections"),TEXT("ScreenSpaceReflections"),TEXT("DynamicShadows"),TEXT("AmbientOcclusion")}){
        FEngineShowFlagsSetting& Entry=Excluded.AddDefaulted_GetRef();
        Entry.ShowFlagName=Name;
        Entry.Enabled=false;
    }
    Mirror->SetShowFlagSettings(Excluded);
    Mirror->RegisterComponent();
    Surface->SetTextureParameterValue(TEXT("RoadMirror"),RoadImage);
    PoolFinish->SetTextureParameterValue(TEXT("RoadMirror"),RoadImage);
    PoolFinish->SetScalarParameterValue(TEXT("Wetness"),1.f);
    PoolFinish->SetScalarParameterValue(TEXT("Normal Strength"),.04f);
    const auto* RT=IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing"));
    HardwareGI=GRHISupportsRayTracing&&RT&&RT->GetInt()!=0;
    WaveMap=UTexture2D::CreateTransient(Storm::Size,Storm::Size,PF_B8G8R8A8);
    WaveMap->SRGB=false;
    WaveMap->Filter=TF_Bilinear;
    WaveMap->AddressX=TA_Clamp;
    WaveMap->AddressY=TA_Clamp;
    WaveMap->NeverStream=true;
    WaveMap->UpdateResource();
    Surface->SetTextureParameterValue(TEXT("WaveMap"),WaveMap);
    PoolFinish->SetTextureParameterValue(TEXT("WaveMap"),WaveMap);
    UE_LOG(LogTemp,Display,TEXT("Midtown renderer: RT=%d, HDR=%s / %s, cloud=%s, planar=%d%%, water=%dx%d"),
        int(HardwareGI),*GetNameSafe(DaySky),*GetNameSafe(NightSky),*GetNameSafe(CloudMaterial),45,Storm::Size,Storm::Size);
}

void ABayMode::UpdateRoad(float Dt,FVector Eye,bool Driving,bool Exterior){
    const bool WetView=Exterior&&Raining&&Eye.Z<5400.;
    const bool Capture=(WetView||(ActivePools&&Exterior&&Eye.Z<5400.))&&PlanarEnabled;
    if(Capture!=Mirror->IsVisible())Mirror->SetVisibility(Capture);
    if(!Capture){
        Surface->SetScalarParameterValue(TEXT("PlanarWeight"),0.f);
        PoolFinish->SetScalarParameterValue(TEXT("PlanarWeight"),0.f);
    }
    if(WetView)SimulateWater(Dt,Driving?Car->GetActorLocation():Eye,Driving);
}

void ABayMode::ReflectRoad(const FMinimalViewInfo& View){
    if(!Mirror||!Mirror->IsVisible())return;
    FVector Eye=View.Location;
    Eye.Z=2.-Eye.Z;
    const FRotator Rot(-View.Rotation.Pitch,View.Rotation.Yaw,-View.Rotation.Roll);
    Mirror->SetWorldLocationAndRotation(Eye,Rot);
    Mirror->FOVAngle=View.FOV;
    const FRotationMatrix Basis(Rot);
    const double Scale=.5/FMath::Tan(FMath::DegreesToRadians(View.FOV*.5));
    auto Axis=[this](FName Name,FVector V){
        Surface->SetVectorParameterValue(Name,FLinearColor(V.X,V.Y,V.Z,1.f));
        if(ActivePools)PoolFinish->SetVectorParameterValue(Name,FLinearColor(V.X,V.Y,V.Z,1.f));
    };
    Axis(TEXT("MirrorEye"),Eye);
    Axis(TEXT("MirrorAim"),Basis.GetUnitAxis(EAxis::X));
    Axis(TEXT("MirrorRight"),Basis.GetUnitAxis(EAxis::Y)*Scale);
    Axis(TEXT("MirrorUp"),Basis.GetUnitAxis(EAxis::Z)*(Scale*RoadImage->SizeX/RoadImage->SizeY));
    Surface->SetScalarParameterValue(TEXT("PlanarWeight"),1.f);
    if(ActivePools)PoolFinish->SetScalarParameterValue(TEXT("PlanarWeight"),1.f);
    Mirror->CaptureSceneDeferred();
}

// Damped shallow water height field. The moving window copies overlapping
// world cells on recenter, rather than attaching the ripples to the camera.
void ABayMode::SimulateWater(float Dt,FVector Focus,bool Driving){
    using namespace Storm;
    const FIntPoint Origin(FMath::FloorToInt(Focus.X/(Cell*8))*8-Size/2,FMath::FloorToInt(Focus.Y/(Cell*8))*8-Size/2);
    const bool Moved=WaterOrigin!=Origin;
    if(Moved){
        if(WaterOrigin.X==MAX_int32){
            Water.Init(0.f,Area); Flow.Init(0.f,Area); Scratch.Init(0.f,Area);
        }else{
            const FIntPoint Offset=Origin-WaterOrigin;
            auto Shift=[&](TArray<float>& Field){
                FMemory::Memzero(Scratch.GetData(),Area*sizeof(float));
                const int32 Width=Size-FMath::Abs(Offset.X);
                if(Width>0)for(int32 Y=FMath::Max(0,-Offset.Y);Y<FMath::Min(Size,Size-Offset.Y);Y++){
                    const int32 I=Y*Size+FMath::Max(0,-Offset.X);
                    FMemory::Memcpy(&Scratch[I],&Field[I+Offset.X+Offset.Y*Size],Width*sizeof(float));
                }
                Swap(Field,Scratch);
            };
            Shift(Water); Shift(Flow);
        }
        WaterOrigin=Origin;
        Surface->SetVectorParameterValue(TEXT("WaveBounds"),FLinearColor(Origin.X*Cell,Origin.Y*Cell,1.f/(Size*Cell),1.f));
    }
    WaterTime=FMath::Min(.078f,WaterTime+Dt);
    if(!Moved&&WaterTime<Step)return;
    const double TireSpeed=Driving?Body->GetPhysicsLinearVelocity().Size2D():0.;
    for(;WaterTime>=Step;WaterTime-=Step){
        for(int32 K=0;K<4;K++)Flow[Rainfall.RandRange(2,Size-3)*Size+Rainfall.RandRange(2,Size-3)]-=Rainfall.FRandRange(.11f,.25f);
        if(TireSpeed>42.)for(auto& Wheel:Wheels){
            const FVector At=Wheel->GetComponentLocation()-Body->GetPhysicsLinearVelocity()*WaterTime;
            const int32 X=FMath::RoundToInt(At.X/Cell)-Origin.X,Y=FMath::RoundToInt(At.Y/Cell)-Origin.Y;
            if(X<3||X>=Size-3||Y<3||Y>=Size-3||At.Z>68.)continue;
            for(int32 J=-1;J<=1;J++)for(int32 I=-1;I<=1;I++)
                Flow[(Y+J)*Size+X+I]-=FMath::Min(.38,TireSpeed*.00022)/(1+I*I+J*J);
        }
        for(int32 Y=1;Y<Size-1;Y++)for(int32 X=1;X<Size-1;X++){
            const int32 I=Y*Size+X;
            const float Lap=Water[I-1]+Water[I+1]+Water[I-Size]+Water[I+Size]-4.f*Water[I];
            Flow[I]=(Flow[I]+.166f*Lap-Water[I]*.004f)*.952f;
        }
        for(int32 I=0;I<Area;I++)Water[I]=FMath::Clamp(Water[I]+Flow[I],-1.f,1.f);
    }
    FColor* Pixels=new FColor[Area];
    for(int32 I=0;I<Area;I++)Pixels[I]=FColor(128,128,0);
    for(int32 Y=1;Y<Size-1;Y++)for(int32 X=1;X<Size-1;X++){
        const int32 I=Y*Size+X;
        auto Pack=[](float V){return uint8(FMath::Clamp(128.f+V*178.f,0.f,255.f));};
        Pixels[I]=FColor(Pack(Water[I+1]-Water[I-1]),Pack(Water[I+Size]-Water[I-Size]),uint8(FMath::Min(255.f,FMath::Abs(Flow[I])*450.f)));
    }
    auto* Region=new FUpdateTextureRegion2D(0,0,0,0,Size,Size);
    WaveMap->UpdateTextureRegions(0,1,Region,Size*4,4,reinterpret_cast<uint8*>(Pixels),
        [](uint8* Bytes,const FUpdateTextureRegion2D* R){delete[] reinterpret_cast<FColor*>(Bytes);delete R;});
}
