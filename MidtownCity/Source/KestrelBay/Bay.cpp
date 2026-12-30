#include "Bay.h"
#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/GameViewportClient.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/SkyLight.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Serialization/MemoryReader.h"

#include "Components/BoxComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureCube.h"
#include "Engine/Texture2D.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, KestrelBay, "KestrelBay");

namespace Midtown
{
const FVector FifthSpawn(3150,9310,106), Parking(3160,8785,56);
const FVector Mounts[]={{148.1,-79.8,0},{148.1,79.8,0},{-139.1,-80.6,0},{-139.1,80.6,0}};
const FVector Route[]={{-3700,8400,0},{-3900,-22000,0},{4300,-22400,0},{4400,8100,0},{3100,8800,0}};
const FVector Doors[]={{0,6618,0},{3068,-6400,0}};
const FVector Inward[]={{0,-1,0},{-1,0,0}};
const double TopSpeed=5811.52;
// Canvas and the controller both use viewport pixels.
const FBox2D DisplayButton(FVector2D(32,295),FVector2D(346,332));
static bool HoverDisplay(APlayerController* PC){
    float X=0,Y=0;
    return PC&&PC->GetMousePosition(X,Y)&&DisplayButton.IsInside(FVector2D(X,Y));
}
static bool InFullscreen(UWorld* World){
    const auto* Client=World->GetGameViewport();
    return Client&&Client->IsFullScreenViewport();
}

FVector Convert(const FVector& V){return {-V.Z,V.X,V.Y};}

struct FBatch {
    TArray<FVector> Points,Normals;
    TArray<FColor> Colors;
    TArray<int32> Indices;
    TArray<FProcMeshTangent> Tangents;
    void Add(FVector P,FVector N,FColor Color){
        Points.Add(P);
        Normals.Add(N);
        Colors.Add(Color);
        Tangents.Emplace(FMath::Abs(N.Z)>.99?FVector::ForwardVector:FVector::CrossProduct(FVector::UpVector,N).GetSafeNormal(),false);
    }
    // Cut survey and trim triangles at the two furnished suites so a full
    // facade or cross-wall cannot pass through the interior.
    bool CutRoom(const int32* Tri,const FBox& Box){
        const FVector P=Points[Tri[0]],Q=Points[Tri[1]],R=Points[Tri[2]];
        const FBox Bounds(P.ComponentMin(Q).ComponentMin(R),P.ComponentMax(Q).ComponentMax(R));
        if(!Bounds.Intersect(Box))return false;
        const FVector N=Normals[Tri[0]];
        const FColor Color=Colors[Tri[0]];
        TArray<FVector,TInlineAllocator<12>> Polygon={P,Q,R},Out,In;
        for(int32 I=0;I<6&&Polygon.Num()>=3;I++){
            Out.Reset();In.Reset();
            const int32 Axis=I/2;
            auto Distance=[&](const FVector& V){return I%2?Box.Max[Axis]-V[Axis]:V[Axis]-Box.Min[Axis];};
            FVector Prev=Polygon.Last();
            for(FVector V:Polygon){
                const double D=Distance(V),Last=Distance(Prev);
                if((D<0)!=(Last<0)){
                    const FVector Hit=FMath::Lerp(Prev,V,Last/(Last-D));
                    Out.Add(Hit);In.Add(Hit);
                }
                (D<0?Out:In).Add(V);
                Prev=V;
            }
            if(Out.Num()>=3){
                const int32 Base=Points.Num();
                for(FVector V:Out)Add(V,N,Color);
                for(int32 K=2;K<Out.Num();K++)Indices.Append({Base,Base+K-1,Base+K});
            }
            Polygon=In;
        }
        return true;
    }
    // Single-weight skinning for rigid clothing. Split triangles crossing
    // a joint in the rest pose, preserving the scanned head's vertex colours.
    void Bind(USceneComponent* Root,USceneComponent* Child,UMaterialInterface* Material,bool Head){
        const FVector Pivot=Child->GetRelativeLocation();
        FBatch Parts[2]; TArray<int32> Map[2];for(auto& M:Map)M.Init(-1,Points.Num());
        auto Side=[&](int32 I){return (Points[I].Z-Pivot.Z)*(Head?1.:-1.);};
        for(int32 T=0;T<Indices.Num();T+=3){
            for(int32 J=0;J<2;J++){
                FBatch& Part=Parts[J];
                const FVector Shift=J?Pivot:FVector::ZeroVector;
                int32 Poly[5],Num=0;
                int32 Prev=Indices[T+2];
                for(int32 K=0;K<3;K++){
                    int32 V=Indices[T+K];
                    if((Side(Prev)>0)!=(Side(V)>0)){
                        double U=Side(Prev)/(Side(Prev)-Side(V));
                        Poly[Num++]=Part.Points.Num();
                        Part.Add(FMath::Lerp(Points[Prev],Points[V],U)-Shift,FMath::Lerp(Normals[Prev],Normals[V],U).GetSafeNormal(),Colors[V]);
                    }
                    if((Side(V)>0)==(J==1)){
                        int32& Remap=Map[J][V];
                        if(Remap<0){Remap=Part.Points.Num();Part.Add(Points[V]-Shift,Normals[V],Colors[V]);}
                        Poly[Num++]=Remap;
                    }
                    Prev=V;
                }
                for(int32 K=2;K<Num;K++)Part.Indices.Append({Poly[0],Poly[K-1],Poly[K]});
            }
        }
        Parts[0].Install(Root,Material,false);Parts[1].Install(Child,Material,false);
        Points.Empty();Normals.Empty();Indices.Empty();Colors.Empty();Tangents.Empty();
    }
    UProceduralMeshComponent* Install(USceneComponent* Parent, UMaterialInterface* Material,bool Solid,bool HideInMirror=false){
        if(!Indices.Num())return nullptr;
        auto* Mesh=NewObject<UProceduralMeshComponent>(Parent->GetOwner());
        Mesh->SetupAttachment(Parent);
        Mesh->SetMobility(Parent->Mobility);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->bUseComplexAsSimpleCollision=true;
        Mesh->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
        Mesh->SetMaterial(0,Material);
        if(HideInMirror)Mesh->SetHiddenInSceneCapture(true);
        Mesh->CreateMeshSection(0,Points,Indices,Normals,{},Colors,Tangents,Solid);
        Mesh->RegisterComponent();
        Points.Reset();Normals.Reset();Indices.Reset();Colors.Reset();Tangents.Reset();
        return Mesh;
    }
};

// Generate rounded castings and roof tanks from radial cross-sections. The
// profile normals follow the bevels so specular highlights survive close views.
struct FStreetDetail: FBatch {
    int32 Triangles=0;
    void Turn(FVector At,FVector Axis,const TArray<FVector2D>& Profile,FColor C,int32 Sides=40){
        FVector U,V;
        Axis.FindBestAxisVectors(U,V);
        V=Axis^U;
        const int32 First=Points.Num();
        for(int32 J=0;J<Profile.Num();J++){
            const FVector2D Slope=Profile[FMath::Min(J+1,Profile.Num()-1)]-Profile[FMath::Max(0,J-1)];
            for(int32 I=0;I<Sides;I++){
                const double A=2.*UE_PI*I/Sides;
                const FVector D=U*FMath::Cos(A)+V*FMath::Sin(A);
                Add(At+Axis*Profile[J].Y+D*Profile[J].X,(D*Slope.Y-Axis*Slope.X).GetSafeNormal(),C);
                if(!J)continue;
                const int32 X=First+(J-1)*Sides+I;
                const int32 Y=First+(J-1)*Sides+(I+1)%Sides;
                Indices.Append({X,X+Sides,Y,Y,X+Sides,Y+Sides});
                Triangles+=2;
            }
        }
    }
    void Hydrant(FVector At,double Side){
        const FVector Up=FVector::UpVector;
        const FColor Iron(28,35,42,232),Steel(143,145,137,232),Bolt(78,77,65,232);
        Turn(At,Up,{{22,-3},{22,3},{20,5},{16,6},{15,9},{15,15},{14,17},{14,51},{15,55},{17,57},{18,61},{18,65},{16,66}},Iron,56);
        Turn(At,Up,{{17,65},{18,66},{18,68},{16,69},{15,74},{13,78},{10,81},{5,83},{.1,83}},Steel,56);
        Turn(At,Up,{{4,82},{4,86},{.1,86}},Bolt,5);
        for(int32 I=0;I<8;I++){
            double A=I*UE_PI/4.;
            Turn(At+FVector(16*FMath::Cos(A),16*FMath::Sin(A),68),Up,{{1.4,0},{1.4,2.1},{.1,2.2}},Bolt,6);
        }
        for(FVector Axis:{FVector(1,0,0),FVector(-1,0,0),FVector(0,Side,0)}){
            const FVector P=At+Up*38.;
            Turn(P,Axis,{{9.5,10},{9,14},{8,17},{8,20},{9,21},{9,23},{7,25},{.1,25}},Iron,32);
            Turn(P,Axis,{{3.5,24},{3.5,29},{.1,29}},Steel,5);
        }
    }
    void Tank(FVector P,FRandomStream& Random){
        const FVector Up=FVector::UpVector;
        const FColor Metal(33,39,43,232);
        const double R=Random.FRandRange(131.f,185.f),H=Random.FRandRange(280.f,375.f);
        for(int32 I=0;I<4;I++){
            const double A=I*UE_PI*.5;
            Turn(P+FVector(.78*R*FMath::Cos(A),.78*R*FMath::Sin(A),0),Up,{{9,-8},{9,145}},Metal,8);
        }
        const int32 Wood=Random.RandRange(61,113);
        Turn(P,Up,{{1,135},{R,136},{R,140+H}},FColor(Wood,Wood*.61,Wood*.42),64);
        for(int32 I=0;I<6;I++){
            const double Z=140.+I*(H-8.)/5.;
            Turn(P,Up,{{R-1,Z},{R+2,Z+.5},{R+2,Z+6},{R-1,Z+7}},Metal,40);
        }
        Turn(P+Up*(H+138.),Up,{{R,0},{R+17,0},{R+17,5},{4,88},{.1,88}},FColor(60,70,73,232),64);
    }
};

static void DressStreets(ABayMode* City,USceneComponent* Parent){
    FStreetDetail Detail;
    FRandomStream Rng(3405);
    int32 Hydrants=0,Tanks=0;
    const FVector Up=FVector::UpVector;
    for(double Avenue:{8100.,-23000.,23550.}){
        for(double Block:{-11800.,-3900.,4580.,13000.,20880.,28800.}){
            for(double Side:{-1.,1.}){
                const double Width=Avenue>20000?796.:1020.;
                const double X=Block+Rng.FRandRange(1520.f,2340.f);
                Detail.Hydrant(FVector(X,Avenue+Side*Width,14.),-Side);Hydrants++;
                City->AddWall({X-20,Avenue+Side*Width,0},{X+20,Avenue+Side*Width,0});
                if(Block==-3900&&Avenue==8100.){
                    for(int32 I=0;I<7;I++){
                        const FVector At(-765.+I*255.,Avenue+Side*1120.,12.);
                        City->AddWall(At-FVector(9,0,0),At+FVector(9,0,0));
                        Detail.Turn(At,Up,{{15,0},{15,5},{11,7},{10,10},{10,61},{11,62},{11,66},{9,70},{4,73},{.1,73}},FColor(26,34,43,232),48);
                        Detail.Turn(At,Up,{{10.3,51},{10.3,56}},FColor(195,144,66,232),48);
                    }
                }
            }
            Detail.Install(Parent,City->Facade,false);
        }
    }
    // Verify the whole tank platform sits on one surveyed rooftop.
    UWorld* W=City->GetWorld();
    for(int32 I=0;I<760&&Tanks<32;I++){
        const FVector P(Rng.FRandRange(-28000.f,35500.f),Rng.FRandRange(-31500.f,32800.f),0.);
        auto Roof=[W,Up](FVector At){
            FHitResult Hit;
            if(W->LineTraceSingleByChannel(Hit,At+Up*42000.,At+Up*1480.,ECC_Visibility)&&Hit.Normal.Z>.98)
                return Hit.Location.Z;
            return 0.;
        };
        const double Height=Roof(P);
        if(Height<1500.||Height>10600.)continue;
        bool Flat=true;
        for(double X:{-260.,260.})for(double Y:{-260.,260.})
            if(FMath::Abs(Roof(P+FVector(X,Y,0))-Height)>15.)Flat=false;
        if(!Flat)continue;
        Detail.Tank(P+Up*Height,Rng);Tanks++;
        if(Tanks%6==0)Detail.Install(Parent,City->Facade,false);
    }
    Detail.Install(Parent,City->Facade,false);
    UE_LOG(LogTemp,Display,TEXT("Procedural street detail: %d hydrants, %d water towers, %d triangles"),Hydrants,Tanks,Detail.Triangles);
}

#include "StreetWardrobe.inl"
struct FMidtownGeometry {
    FMemoryReader R;
    explicit FMidtownGeometry(TArray<uint8>& Data):R(Data){}
    int32 Int(){ int32 I=0; R<<I; return I; }
    FVector Vec(){ float X=0,Y=0,Z=0; R<<X<<Y<<Z; return {X,Y,Z}; }
    FColor Tint(){ uint8 T[4]={}; R.Serialize(T,4); return {T[0],T[1],T[2],T[3]}; }
    // Preserve indexed geometry and flatten the Godot multimesh transforms into
    // batches. Keep wet ground separate from facades even in a mixed survey tile.
    bool Read(ABayMode* City,USceneComponent* Root,int32 Count){
        FBatch Glass,CabShell;
        TArray<FBatch> Batch;
        Batch.SetNum(10+City->StreetActors.Num());
        TArray<USceneComponent*> Parents={Root,Root,Root,Root,City->Body,City->Wheels[0],City->Wheels[1],City->Wheels[2],City->Wheels[3],Root};
        for(auto& Node:City->StreetActors)Parents.Add(Node.Get());
        auto Flush=[&](int32 K){
            if(K>=21){if(!Batch[K].Indices.Num())return; Tailor(Batch[K],K-21);Batch[K].Bind(Parents[K],City->Joints[K-21],City->Facade,(K-21)%5==0);return;}
            // Preserve the original cab's route, but assemble the high detail
            // sedan in its local frame with independent yellow fleet paint.
            if(K>=4&&K<=8){
                const auto& S=Batch[K];
                const int32 Offset=CabShell.Points.Num();
                const FVector Pivot=K==4?FVector(0,0,55):Mounts[K-5]+FVector(0,0,34.5);
                for(int32 I=0;I<S.Points.Num();I++){
                    FColor C=S.Colors[I];
                    if(K==4&&C==FColor(5,29,48,32))C=FColor(249,127,4,32);
                    if(K==4&&(C.A==10||C.A==19))C.A=0;
                    CabShell.Add(S.Points[I]+Pivot,S.Normals[I],C);
                }
                for(int32 Id:S.Indices)CabShell.Indices.Add(Id+Offset);
            }
            Batch[K].Install(Parents[K],K==1?City->Surface.Get():City->Facade.Get(),K<=1,K==1);
        };
        for(int32 G=0;G<Count;G++){
            const int32 Tag=Int(), NV=Int(), NI=Int(), Copies=Int(), NC=Int();
            if(R.IsError()||Tag<0||Tag>=Batch.Num()||NV<1||NV>2000000||Copies<1||NI<3||NI%3||
                (NC!=0&&NC!=NV*4)||24LL*NV+4LL*NI+NC+52LL*Copies>R.TotalSize()-R.Tell())return false;
            if(Tag==10||(Tag>=5&&Tag<=8)){R.Seek(R.Tell()+24LL*NV+4LL*NI+NC+52LL*Copies);continue;}
            TArray<FVector> V,N;
            TArray<FColor> Colors;
            TArray<int32> Index,Remap,WetRemap;
            V.Reserve(NV);N.Reserve(NV);
            for(int32 I=0;I<NV;I++)V.Add(Vec());
            for(int32 I=0;I<NV;I++)N.Add(Vec());
            Index.SetNumUninitialized(NI);R.Serialize(Index.GetData(),4LL*NI);
            for(int32 I:Index)if(!V.IsValidIndex(I))return false;
            for(int32 I=0;I<NC/4;I++)Colors.Add(Tint());
            for(int32 K=0;K<Copies;K++){
                const FVector X=Convert(Vec()),Y=Convert(Vec()),Z=Convert(Vec()),O=Convert(Vec());
                const FColor T=Tint();
                const FVector A=X/FMath::Max(1.e-12,X.SizeSquared()),B=Y/FMath::Max(1.e-12,Y.SizeSquared()),C=Z/FMath::Max(1.e-12,Z.SizeSquared());
                auto Normal=[&](FVector P){return (A*P.X+B*P.Y+C*P.Z).GetSafeNormal();};
                auto Point=[&](FVector P){return (O+X*P.X+Y*P.Y+Z*P.Z)*100.;};
                // Register low, narrow street furniture in the same swept
                // collision grid as walls. Ignore painted lines and overhead arms.
                if(Tag==2&&O.Y>-1500&&O.Z<4.&&O.Z>0.){
                    FBox Bounds(ForceInit);
                    for(const FVector& U:V)Bounds+=Point(U);
                    const FVector Half=Bounds.GetExtent(),Center=Bounds.GetCenter();
                    if(Bounds.Min.Z<78.&&Bounds.Max.Z>40.&&Half.Z>10.&&Half.X<220.&&Half.Y<220.){
                        const FVector Span=Half.X>=Half.Y?FVector(Half.X,0,0):FVector(0,Half.Y,0);
                        const FVector Line(Center.X,Center.Y,0);
                        if(Span.Size()>1.)City->AddWall(Line-Span,Line+Span);
                    }
                }
                Remap.Init(INDEX_NONE,NV);
                if(Tag==0||Tag==4)WetRemap.Init(INDEX_NONE,NV);
                for(int32 I=0;I<NI;I+=3){
                    const int32 First=Index[I];
                    const bool Ground=Tag==0&&Normal(N[First]).Z>.88&&Point(V[First]).Z<50;
                    const int32 Part=Ground?1:Tag;
                    // The exported window group contains the curved roof,
                    // windshield and rear glass. The right door shares a
                    // source material with the lamps, so split it by face.
                    bool Pane=false;
                    if(Tag==4&&City->PanoramicGlass){
                        Pane=T==FColor(6,15,21,255)||T==FColor(8,19,29,255);
                        if(T.B>240&&T.R>155){
                            const FVector Mid=Point((V[First]+V[Index[I+1]]+V[Index[I+2]])/3.);
                            Pane=Mid.Z>88.&&Mid.X>-124.&&Mid.X<78.&&FMath::Abs(Mid.Y)>57.;
                        }
                    }
                    FBatch& S=Pane?Glass:Batch[Part];
                    auto& Map=(Ground||Pane)?WetRemap:Remap;
                    int32 Tri[3];
                    for(int32 J=0;J<3;J++){
                        const int32 L=Index[I+J];
                        if(Map[L]==INDEX_NONE){
                            FColor Color=NC?Colors[L]:T;
                            Color.A=Part==0?128:Part==3?0:Part==4?32:Part==2&&Color.R==53&&Color.G==84&&Color.B==96?60:255;
                            FVector P=Point(V[L]);
                            if(Tag>=11&&Tag<=20)Color.A=0;
                            if(Tag==9&&P.Z<14.&&Normal(N[L]).Z>.95)Color.A=183;
                            if(Tag==2&&Color==FColor(9,70,55,255))Color=FColor(3,93,54,255);
                            if(Tag==2&&Color.R==199&&Color.G==189)Color.A=208;
                            if(Tag==4){
                                if(T.B>240&&T.R>155){
                                    // Split the source sedan's shared lens meshes in vehicle space.
                                    if(P.X>184&&P.Z<74&&FMath::Abs(P.Y)>42)Color=FColor(170,216,255,10);
                                    else if(P.X< -187&&P.Z>75)Color=FColor(255,5,2,19);
                                    else Color=FColor(8,13,17,32);
                                }
                                P.Z-=55;
                            }
                            Map[L]=S.Points.Num();
                            S.Add(P,Normal(N[L]),Color);
                        }
                        Tri[J]=Map[L];
                    }
                    const FVector& P=S.Points[Tri[0]];
                    const FVector Face=FVector::CrossProduct(S.Points[Tri[2]]-P,S.Points[Tri[1]]-P);
                    if(Face.SizeSquared()<1.e-6)continue;
                    if(FVector::DotProduct(Face,S.Normals[Tri[0]])<0)Swap(Tri[1],Tri[2]);
                    if((Tag==0||Tag==2)&&Part!=1&&
                        (S.CutRoom(Tri,FBox(FVector(-441,5620,5),FVector(441,6620,353)))||
                         S.CutRoom(Tri,FBox(FVector(2070,-6841,5),FVector(3070,-5959,353)))))continue;
                    S.Indices.Append(Tri,3);
                }
                if(Batch[Tag].Points.Num()>65000)Flush(Tag);
            }
            if(Tag==0){Flush(0);Flush(1);}
        }
        for(int32 K=5;K<=8;K++)Photon(Batch[K],K%2?-1.:1.);
        for(int32 K=0;K<Batch.Num();K++)Flush(K);
        UE_LOG(LogTemp,Display,TEXT("Fifth Avenue taxi: %d body and wheel triangles"),CabShell.Indices.Num()/3);
        CabShell.Install(City->StreetActors[0],City->Facade,false);
        FBatch CabGlass=Glass;
        if(auto* CabPanes=CabGlass.Install(City->StreetActors[0],City->PanoramicGlass,false)){
            CabPanes->SetRelativeLocation({0,0,55});CabPanes->SetCastShadow(false);
        }
        const int32 PaneTris=Glass.Indices.Num()/3;
        if(auto* Windows=Glass.Install(City->Body,City->PanoramicGlass,false)){
            Windows->SetCastShadow(false);
            Windows->SetTranslucentSortPriority(1);
            UE_LOG(LogTemp,Display,TEXT("Model 3 panoramic glass: %d triangles"),PaneTris);
        }
        return !R.IsError()&&R.Tell()==R.TotalSize();
    }
};

USpotLightComponent* Beam(USceneComponent* Anchor,FVector At,bool Head){
    auto* L=NewObject<USpotLightComponent>(Anchor->GetOwner());
    L->SetupAttachment(Anchor);
    L->SetMobility(EComponentMobility::Movable);
    L->SetRelativeLocation(At);
    L->SetRelativeRotation(FRotator(Head?-6.:-90.,0,0));
    L->SetIntensityUnits(ELightUnits::Candelas);
    L->SetIntensity(Head?610.f:155.f);
    L->SetLightColor(Head?FLinearColor(.72f,.87f,1.f):FLinearColor(1.f,.65f,.32f));
    L->SetAttenuationRadius(Head?3550.f:1210.f);
    L->SetInnerConeAngle(Head?10.f:24.f);
    L->SetOuterConeAngle(Head?22.f:48.f);
    L->SetSourceRadius(Head?7.f:17.f);
    L->ContactShadowLengthInWS=true;
    L->ContactShadowLength=Head?45.f:18.f;
    L->SetCastShadows(Head);
    L->SetCastVolumetricShadow(Head);
    L->SetVolumetricScatteringIntensity(Head?3.7f:5.2f);
    L->RegisterComponent();
    return L;
}
}
using namespace Midtown;
#include "CityAtlas.inl"

ABayMode::ABayMode(){
    SetActorEnableCollision(true);
    DefaultPawnClass=ABayWalker::StaticClass();
    HUDClass=ABayHUD::StaticClass();
}
void ABayMode::InitGame(const FString& MapName,const FString& Options,FString& Error){
    Super::InitGame(MapName,Options,Error);
    UWorld* W=GetWorld();
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Bay/Midtown.bin")))){
        Error=TEXT("Missing Midtown.bin");return;
    }
    FMidtownGeometry Reader(Bytes);
    const int32 Magic=Reader.Int(),Count=Reader.Int(),Lights=Reader.Int();
    if(Magic!=0x4d544e33||Count<1||Count>50000||Lights<1||Lights>2048){
        Error=TEXT("Invalid Midtown survey");return;
    }
    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Midtown.M_Midtown"));
    auto* Wet=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_BayWet.M_BayWet"));
    if(!Mat||!Wet){Error=TEXT("Missing Midtown surface material");return;}
    Facade=UMaterialInstanceDynamic::Create(Mat,this);
    if(auto* Glass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_PanoramaGlass.M_PanoramaGlass")))
        PanoramicGlass=UMaterialInstanceDynamic::Create(Glass,this);
    Surface=UMaterialInstanceDynamic::Create(Wet,this);
    PoolFinish=UMaterialInstanceDynamic::Create(Wet,this);
    auto* District=W->SpawnActor<AActor>();
    auto* Root=NewObject<USceneComponent>(District);
    Root->SetMobility(EComponentMobility::Static);
    District->SetRootComponent(Root);
    Root->RegisterComponent();
    for(int32 I=0;I<Lights;I++)
        Lamps.Add(Beam(Root,Convert(Reader.Vec())*100.-FVector(0,0,16),false));
    auto Meters=[&Reader](){float V=0;Reader.R<<V;return V*100.;};
    CabLength=Meters();StopLine=Meters();YieldLine=Meters();
    CabAt=StopLine-1300.;
    for(int32 I=0;I<1024;I++)CabPath.Add(Convert(Reader.Vec())*100.);
    const int32 Crowd=Reader.Int();
    if(Crowd<0||Crowd>200||CabLength<=0.){Error=TEXT("Invalid traffic routes");return;}
    for(int32 I=0;I<Crowd;I++){
        auto& Person=People.AddDefaulted_GetRef();
        Person.From=Convert(Reader.Vec())*100.;
        Person.To=Convert(Reader.Vec())*100.;
        Person.Crossing=Reader.Int();
        Person.HomeA=Person.From;Person.HomeB=Person.To;Person.HomeGroup=Person.Crossing;
        Person.Pace=Meters();
        Reader.R<<Person.Delay;
        Person.Phase=float(I);
        Person.Moving=Person.Crossing==2;
        Person.Position=FMath::Lerp(Person.From,Person.To,Person.Moving?.09+.82*FMath::Frac(I*.618033989):0.);
    }
    // One taxi, two sets of five signal states and five animated parts per person.
    for(int32 I=0;I<11+Crowd*5;I++){
        const int32 Limb=I<11?0:(I-11)%5;
        auto* Node=NewObject<USceneComponent>(District);
        Node->SetupAttachment(Limb?StreetActors[I-Limb].Get():Root);
        Node->SetMobility(EComponentMobility::Movable);
        if(Limb)Node->SetRelativeLocation(FVector(0,0,(Limb<=2?82.:140.)*(.93+.033*(((I-11)/5)%4))));
        Node->RegisterComponent();
        StreetActors.Add(Node);
    }
    // The joint chains share the scanned pedestrian's local rest pose.
    for(int32 I=0;I<Crowd*5;I++){
        const int32 K=I%5;
        auto* Bone=NewObject<USceneComponent>(District);
        Bone->SetupAttachment(StreetActors[11+I]);
        Bone->SetMobility(EComponentMobility::Movable);
        Bone->SetRelativeLocation(FVector(0,0,(K==0?153.:K<3?-40.:-31.)*(.93+.033*((I/5)%4))));
        Bone->RegisterComponent();Joints.Add(Bone);
    }
    for(double Side:{-1.,1.})Beam(StreetActors[0],FVector(230.,Side*67.,76.),true);
    for(int32 I=0;I<2;I++){
        auto* Ceiling=NewObject<UPointLightComponent>(District);
        Ceiling->SetupAttachment(Root);
        Ceiling->SetMobility(EComponentMobility::Movable);
        Ceiling->SetRelativeLocation(Doors[I]+Inward[I]*450+FVector(0,0,278));
        Ceiling->SetAttenuationRadius(750.f);
        Ceiling->SetIntensityUnits(ELightUnits::Candelas);
        Ceiling->SetIntensity(44.f);
        Ceiling->SetSourceRadius(40.f);
        Ceiling->SetVolumetricScatteringIntensity(.1f);
        Ceiling->SetLightColor(FLinearColor(1,.67f,.45f));
        Ceiling->RegisterComponent();
    }
    Car=W->SpawnActor<AActor>();
    Body=NewObject<UBoxComponent>(Car);
    Car->SetRootComponent(Body);
    Body->SetMobility(EComponentMobility::Movable);
    Body->InitBoxExtent(FVector(236,104,39));
    Body->SetCollisionProfileName(TEXT("PhysicsActor"));
    Body->SetCollisionObjectType(ECC_Vehicle);
    Body->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    if(!LoadFootprints()){Error=TEXT("Missing or invalid Midtown footprints");return;}
    RefreshBarriers(Parking);
    Body->SetWorldLocationAndRotation(Parking,FRotator(0,180,0));
    Body->RegisterComponent();
    Body->SetMassOverrideInKg(NAME_None,1650.f,true);
    Body->SetAngularDamping(2.3f);
    Body->SetLinearDamping(.015f);
    auto* Panel=NewObject<UPhysicalMaterial>(Body);
    Panel->Restitution=.025f;
    Panel->bOverrideRestitutionCombineMode=true;
    Panel->RestitutionCombineMode=EFrictionCombineMode::Min;
    Panel->Friction=.31f;
    Body->SetPhysMaterialOverride(Panel);
    Body->SetUseCCD(true);
    for(FVector Mount:Mounts){
        auto* Pivot=NewObject<USceneComponent>(Car);
        Pivot->SetupAttachment(Body);
        Pivot->SetRelativeLocation(Mount-FVector(0,0,20.5));
        Pivot->RegisterComponent();
        Wheels.Add(Pivot);
    }
    for(double Side:{-1.,1.}){
        Headlights.Add(Beam(Body,FVector(231,Side*69,10),true));
        auto* Tail=NewObject<UPointLightComponent>(Car);
        Tail->SetupAttachment(Body);
        Tail->SetMobility(EComponentMobility::Movable);
        Tail->SetRelativeLocation(FVector(-235.,Side*68.,26.));
        Tail->SetAttenuationRadius(295.f);
        Tail->SetIntensityUnits(ELightUnits::Candelas);
        Tail->SetIntensity(1.7f);
        Tail->SetLightColor(FLinearColor(1,.016f,.008f));
        Tail->SetVolumetricScatteringIntensity(.45f);
        Tail->SetCastShadows(false);
        Tail->RegisterComponent();
        Tails.Add(Tail);
    }
    if(!Reader.Read(this,Root,Count)){Error=TEXT("Failed to load Midtown geometry");return;}
    NY::FGeo RoofLight;
    RoofLight.Box({-40,0,142},{16,0,0},{0,40,0},{0,0,2},FColor(8,10,15,233));
    RoofLight.Box({-40,0,151},{12,0,0},{0,36,0},{0,0,8},FColor(239,144,25,0));
    for(double Face:{-1.,1.})for(int32 I=0;I<8;I++){
        RoofLight.Box({-40+Face*12.3,I*8.-28.,I%2?154.:148.},{.4,0,0},{0,4,0},{0,0,3},FColor(3,3,4));
    }
    RoofLight.Install(StreetActors[0],Facade,false);
    DressStreets(this,Root);
    ActiveCell=FIntPoint(MAX_int32,MAX_int32);RefreshBarriers(Parking);
    Atlas=MakeShared<FCityAtlas>();
    TArray<UProceduralMeshComponent*> Baked;
    District->GetComponents(Baked);
    for(auto* Mesh:Baked)if(Mesh->GetAttachParent()==Root)Atlas->CoreMeshes.Add(Mesh);
    if(!Atlas->Load(this,Root)){Error=TEXT("Incomplete NYC city geometry");return;}
    DebugImpacts=FParse::Param(FCommandLine::Get(),TEXT("CrashCheck"));
    Atlas->CreateFleet();
    Atlas->Stream(FifthSpawn,FVector(-1,0,0),0,true);
    W->SpawnActor<APlayerStart>(FifthSpawn,FRotator(0,-137,0));
    Sun=W->SpawnActor<ADirectionalLight>();
    auto* Daylight=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Daylight->SetMobility(EComponentMobility::Movable);
    Sun->SetActorRotation(FRotator(-46,38,0));
    Daylight->SetAtmosphereSunLight(true);
    Daylight->SetCastShadows(true);
    Daylight->SetDynamicShadowDistanceMovableLight(24000.f);
    Daylight->SetDynamicShadowCascades(4);
    Daylight->SetCascadeDistributionExponent(2.7f);
    Daylight->SetCascadeTransitionFraction(.18f);
    Daylight->SetShadowDistanceFadeoutFraction(.15f);
    W->SpawnActor<ASkyAtmosphere>();
    Sky=W->SpawnActor<ASkyLight>();
    Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    Mist=W->SpawnActor<AExponentialHeightFog>();
    auto* Fog=Mist->GetComponent();
    Fog->SetMobility(EComponentMobility::Movable);
    Fog->SetVolumetricFog(true);
    Fog->SetVolumetricFogScatteringDistribution(.32f);
    Fog->SetVolumetricFogExtinctionScale(1.4f);
    Fog->SetVolumetricFogDistance(12500.f);
    InstallAtmosphere();
    Atmosphere();
    Traffic(FifthSpawn,0);
    Ready=true;
    UE_LOG(LogTemp, Display, TEXT("Midtown geometry ready: %d groups, %d lamps, %d headlights"), Count,Lamps.Num(),Headlights.Num());
}

static FIntPoint WallCell(FVector V){
    return FIntPoint(FMath::FloorToInt(V.X/1400.),FMath::FloorToInt(V.Y/1400.));
}

void ABayMode::AddWall(FVector A,FVector B){
    if(FVector::DistSquared2D(A,B)<1.)return;
    const int32 Index=Walls.Add({A,B});
    const FIntPoint Min=WallCell(A.ComponentMin(B)),Max=WallCell(A.ComponentMax(B));
    for(int32 X=Min.X;X<=Max.X;X++)
        for(int32 Y=Min.Y;Y<=Max.Y;Y++)
            WallCells.FindOrAdd(FIntPoint(X,Y)).Add(Index);
}

bool ABayMode::LoadFootprints(){
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Bay/Footprints.bin")))||
        Bytes.IsEmpty()||Bytes.Num()%16)return false;
    FMemoryReader In(Bytes);
    while(In.Tell()<In.TotalSize()){
        float X,Y,U,V;
        In<<X<<Y<<U<<V;
        if(!FMath::IsFinite(X+Y+U+V)||FMath::Max(FMath::Max(FMath::Abs(X),FMath::Abs(Y)),FMath::Max(FMath::Abs(U),FMath::Abs(V)))>10000.f)return false;
        AddWall({X*100.,Y*100.,0.},{U*100.,V*100.,0.});
    }
    // The hand-modelled Fifth Avenue storefronts project past the survey.
    // Keep the entire entrance solid to cars while visitors use the door.
    AddWall({-2930,6590,0},{2930,6590,0});
    AddWall({-632,6655,0},{632,6655,0});
    AddWall({3068,-8300,0},{3068,6500,0});
    UE_LOG(LogTemp,Display,TEXT("Midtown: %d building edges"),Walls.Num());
    return true;
}

void ABayMode::RefreshBarriers(const FVector& Location){
    const FIntPoint Cell=WallCell(Location);
    if(ActiveCell==Cell)return;
    ActiveCell=Cell;
    TSet<int32> Needed;
    for(int32 X=-1;X<=1;X++)for(int32 Y=-1;Y<=1;Y++)
        if(const auto* IDs=WallCells.Find(Cell+FIntPoint(X,Y)))Needed.Append(*IDs);
    int32 Used=0;
    for(int32 Index:Needed){
        const auto& Edge=Walls[Index];
        const FVector Axis=Edge.B-Edge.A;
        const FVector Center=(Edge.A+Edge.B)*.5+FVector(0,0,335);
        if(Used==Barriers.Num()){
            auto* Box=NewObject<UBoxComponent>(this);
            Box->SetMobility(EComponentMobility::Movable);
            Box->SetGenerateOverlapEvents(false);
            Box->SetCanEverAffectNavigation(false);
            Box->SetCollisionObjectType(ECC_WorldStatic);
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(ECC_Vehicle,ECR_Block);
            Box->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
            Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Box->RegisterComponent();
            Barriers.Add(Box);
        }
        auto* Box=Barriers[Used++].Get();
        Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Box->SetBoxExtent(FVector(.5*Axis.Size()+7.,10.,400.),false);
        Box->SetWorldLocationAndRotation(Center,Axis.Rotation(),false,nullptr,ETeleportType::TeleportPhysics);
        Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    }
    for(;Used<Barriers.Num();Used++)Barriers[Used]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

// Chaos resolves ordinary contacts. Check the swept chassis as well, so a
// long frame or a hard impact cannot leave the entire vehicle beyond a wall.
void ABayWalker::GuardWalls(){
    auto* B=City->Body.Get();
    const FVector Current=B->GetComponentLocation();
    const FVector Delta=Current-LastCarPosition;
    if(Delta.SizeSquared()>1.){
        FHitResult Hit;
        const FCollisionShape Hull=FCollisionShape::MakeBox(FVector(235,103,38));
        if(GetWorld()->SweepSingleByChannel(Hit,LastCarPosition,Current,LastCarRotation,ECC_GameTraceChannel1,Hull)
            &&(Delta|Hit.Normal)<-.02){
            const FVector Target=Hit.bStartPenetrating?LastCarPosition:Hit.Location;
            B->SetWorldLocationAndRotation(Target+Hit.Normal*(Hit.PenetrationDepth+1.5),LastCarRotation,false,nullptr,ETeleportType::TeleportPhysics);
            FVector V=B->GetPhysicsLinearVelocity();
            City->Atlas->Strike(B,Hit.ImpactPoint,Hit.Normal,FMath::Abs(V|Hit.Normal));
            V-=Hit.Normal*FMath::Min(0.,V|Hit.Normal);
            B->SetPhysicsLinearVelocity(V);
            B->SetPhysicsAngularVelocityInDegrees(B->GetPhysicsAngularVelocityInDegrees()*.45);
        }
    }
    LastCarPosition=B->GetComponentLocation();
    LastCarRotation=B->GetComponentQuat();
    City->RefreshBarriers(LastCarPosition);
}

void ABayMode::CrashContact(UPrimitiveComponent* Part,AActor* Other,UPrimitiveComponent* OtherPart,FVector Impulse,const FHitResult& Hit){
    if(!Atlas||!Part||!OtherPart)return;
    const double Strength=Impulse.Size()/FMath::Max(1.f,Part->GetMass());
    Atlas->Strike(Part,Hit.ImpactPoint,Hit.ImpactNormal,Strength);
    if(OtherPart->GetCollisionObjectType()==ECC_Vehicle)
        Atlas->Strike(OtherPart,Hit.ImpactPoint,-Hit.ImpactNormal,Impulse.Size()/FMath::Max(1.f,OtherPart->GetMass()));
}

void ABayMode::AnimateImpact(FMidtownPedestrian& P,int32 I,float Dt){
    const int32 Base=11+5*I;
    const float Age=2.55f-P.Reaction;
    const double Fall=FMath::SmoothStep(.04f,.52f,Age)*(1.-FMath::SmoothStep(1.2f,2.48f,Age));
    const double Brace=FMath::Sin(FMath::Clamp(Age/.57f,0.f,1.f)*UE_PI);
    const double Kneel=FMath::Sin(FMath::Clamp((Age-1.24f)/1.23f,0.f,1.f)*UE_PI);
    FVector At=FMath::Lerp(P.Impact,P.Stand,FMath::SmoothStep(.0f,.63f,Age));
    At.Z=13+Fall*24+Brace*29.;
    StreetActors[Base]->SetWorldLocationAndRotation(At,FRotator(72.*Fall,P.FallDir.Rotation().Yaw,-11.*Brace));
    StreetActors[Base]->SetVisibility(true,true);
    Joints[5*I]->SetRelativeRotation(FRotator(-23*Fall,16*Brace,12*Fall));
    for(int32 K=1;K<=4;K++){
        const double Sign=K%2?1.:-1.;
        const bool Leg=K<=2;
        double Rotation=Leg?Fall*(-16.+Sign*12.)-Kneel*48.:-Fall*43.-Brace*78.;
        StreetActors[Base+K]->SetRelativeRotation(FRotator(Rotation,0.,Sign*(Leg?9.:42.)*Fall));
        Joints[5*I+K]->SetRelativeRotation(FRotator(Leg?Fall*24.+Kneel*69.:-38.*Fall-28.*Brace,0.,0.));
    }
    if(!P.Stained&&Age>.56f&&P.Injury>0.){
        P.Stained=true;Atlas->StreetSpot(P.Stand-P.FallDir*82.);
    }
    P.Reaction=FMath::Max(0.f,P.Reaction-Dt);
    if(P.Reaction==0){P.SideStep=P.Stand-P.Position;P.Cooldown=2.5f;}
}

void ABayMode::Traffic(FVector Player,float Dt){
    const FVector CarNow=Car->GetActorLocation();
    const FVector Prev=FVector::DistSquared2D(LastTrafficCar,CarNow)<1200.*1200.?LastTrafficCar:CarNow;
    LastTrafficCar=CarNow;
    const FVector Velocity=Body->GetPhysicsLinearVelocity();
    const FVector Axis=Car->GetActorForwardVector();
    Cycle=FMath::Fmod(Cycle+Dt,46.);
    const int32 Avenue=Cycle<17?2:Cycle<20?1:0;
    const int32 Cross=Cycle>=23&&Cycle<40?2:Cycle>=40&&Cycle<43?1:0;
    for(int32 Set=0;Set<2;Set++){
        const int32 Signal=Set?Cross:Avenue;
        const int32 Walk=(Set?(Cycle>=23&&Cycle<32):Cycle<9)?3:4;
        for(int32 K=0;K<5;K++){
            auto& Lens=StreetActors[1+Set*5+K];
            const bool Lit=K==Signal||K==Walk;
            if(Lens->IsVisible()!=Lit)Lens->SetVisibility(Lit,true);
        }
    }
    bool Occupied=false;
    for(int32 I=0;I<People.Num();I++){
        auto& P=People[I];
        const int32 Base=11+5*I;
        if(P.Reaction>0){AnimateImpact(P,I,Dt);continue;}
        if(FVector::DistSquared2D(P.Position,Player)>15500.*15500.){
            if(StreetActors[Base]->IsVisible())StreetActors[Base]->SetVisibility(false,true);
            continue;
        }
        P.Cooldown-=Dt;P.Injury=FMath::Max(0.f,P.Injury-Dt);
        if(P.Cooldown<=0&&Body->IsSimulatingPhysics()&&Velocity.Size2D()>190.&&FMath::Abs(CarNow.Z)<175.){
            const FVector Here=P.Position+P.SideStep;
            const FVector Delta=Here-FMath::ClosestPointOnSegment(Here,Prev,CarNow);
            if(FMath::Abs(Delta|Axis)<268.&&FMath::Abs(Delta|Car->GetActorRightVector())<134.){
                const FVector Right=Car->GetActorRightVector();
                P.FallDir=Velocity.GetSafeNormal2D();P.Impact=Here;
                P.Stand=Here+P.FallDir*119.+Right*((Delta|Right)>0.?159.:-159.);
                P.Reaction=2.55f;Atlas->ReactionCount++;
                P.Stained=false;P.Injury=Velocity.Size2D()>370.?16.f:0.f;
                if(P.Injury>0.)Atlas->Lens();
                AnimateImpact(P,I,Dt);continue;
            }
        }
        const double Time=Cycle-(P.Crossing==1?23.:0.)-P.Delay;
        if(!P.Moving&&Time>=0&&Time<2)P.Moving=true;
        if(P.Moving){
            P.Position=FMath::VInterpConstantTo(P.Position,P.To,Dt,P.Pace*(P.Injury>0?.46f:1.f));
            P.Phase+=Dt*(P.Injury>0?3.8f:6.f);
            if(P.Position.Equals(P.To,1.)){
                Swap(P.From,P.To);
                P.Moving=P.Crossing==2;
            }
        }
        // Keep the original walk cycle and destination independent of the
        // local step around a waiting group, a parked car or the player.
        const FVector Heading=(P.To-P.From).GetSafeNormal2D();
        const FVector Right(-Heading.Y,Heading.X,0);
        FVector Offset=FVector::ZeroVector;
        const FVector EyeDelta=P.Position-Player;
        const double Lateral=EyeDelta|Right;
        if(FMath::Abs(EyeDelta.Z)<220&&FMath::Abs(Lateral)<170.){
            double Strength=FMath::Clamp((385.-FMath::Abs(EyeDelta|Heading))/180.,0.,1.);
            Offset+=Right*(Strength*((Lateral>=0.?170.:-170.)-Lateral));
        }
        const FVector Here=P.Position+P.SideStep;
        for(int32 J=0;J<People.Num();J++){
            if(J==I)continue;
            const FVector D=Here-People[J].Position-People[J].SideStep;
            if(D.SizeSquared2D()>=78.*78.)continue;
            const FVector Away=D.IsNearlyZero()?Right*(J<I?1.:-1.):D.GetSafeNormal2D();
            Offset+=Away*((78.-D.Size2D())*1.7);
        }
        P.SideStep=Dt>0?FMath::VInterpTo(P.SideStep,Offset.GetClampedToMaxSize(212.),Dt,7.f):Offset.GetClampedToMaxSize(212.);
        FVector Place=P.Position+P.SideStep;
        FVector Local=Car->GetActorTransform().InverseTransformPosition(Place);
        if(FMath::Abs(Local.X)<295&&FMath::Abs(Local.Y)<174&&FMath::Abs(Local.Z)<200){
            if(295-FMath::Abs(Local.X)<174-FMath::Abs(Local.Y))Local.X=Local.X>=0?295.:-295.;
            else Local.Y=Local.Y>=0?174.:-174.;
            Place=Car->GetActorTransform().TransformPosition(Local);
        }
        const float Angle=P.Moving?FMath::Sin(P.Phase)*18.f:0.f;
        Place.Z=(P.Moving?FMath::Abs(FMath::Sin(P.Phase))*2.f:0.f)+(P.Crossing!=2&&P.Moving?1.:13.);
        const double Limp=FMath::SmoothStep(0.f,3.f,P.Injury);
        Place.Z-=Limp*(P.Moving?FMath::Max(0.,double(FMath::Sin(P.Phase)))*5.:1.);
        StreetActors[Base]->SetWorldLocationAndRotation(Place,FRotator(-8.*Limp,Heading.Rotation().Yaw,4.*Limp));
        const bool Visible=FVector::DistSquared2D(Player,Place)>100.*100.||FMath::Abs(Player.Z-Place.Z)>255;
        if(StreetActors[Base]->IsVisible()!=Visible)StreetActors[Base]->SetVisibility(Visible,true);
        Joints[5*I]->SetRelativeRotation(FRotator(1.6*FMath::Sin(P.Phase),6.*FMath::Sin(P.Phase*.23),0));
        for(int32 K=1;K<=4;K++){
            double Swing=K==1||K==4?Angle:-Angle;
            if(K==1)Swing*=1.-.65*Limp;
            if(K==4)Swing=FMath::Lerp(Swing,-19.,Limp);
            StreetActors[Base+K]->SetRelativeRotation(FRotator(Swing,0,0));
            Joints[5*I+K]->SetRelativeRotation(FRotator(K<3?FMath::Max(0.,Swing)*1.18:-9.-FMath::Abs(Swing)*.38-(K==4?61.*Limp:0.),0,0));
        }
        Occupied|=P.Position.X>=4500&&P.Position.X<=5550&&P.Position.Y>=6800&&P.Position.Y<=7600;
    }
    auto Position=[this](double D){
        const double F=D/CabLength*1024.;
        const int32 I=FMath::FloorToInt(F);
        return FMath::Lerp(CabPath[I%1024],CabPath[(I+1)%1024],F-I)+FVector(0,0,3);
    };
    auto& Cab=StreetActors[0];
    if(Atlas->CabHull->IsSimulatingPhysics()&&Atlas->Sliding(Atlas->CabHull,Dt)){
        CabSpeed=0.;
        if(FVector::Dist2D(Player,Atlas->CabHull->GetComponentLocation())>17500.)Atlas->Recycle(Atlas->CabHull);
        return;
    }
    const FVector Delta=Player-Position(CabAt);
    const double Ahead=Delta|Cab->GetForwardVector();
    double Target=FMath::Abs(CabAt-YieldLine)<1200.?400.:800.;
    double Limit=CabLength+1000.;
    if(CabAt<=StopLine&&Avenue!=2)Limit=StopLine;
    if(CabAt<=YieldLine&&Occupied)Limit=FMath::Min(Limit,YieldLine);
    Target=FMath::Min(Target,FMath::Sqrt(560.*(Limit-CabAt)));
    if(Ahead>0.&&Ahead<1200&&FMath::Abs(Delta.Z)<260&&FMath::Abs(Delta|Cab->GetRightVector())<196.)
        Target=FMath::Min(Target,FMath::Max(0.,(Ahead-470.)*.85));
    CabSpeed=FMath::FInterpConstantTo(CabSpeed,Target,double(Dt),Target>CabSpeed?240.:510.);
    CabAt=FMath::Fmod(FMath::Min(Limit,CabAt+CabSpeed*Dt),CabLength);
    const FVector At=Position(CabAt);
    const FVector Dir=(Position(CabAt+80.)-At).GetSafeNormal2D();
    if(!Atlas->CabHull->IsSimulatingPhysics())Atlas->Deploy(Atlas->CabHull,At+FVector(0,0,54),Dir.Rotation(),CabSpeed);
    else Atlas->FollowRoute(Atlas->CabHull,At,Dir,CabSpeed,Dt);
}

void ABayMode::Atmosphere(){
    Surface->SetScalarParameterValue(TEXT("Wetness"),Raining?1.f:0.f);
    Facade->SetScalarParameterValue(TEXT("Night"),Night?1.f:0.f);
    if(PanoramicGlass)PanoramicGlass->SetScalarParameterValue(TEXT("Night"),Night?1.f:0.f);
    for(auto& Paint:CoupePaint)Paint->SetScalarParameterValue(TEXT("Night"),Night?1.f:0.f);
    Mist->GetComponent()->SetFogDensity(Raining?.049f:.019f);
    Mist->GetComponent()->SetFogInscatteringColor(Night?FLinearColor(.013f,.024f,.049f):FLinearColor(.31f,.4f,.54f));
    auto* Daylight=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Sun->SetActorRotation(Night?FRotator(-44,38,0):FRotator(-19,4,0));
    Daylight->SetEnableLightShaftOcclusion(!Night);
    Daylight->SetEnableLightShaftBloom(!Night);
    Daylight->SetOcclusionDepthRange(15500.f);
    Daylight->SetOcclusionMaskDarkness(.31f);
    Daylight->SetBloomScale(.33f);
    Daylight->SetBloomThreshold(.85f);
    Daylight->SetBloomMaxBrightness(2.5f);
    Daylight->SetBloomTint(FColor(255,218,170));
    Daylight->SetVolumetricScatteringIntensity(Night?.42f:1.93f);
    Daylight->SetIntensity(Night?.75f:Raining?5.8f:8.2f);
    Daylight->SetLightColor(Night?FLinearColor(.37f,.58f,1.f):FLinearColor(1.f,.83f,.63f));
    Daylight->SetLightSourceAngle(Night?3.f:Raining?2.1f:1.1f);
    Daylight->SetShadowAmount(Raining?.72f:.95f);
    for(auto& Lamp:Lamps)Lamp->SetVisibility(Night);
    auto* Dome=Sky->GetLightComponent();
    if(DaySky&&NightSky){
        Dome->SetCubemap(Night?NightSky.Get():DaySky.Get());
        Dome->SetSourceCubemapAngle(Night?68.f:185.f);
    }
    Dome->SetIntensity(Night?.20f:Raining?1.05f:1.20f);
    if(Clouds)Clouds->SetVisibility(true);
    if(!Raining)WaterOrigin=FIntPoint(MAX_int32,MAX_int32);
    Sky->GetLightComponent()->RecaptureSky();
}

ABayWalker::ABayWalker(){
    PrimaryActorTick.bCanEverTick=true;
    bUseControllerRotationYaw=true;
    GetCharacterMovement()->JumpZVelocity=490;
}
void ABayWalker::BeginPlay(){
    Super::BeginPlay();
    City=GetWorld()->GetAuthGameMode<ABayMode>();
    if(!City || !City->Ready)return;
    if(auto* RainMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_BayRain.M_BayRain"))){
        RainMesh=NewObject<UProceduralMeshComponent>(this);
        RainMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        RainMesh->SetCanEverAffectNavigation(false);
        RainMesh->SetCastShadow(false);
        RainMesh->SetVisibleInRayTracing(false);
        if(City->Mirror)City->Mirror->HideComponent(RainMesh);
        RainMesh->SetAbsolute(true,true,true);
        RainMesh->RegisterComponent();
        RainMesh->SetMaterial(0,RainMat);
        FRandomStream Random(51423);
        TArray<int32> Indices;
        for(int32 I=0;I<4400;I++){
            const double Radius=I<1200?650.:2050.;
            Drops.Add(Random.VRand()*Random.FRandRange(0.f,Radius));
            const int32 K=I*3;
            Indices.Append({K,K+1,K+2});
        }
        RainVertices.SetNumZeroed(Drops.Num()*3);
        RainColors.SetNumZeroed(Drops.Num()*3);
        RainMesh->CreateMeshSection(0,RainVertices,Indices,{}, {},RainColors,{},false);
    }
    Testing=FParse::Param(FCommandLine::Get(),TEXT("MidtownTest"));
    ResetAt(false);
    UE_LOG(LogTemp, Display, TEXT("Fifth Avenue player ready at %s"), *GetActorLocation().ToString());
}
void ABayWalker::UpdateRain(float Dt){
    if(!RainMesh || !City->Raining)return;
    const auto* PC=Cast<APlayerController>(Controller);
    if(!PC || !PC->PlayerCameraManager)return;
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    // Store world positions and recycle outside the camera's near and far volumes.
    // Each triangle tapers from a bright leading edge to a transparent tail.
    for(int32 I=0;I<Drops.Num();I++){
        const double Radius=I<1200?650.:2050.;
        const FVector Fall(90.+I%41,65.,-780.-I%251);
        FVector& P=Drops[I];
        P+=Fall*Dt;
        FVector Local=P-Eye;
        for(int32 J=0;J<3;J++)
            Local[J]-=2.*Radius*FMath::FloorToDouble(.5+Local[J]/(2.*Radius));
        P=Eye+Local;
        const double D=Local.Size();
        const double Fade=FMath::Clamp((D-55.)/100.,0.,1.)*FMath::Clamp((Radius-D)/(Radius*.33),0.,1.);
        const FVector Side=FVector::CrossProduct(Local,Fall).GetSafeNormal()*(.095+D*.00085);
        const int32 K=I*3;
        RainVertices[K]=Local-Side;
        RainVertices[K+1]=Local+Side;
        RainVertices[K+2]=Local-Fall*(.022+.001*(I%10));
        RainColors[K]=RainColors[K+1]=FColor(161,200,238,uint8(Fade*(I<1200?100:68)));
        RainColors[K+2]=FColor(161,200,238,0);
    }
    RainMesh->SetWorldLocation(Eye);
    RainMesh->UpdateMeshSection(0,RainVertices,{}, {},RainColors,{});
}


void ABayWalker::ResetAt(bool Race){
    auto* B=City->Body.Get();
    City->Atlas->Repair(B);
    City->Atlas->LensTime=0.f;
    if(B->IsSimulatingPhysics())B->SetSimulatePhysics(false);
    City->Car->SetActorLocationAndRotation(Parking,FRotator(0,180,0),false,nullptr,ETeleportType::TeleportPhysics);
    for(int32 I=0;I<4;I++)
        City->Wheels[I]->SetRelativeLocationAndRotation(Mounts[I]-FVector(0,0,20.5),FRotator::ZeroRotator);
    CarLights(false);
    Driving=Free=MapOpen=false;Room=0;View=0;Speed=Spin=Steer=0;
    Step=Race?0:-1;Clock=0;
    SetActorLocation(FifthSpawn,false,nullptr,ETeleportType::TeleportPhysics);
    SetActorEnableCollision(true);
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    if(Controller)Controller->SetControlRotation(FRotator(2,-137,0));
    if(Race)EnterCar();
}
void ABayWalker::EnterCar(){
    CameraReset=true;Driving=true;Orbit=0;Pitch=-12;
    GetCharacterMovement()->DisableMovement();
    SetActorEnableCollision(false);
    LastCarPosition=City->Body->GetComponentLocation();
    LastCarRotation=City->Body->GetComponentQuat();
    City->RefreshBarriers(LastCarPosition);
    City->Body->SetSimulatePhysics(true);
    City->Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
    City->Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    City->Body->WakeAllRigidBodies();
}
void ABayWalker::LeaveCar(){
    auto* B=City->Body.Get();
    GuardWalls();
    if(B->GetPhysicsLinearVelocity().Size()>175)return;
    for(double Side:{-1.,1.}){
        FVector P=B->GetComponentLocation()+B->GetRightVector()*Side*177.+FVector(0,0,60);
        if(GetWorld()->OverlapBlockingTestByChannel(P,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(43,97)))continue;
        B->SetSimulatePhysics(false);
        SetActorLocation(P);
        SetActorEnableCollision(true);
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Controller->SetControlRotation(FRotator(-8,B->GetComponentRotation().Yaw-Side*90.,0));
        Driving=false;CarLights(false);Speed=0;return;
    }
}

void ABayWalker::CarLights(bool Brake){
    Braking=Brake;
    for(auto& L:City->Headlights)L->SetVisibility(Lights);
    for(auto& L:City->Tails)L->SetIntensity(Brake?8.f:Lights?1.7f:0.f);
    City->Facade->SetScalarParameterValue(TEXT("Headlights"),Lights?1.f:0.f);
    City->Facade->SetScalarParameterValue(TEXT("Braking"),Brake?1.f:0.f);
}

void ABayWalker::Visit(){
    if(Room){
        SetActorLocation(ReturnPoint);
        SetActorEnableCollision(true);
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Room=0;
        return;
    }
    for(int32 I=0;I<2;I++){
        if(FVector::Dist2D(GetActorLocation(),Doors[I])>620.)continue;
        Room=I+1;
        ReturnPoint=GetActorLocation();
        SetActorEnableCollision(false);
        GetCharacterMovement()->DisableMovement();
        SetActorLocation(Doors[I]+Inward[I]*214.+FVector(0,0,101));
        Controller->SetControlRotation(Inward[I].Rotation());
        break;
    }
}

// Four independent ground contacts feed forces into a single Chaos rigid body.
// Distances, velocity and acceleration here use Unreal centimetres and seconds.
void ABayWalker::Drive(float Dt,int Gas,int Turn,bool Brake){
    auto* Body=City->Body.Get();
    GuardWalls();
    const FVector Up=Body->GetUpVector();
    const FVector Forward=Body->GetForwardVector();
    const FVector Origin=Body->GetComponentLocation();
    // Keep a fast body from driving into a wall between physics ticks.
    // Only absorb the approaching component, preserving glancing motion.
    FVector Velocity=Body->GetPhysicsLinearVelocity();
    FHitResult Approach;
    if(GetWorld()->SweepSingleByChannel(Approach,Origin,Origin+Velocity*Dt,Body->GetComponentQuat(),
        ECC_GameTraceChannel1,FCollisionShape::MakeBox(FVector(237,105,39)))){
        const double Closing=-(Velocity|Approach.Normal);
        if(Closing>0.){
            City->Atlas->Strike(Body,Approach.ImpactPoint,Approach.ImpactNormal,Closing);
            Velocity+=Approach.Normal*Closing*(1.-FMath::Max(0.,double(Approach.Time)-.015));
            Body->SetPhysicsLinearVelocity(Velocity);
        }
    }
    Speed=Velocity|Forward;
    if(Speed>TopSpeed)Body->SetPhysicsLinearVelocity(Velocity-Forward*(Speed-TopSpeed));
    const double Ratio=FMath::Min(1.,FMath::Abs(Speed)/TopSpeed);
    const double TargetHeight=Height==1?64.:Height==2?48.:56.-6.*Ratio;
    Steer=FMath::FInterpTo(Steer,Turn*34./(1.+5.*Ratio),double(Dt),7.7);
    Spin=FMath::Fmod(Spin-FMath::RadiansToDegrees(Speed*Dt/34.5),360.);
    const bool Stopping=Brake||Gas*Speed<-60.;
    if(Braking!=Stopping)CarLights(Stopping);
    double Accel=Stopping?FMath::Clamp(-Speed*9.,-1450.,1450.):Gas?Gas*(805.-460.*Ratio*Ratio):FMath::Clamp(-Speed*2.,-170.,170.);
    if((Speed>=TopSpeed&&Accel>0)||(Speed< -1270.&&Accel<0))Accel=0.;
    FCollisionQueryParams Params;
    Params.AddIgnoredActor(City->Car);
    Params.AddIgnoredActor(this);
    Contacts=0;
    for(int32 I=0;I<4;I++){
        const double Yaw=I<2?Steer:0.;
        const FVector Axle=Body->GetComponentTransform().TransformPosition(Mounts[I]);
        FHitResult Hit;
        double Radius=73.;
        if(GetWorld()->LineTraceSingleByChannel(Hit,Axle+Up*18.,Axle-Up*78.,ECC_Visibility,Params)&&Hit.Normal.Z>.48){
            ++Contacts;
            Radius=Hit.Distance-18.;
            const FVector Road=Hit.Normal;
            const FVector Along=FVector::VectorPlaneProject(Forward.RotateAngleAxis(Yaw,Up),Road).GetSafeNormal();
            const FVector Across=FVector::CrossProduct(Road,Along);
            const FVector V=Body->GetPhysicsLinearVelocityAtPoint(Axle);
            const double Spring=FMath::Clamp(980.+(TargetHeight-Radius)*205.-(V|Road)*22.,0.,4650.);
            const double Grip=Spring*(City->Raining?.93:1.19);
            const double Lateral=FMath::Clamp(-(V|Across)*(Brake&&I>=2?1.45:9.5),-Grip,Grip);
            const FVector DriveForce=Along*FMath::Clamp(Accel,-Grip*1.32,Grip*1.32)+Across*Lateral;
            Body->AddForceAtLocation((Road*Spring+DriveForce)*(Body->GetMass()*.25),Axle-Up*23.);
        }
        City->Wheels[I]->SetRelativeLocationAndRotation(Mounts[I]+FVector(0,0,34.5-FMath::Clamp(Radius,37.,74.)),FRotator(Spin,Yaw,0));
    }
    SetActorLocation(Origin+FVector(0,0,90));
    Controller->SetControlRotation(FRotator(0,Body->GetComponentRotation().Yaw,0));
    if(Step>=0&&Step<5){
        Clock+=Dt;
        if(FVector::Dist2D(Origin,Route[Step])<1000)++Step;
    }
}

void ABayWalker::Tick(float Dt){
    Super::Tick(Dt);
    auto* PC=Cast<APlayerController>(Controller);
    if(!PC||!City||!City->Ready)return;
    if(Testing)TestFrame();
    auto& NYC=*City->Atlas;
    NYC.UpdateCrashes(Dt);
    NYC.UpdateEffects(GetActorLocation(),Dt);
    NYC.MapInput(this,PC,Dt);
    if(MapOpen){
        if(Driving){Drive(Dt,0,0,true);UpdateChase(Dt);}
        City->UpdateRoad(Dt,GetActorLocation(),Driving,false);
        if(RainMesh)RainMesh->SetVisibility(false);
        return;
    }
    const FVector Facing=Driving?FRotator(0,City->Car->GetActorRotation().Yaw+Orbit,0).Vector():GetControlRotation().Vector();
    NYC.Stream(GetActorLocation(),Facing,Dt);
    NYC.Cars(GetActorLocation(),Facing,Dt);
    NYC.Guide(GetActorLocation(),Dt);
    City->Traffic(GetActorLocation(),Dt);
    auto Press=[PC](FKey K){return PC->WasInputKeyJustPressed(K);};
    auto Held=[PC](FKey K){return PC->IsInputKeyDown(K);};
    if(Press(EKeys::One)||Press(EKeys::Two)||(!Free&&GetActorLocation().Z< -400)){
        ResetAt(Press(EKeys::Two));return;
    }
    const bool WasHelp=Help;
    if(Press(EKeys::H)||(Help&&Press(EKeys::Escape))){
        Help=!Help;
        PC->bShowMouseCursor=Help;
        if(Help)PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false)
            .SetLockMouseToViewportBehavior(EMouseLockMode::LockOnCapture));
        else PC->SetInputMode(FInputModeGameOnly());
    }
    // F11 is handled by Unreal's viewport. Clicks use that same toggle.
    if(Help&&Press(EKeys::LeftMouseButton)&&HoverDisplay(PC)){
        if(auto* Client=GetWorld()->GetGameViewport())Client->HandleToggleFullscreenCommand();
    }
    if(Press(EKeys::K))ShakeEnabled=!ShakeEnabled;
    if(Press(EKeys::P))City->PlanarEnabled=!City->PlanarEnabled;

    if(Press(EKeys::O))AmbientOcclusion=!AmbientOcclusion;
    if(Press(EKeys::N)){City->Night=!City->Night;City->Atmosphere();}
    if(Press(EKeys::R)){City->Raining=!City->Raining;City->Atmosphere();}
    if(Press(EKeys::L)){
        Lights=!Lights;
        CarLights(Braking);
    }
    if(Press(EKeys::J))Height=(Height+1)%3;
    if(Press(EKeys::Equals)||Press(EKeys::Add))LookSensitivity=FMath::Min(1.2,LookSensitivity+.04);
    if(Press(EKeys::Hyphen)||Press(EKeys::Subtract))LookSensitivity=FMath::Max(.04,LookSensitivity-.04);
    if(Press(EKeys::C)&&Driving){CameraReset=true;View=(View+1)%3;Orbit=0;Pitch=-12;}
    if(!Free&&!Driving&&Press(EKeys::I))Visit();
    if(!Room&&!Driving&&Press(EKeys::F)){
        Free=!Free;
        SetActorEnableCollision(!Free);
        GetCharacterMovement()->SetMovementMode(Free?MOVE_Flying:MOVE_Falling);
        GetCharacterMovement()->StopMovementImmediately();
    }
    if(!Free&&!Room&&Press(EKeys::E)){
        if(Driving)LeaveCar();
        else if(FVector::Dist(GetActorLocation(),City->Car->GetActorLocation())<590.)EnterCar();
    }
    const double FrameTime=Dt/FMath::Max(.1f,UGameplayStatics::GetGlobalTimeDilation(this));
    const bool Ramp=Driving&&!MapOpen&&(Held(EKeys::T)||(Testing&&TestStep>=153&&TestStep<187));
    if(Ramp!=RampActive)SetSpeedRamp(Ramp);
    if(RampActive||RampBlend>0.){
        RampBlend=FMath::FInterpConstantTo(RampBlend,RampActive?1.:0.,FrameTime,RampActive?3.2:2.35);
        const double Smooth=RampBlend*RampBlend*(3.-2.*RampBlend);
        UGameplayStatics::SetGlobalTimeDilation(this,PreviousDilation*(1.-.65*Smooth));
    }
    City->UpdateRoad(Dt,GetActorLocation(),Driving,!Room&&!MapOpen);
    if(RainMesh)RainMesh->SetVisibility(City->Raining&&!Room&&!MapOpen);
    if(!Room&&!MapOpen)UpdateRain(Dt);
    int Gas=int(Held(EKeys::W))-int(Held(EKeys::S));
    int Turn=int(Held(EKeys::D))-int(Held(EKeys::A));
    float DX=0,DY=0;
    if(!Help&&!WasHelp)PC->GetInputMouseDelta(DX,DY);
    if(Testing){DX=DY=0;Gas=TestStep>=125&&TestStep<231?1:0;Turn=TestStep>=185&&TestStep<200?-1:0;}
    if(Driving){
        Orbit=FRotator::NormalizeAxis(Orbit+DX*LookSensitivity);
        Pitch=FMath::Clamp(Pitch+DY*LookSensitivity,-62.,24.);
        Drive(Dt,Gas,Turn,Held(EKeys::SpaceBar)||(Testing&&TestStep>=231&&TestStep<500));
        UpdateChase(Dt);
        return;
    }
    FRotator Look=PC->GetControlRotation();
    Look.Yaw+=DX*LookSensitivity;
    Look.Pitch=FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch)+DY*LookSensitivity,-86.,86.);
    PC->SetControlRotation(Look);
    const FVector Fwd=FRotator(0,Look.Yaw,0).Vector();
    const FVector Right=FVector::CrossProduct(FVector::UpVector,Fwd);
    const bool Fast=Held(EKeys::LeftShift);
    if(Room){
        const FVector Along=Inward[Room-1],Across=FVector::CrossProduct(FVector::UpVector,Along);
        const FVector D=GetActorLocation()-Doors[Room-1]+(Fwd*Gas+Right*Turn).GetSafeNormal()*Dt*328.;
        SetActorLocation(Doors[Room-1]+Along*FMath::Clamp(D|Along,96.,589.)+Across*FMath::Clamp(D|Across,-362.,362.)+FVector(0,0,101));
    }else if(Free){
        const int Up=int(Held(EKeys::E))-int(Held(EKeys::Q));
        SetActorLocation(GetActorLocation()+(Look.Vector()*Gas+Right*Turn+FVector(0,0,Up)).GetSafeNormal()*Dt*(Fast?9800.:1630.));
    }else{
        GetCharacterMovement()->MaxWalkSpeed=Fast?930:510;
        AddMovementInput(Fwd,Gas);
        AddMovementInput(Right,Turn);
        if(Press(EKeys::SpaceBar))Jump();
    }
}

void ABayWalker::SetSpeedRamp(bool Enabled){
    if(Enabled&&!RampActive)PreviousDilation=UGameplayStatics::GetGlobalTimeDilation(this);
    RampActive=Enabled;
}
void ABayWalker::EndPlay(const EEndPlayReason::Type Reason){
    if(RampBlend>0&&GetWorld())UGameplayStatics::SetGlobalTimeDilation(this,PreviousDilation);
    Super::EndPlay(Reason);
}

void ABayWalker::UpdateChase(double Dt){
    const auto* B=City->Body.Get();
    const FVector Centre=B->GetComponentLocation()+FVector(0,0,69);
    const double Yaw=B->GetComponentRotation().Yaw;
    if(CameraReset){
        CameraReset=false;
        ChaseYaw=Yaw;ChaseFocus=Centre;PrevSpeed=Speed;
        SpeedBlend=FovKick=ImpactShake=0.;
    }
    CameraTime+=Dt;
    const double Ratio=FMath::Clamp(FMath::Abs(Speed)/TopSpeed,0.,1.);
    const double Gain=FMath::Abs(Speed)-FMath::Abs(PrevSpeed);
    const double Kick=FMath::Clamp(Gain/FMath::Max(.001,Dt)/790.,0.,1.);
    if(Gain< -130.)ImpactShake=FMath::Clamp(-Gain/1600.,0.,1.);
    PrevSpeed=Speed;
    auto Ease=[Dt](double Rate){return 1.-FMath::Exp(-Rate*Dt);};
    ImpactShake*=FMath::Exp(-5.*Dt);
    SpeedBlend+=Ease(4.)*(Ratio-SpeedBlend);
    FovKick+=Ease(Kick>FovKick?10.:4.2)*(Kick-FovKick);
    const double Diff=FRotator::NormalizeAxis(Yaw-ChaseYaw);
    ChaseYaw=Yaw-FMath::Clamp(Diff*(1.-Ease(7.6)),-22.,22.);
    const FVector Target=Centre+B->GetForwardVector()*FMath::Clamp(Speed*.024,-36.,96.);
    ChaseFocus=FMath::Lerp(ChaseFocus,Target,Ease(14.));
    ChaseFocus=Centre+(ChaseFocus-Centre).GetClampedToMaxSize(136.);
}

void ABayWalker::CalcCamera(float Dt,FMinimalViewInfo& Out){
    Out.Rotation=GetControlRotation();
    Out.Location=GetActorLocation()+FVector(0,0,68);
    Out.FOV=86;
    // Both views use the same physical contact radius. Fade out before
    // distant facades and thin lane markings become subpixel features.
    Out.PostProcessBlendWeight=1.f;
    auto& PP=Out.PostProcessSettings;
    PP.bOverride_AmbientOcclusionIntensity=true;
    PP.AmbientOcclusionIntensity=AmbientOcclusion ? .9f : 0.f;
    PP.bOverride_AmbientOcclusionRadiusInWS=true;
    PP.AmbientOcclusionRadiusInWS=true;
    PP.bOverride_AmbientOcclusionRadius=true;
    PP.AmbientOcclusionRadius=105.f;
    PP.bOverride_AmbientOcclusionPower=true;
    PP.AmbientOcclusionPower=2.2f;
    PP.bOverride_AmbientOcclusionBias=true;
    PP.AmbientOcclusionBias=2.5f;
    PP.bOverride_AmbientOcclusionQuality=true;
    PP.AmbientOcclusionQuality=80.f;
    PP.bOverride_AmbientOcclusionFadeDistance=true;
    PP.AmbientOcclusionFadeDistance=5000.f;
    PP.bOverride_AmbientOcclusionFadeRadius=true;
    PP.AmbientOcclusionFadeRadius=1800.f;

    const bool Dark=City&&City->Night;
    PP.bOverride_BloomIntensity=PP.bOverride_BloomThreshold=true;
    PP.BloomIntensity=Dark?.69f:.38f;
    PP.BloomThreshold=Dark?.83f:1.32f;
    PP.bOverride_ColorContrast=PP.bOverride_ColorSaturation=true;
    PP.bOverride_ColorGammaShadows=PP.bOverride_ColorGainHighlights=true;
    PP.ColorContrast=FVector4(1.,1.,1.,Dark?1.045:1.035);
    PP.ColorSaturation=FVector4(1.,1.,1.,Dark?.95:1.025);
    PP.ColorGammaShadows=Dark?FVector4(.995,1.023,1.055,1.):FVector4(.982,1.,1.024,1.);
    PP.ColorGainHighlights=Dark?FVector4(1.04,1.01,.958,1.):FVector4(1.042,1.006,.936,1.);
    PP.bOverride_VignetteIntensity=true;
    PP.VignetteIntensity=Driving?.34f:.22f;
    PP.bOverride_DynamicGlobalIlluminationMethod=true;
    PP.DynamicGlobalIlluminationMethod=City&&City->HardwareGI?EDynamicGlobalIlluminationMethod::Lumen:EDynamicGlobalIlluminationMethod::ScreenSpace;
    PP.bOverride_LumenFinalGatherQuality=true;
    PP.LumenFinalGatherQuality=1.f;
    PP.bOverride_ReflectionMethod=true;
    PP.ReflectionMethod=EReflectionMethod::ScreenSpace;
    PP.bOverride_ScreenSpaceReflectionIntensity=PP.bOverride_ScreenSpaceReflectionQuality=true;
    PP.bOverride_ScreenSpaceReflectionMaxRoughness=true;
    PP.ScreenSpaceReflectionIntensity=Testing&&TestStep>=920&&TestStep<1040?0.f:92.f;
    PP.ScreenSpaceReflectionQuality=82.f;
    PP.ScreenSpaceReflectionMaxRoughness=.72f;
    PP.bOverride_MotionBlurAmount=true;
    PP.MotionBlurAmount=Driving?.15f+SpeedBlend*.19f:.065f;
    if(Driving){
        auto* B=City->Body.Get();
        const FVector Centre=B->GetComponentLocation()+FVector(0,0,69);
        const double BaseYaw=View==2||CameraReset?B->GetComponentRotation().Yaw:ChaseYaw;
        Out.Rotation=FRotator(Pitch,BaseYaw+Orbit,0);
        Out.FOV=(View==2?84.f:82.f)+12.*SpeedBlend+4.6*FovKick-3.5*RampBlend;
        if(View==2){
            Out.Location=B->GetComponentTransform().TransformPosition(FVector(112,0,61));
            Out.Rotation.Pitch+=8.;
        }else{
            const FVector Focus=CameraReset?Centre:ChaseFocus;
            Out.Location=Focus-Out.Rotation.Vector()*((View==0?700.:1010.)+55.*SpeedBlend)+FVector(0,0,View==0?25.:125.);
            FCollisionQueryParams Params;
            Params.AddIgnoredActor(this);
            Params.AddIgnoredActor(City->Car);
            FHitResult Hit;
            if(GetWorld()->SweepSingleByChannel(Hit,Centre,Out.Location,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(18.),Params))
                Out.Location=Hit.Location+Hit.Normal*5.;
        }
        if(ShakeEnabled&&!MapOpen){
            const double Noise=SpeedBlend*SpeedBlend*.21+FovKick*.037+ImpactShake*1.75;
            auto Jitter=[this](float Offset){return FMath::PerlinNoise1D(float(CameraTime*20.)+Offset);};
            Out.Rotation.Pitch+=Jitter(42.5)*Noise;
            Out.Rotation.Yaw+=Jitter(73.3f)*Noise*.71;
            Out.Rotation.Roll=Jitter(3.1f)*Noise*.62-FMath::Clamp(Steer*SpeedBlend*.19,-1.6,1.6);
            Out.Location.Z+=Jitter(15.8f)*Noise*3.;
        }
    }
    if(MapOpen){
        Out.Location=GetActorLocation()+FVector(0,0,79000);
        Out.Rotation=FRotator(-90,0,0);
        Out.FOV=72;
    }else if(City&&City->Ready)City->ReflectRoad(Out);
}

void ABayWalker::ImpactTest(FVector StartPoint,float Yaw,double InitialSpeed){
    ResetAt(false);
    City->Car->SetActorLocationAndRotation(StartPoint,FRotator(0,Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
    EnterCar();
    City->Body->SetPhysicsLinearVelocity(City->Body->GetForwardVector()*InitialSpeed);
}

void ABayWalker::TestFrame(){
    ++TestStep;
    auto Shot=[this](const TCHAR* Name){
        if(auto* PC=Cast<APlayerController>(Controller)){
            if(PC->PlayerCameraManager)UE_LOG(LogTemp,Display,TEXT("View %s: %.1f FOV, %.2f time, planar %d, wave cells %d"),Name,PC->PlayerCameraManager->GetFOVAngle(),UGameplayStatics::GetGlobalTimeDilation(this),City->Mirror->IsVisible()?1:0,City->Water.Num());
        }
        FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/Name),true,false);
        UE_LOG(LogTemp,Display,TEXT("Midtown test %s, walker %s, car %s, speed %.1f, contacts %d"),Name,
            *GetActorLocation().ToString(),*City->Car->GetActorLocation().ToString(),Speed,Contacts);
    };
    if(City->DebugImpacts){
        auto& A=*City->Atlas;
        auto& Lead=A.Fleet[0];
        auto* Target=CastChecked<UBoxComponent>(Lead.Root);
        if(TestStep==4){
            Free=true;SetActorEnableCollision(false);GetCharacterMovement()->DisableMovement();
            SetActorLocation({3170.,8410.,105.});Controller->SetControlRotation(FRotator(-16,90,0));
        }
        if(TestStep==40)Shot(TEXT("Photon.png"));
        if(TestStep==44){
            ImpactTest(FVector(10400,8260,58),180.,2050.);
            A.Recycle(Target);Lead.Link=A.LocalLink?A.LocalLink:1;
            A.Deploy(Target,{9120,8210,60},FRotator(0,180,0),0.);
            A.ChassisStates.FindChecked(Target).Coast=5.;
        }
        if(TestStep==112){
            UE_LOG(LogTemp,Display,TEXT("Crash check: target moved %.1f cm, traffic dents %d, Tesla dents %d, wheels grounded %d, cab sim %d"),
                FVector::Dist2D(Target->GetComponentLocation(),FVector(9120,8210,60)),
                A.ChassisStates.FindChecked(Target).Blows,A.ChassisStates.FindChecked(City->Body).Blows,Contacts,int(A.CabHull->IsSimulatingPhysics()));
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("VehicleCheck"))){
        if(TestStep==4){
            Free=true;SetActorEnableCollision(false);
            GetCharacterMovement()->DisableMovement();
            SetActorLocation({3410.,8480.,329.});
            Controller->SetControlRotation((Parking+FVector(0,0,43)-GetActorLocation()-FVector(0,0,68)).Rotation());
        }
        if(TestStep==67)Shot(TEXT("RoofNight.png"));
        if(TestStep==70){City->Night=false;City->Raining=false;City->Atmosphere();}
        if(TestStep==109)Shot(TEXT("RoofDay.png"));
        if(TestStep>=112){
            for(auto& Vehicle:City->Atlas->Fleet)if(Vehicle.Link&&Vehicle.Detailed){
                auto* Car=Vehicle.Root;
                FVector Eye=Car->GetComponentLocation()+Car->GetForwardVector()*327.-Car->GetRightVector()*357.+FVector(0,0,164);
                SetActorLocation(Eye-FVector(0,0,68));
                Controller->SetControlRotation((Car->GetComponentLocation()-Eye).Rotation());break;
            }
        }
        if(TestStep==153)Shot(TEXT("TrafficPBR.png"));
        if(TestStep>=165)FPlatformMisc::RequestExit(false);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("CityCheck"))){
        auto& A=*City->Atlas;
        switch(TestStep){
            case 48:Shot(TEXT("NYCStreet.png"));break;
            case 53:
                MapOpen=true;A.Navigate(GetActorLocation(),A.NearestNode({-675000,550000,0}));break;
            case 56:A.Fit();break;
            case 65:Shot(TEXT("NYCMap.png"));break;
            case 71:A.Span=130000.;A.Focus=GetActorLocation();break;
            case 78:Shot(TEXT("NYCGPS.png"));break;
            case 84:{
                MapOpen=false;
                auto& P=City->People[0];P.From=P.Position=FVector(2500,8785,0);P.To=FVector(2700,8785,0);
                P.Moving=false;P.Delay=60;P.SideStep=FVector::ZeroVector;
                ImpactTest(Parking,180,1450.);break;
            }
            case 117:Shot(TEXT("NYCDrive.png"));break;
            case 125:{
                FHitResult Hit;
                bool Stop=GetWorld()->LineTraceSingleByChannel(Hit,FVector(0,8800,50),FVector(0,9330,50),ECC_GameTraceChannel1);
                UE_LOG(LogTemp,Display,TEXT("NYC check bollard %d impacts %d cars %d trips %d billboards %d"),Stop,A.ReactionCount,A.Fleet.Num(),A.Trips,A.BillboardCount);
                A.Travel(this);break;
            }
            case 198:Shot(TEXT("NYCBrooklyn.png"));break;
            case 211:UE_LOG(LogTemp,Display,TEXT("NYC check tiles %d traffic links %d ground contacts %d"),A.Chunks.Num(),A.Nearby.Num(),Contacts);FPlatformMisc::RequestExit(false);break;
        }
        return;
    }
    if(TestStep>500&&TestStep<620&&Driving){
        const FVector At=City->Car->GetActorLocation();
        const double Gap=TestStep<=540?At.Y-6655:TestStep<=580?At.X-3068:9600-At.Y;
        if(Gap<215)UE_LOG(LogTemp,Error,TEXT("Impact regression: frame %d, wall clearance %.1f"),TestStep,Gap);
    }
    switch(TestStep){
        case 75: Shot(TEXT("Street.png"));break;
        case 85: EnterCar();break;
        case 120: Shot(TEXT("Lights.png"));break;
        case 180: Shot(TEXT("Drive.png"));break;
        case 230: Shot(TEXT("Turn.png"));break;
        case 265: ResetAt(false);SetActorLocation(Doors[0]+FVector(0,325,100));Visit();break;
        case 290: Shot(TEXT("Lobby.png"));break;
        case 300: ResetAt(false);City->Night=false;City->Atmosphere();break;
        case 330: Shot(TEXT("Day.png"));break;
        case 345: ResetAt(false);City->Night=true;City->Atmosphere();SetActorLocation(Doors[1]+FVector(325,0,100));Visit();break;
        case 375: Shot(TEXT("Cafe.png"));break;
        case 380: ResetAt(true);Orbit=66.;break;
        case 420: Shot(TEXT("Side.png"));break;
        case 430: ResetAt(false);Free=true;GetCharacterMovement()->DisableMovement();SetActorLocation(FVector(3880,8540,430));Controller->SetControlRotation(FRotator(-11,-28,0));break;
        case 455: Shot(TEXT("Crossing.png"));break;
        case 460: MapOpen=true;break;
        case 490: Shot(TEXT("Map.png"));break;
        case 500: ImpactTest(FVector(0,8540,56),-90,TopSpeed);break;
        case 538: Shot(TEXT("LobbyImpact.png"));break;
        case 540: ImpactTest(FVector(4750,-6400,56),0,-TopSpeed);break;
        case 578: Shot(TEXT("CafeImpact.png"));break;
        case 580: ImpactTest(FVector(7600,8170,56),90,TopSpeed);break;
        case 618: Shot(TEXT("BuildingImpact.png"));break;
        case 620: ResetAt(false);Free=true;GetCharacterMovement()->DisableMovement();SetActorLocation(FVector(-2430,8500,245));Controller->SetControlRotation(FRotator(4,203,0));break;
        case 650: Shot(TEXT("Signs.png"));break;
        case 660: {
            const auto* Walker=City->StreetActors[11+5*17].Get();
            const FVector Target=Walker->GetComponentLocation()+FVector(0,0,138);
            const FVector Eye=Target+Walker->GetForwardVector()*215.+Walker->GetRightVector()*80.;
            SetActorLocation(Eye-FVector(0,0,68));
            Controller->SetControlRotation((Target-Eye).Rotation());break;
        }
        case 669: Shot(TEXT("Pedestrian.png"));break;
        case 680: {
            ResetAt(false);City->Night=false;City->Raining=false;City->Atmosphere();
            Free=true;GetCharacterMovement()->DisableMovement();
            SetActorLocation(FVector(3150,8310,156));
            Controller->SetControlRotation(FRotator(13,-169,0));break;
        }
        case 740: Shot(TEXT("Sun.png"));break;
        case 745: SetActorLocation(FVector(2340,8520,13150));Controller->SetControlRotation(FRotator(8,164,0));break;
        case 805: Shot(TEXT("Sky.png"));break;
        case 810: {
            ResetAt(false); City->Night=true;City->Raining=true; City->Atmosphere();
            Free=true;GetCharacterMovement()->DisableMovement();
            SetActorLocation(FVector(2560,8270,65));Controller->SetControlRotation(FRotator(-13,40,0));break;
        }
        case 865: Shot(TEXT("Pavement.png"));break;
        case 871: City->PlanarEnabled=false;break;
        case 910: Shot(TEXT("SSROnly.png"));break;
        case 920: City->PlanarEnabled=true;Controller->SetControlRotation(FRotator(-31,86,0));break;
        case 973: Shot(TEXT("PlanarOnly.png"));break;
        case 981: City->PlanarEnabled=false;break;
        case 1032: Shot(TEXT("NoReflections.png"));break;
        case 1040: City->PlanarEnabled=true;ImpactTest(FVector(12800,8270,56),180,4640.);break;
        case 1070: Shot(TEXT("HighSpeed.png"));break;
        case 1100: FPlatformMisc::RequestExit(false);break;
    }
}

void ABayHUD::DrawHUD(){
    Super::DrawHUD();
    auto* P=Cast<ABayWalker>(GetOwningPawn());
    if(!Canvas||!P||!P->City||!P->City->Ready)return;
    const FLinearColor Ice(.36f,.81f,.95f),Gold(1,.69f,.32f),White(.89f,.94f,.99f),Panel(.006f,.013f,.025f,.83f);
    const float W=Canvas->SizeX,H=Canvas->SizeY;
    if(!P->MapOpen&&P->Driving)P->City->Atlas->DrawLens(this,W,H);
    if(P->City->Atlas)P->City->Atlas->Draw(this,P,W,H);
    if(P->MapOpen)return;
    auto Label=[&](FString S,float X,float Y,FLinearColor Color,float Scale=1.03f){
        DrawText(S,Color,X,Y,nullptr,Scale);
    };
    const FVector At=P->GetActorLocation();
    FString Mode=P->Driving?TEXT("DRIVE"):P->Free?TEXT("FREECAM"):P->Room?TEXT("INTERIOR"):TEXT("WALK");
    FString Action=TEXT("F   Freecam");
    if(P->Driving)Action=FString::Printf(TEXT("%03.0f MPH     %s"),FMath::Abs(P->Speed)/44.704,
        P->Height==0?TEXT("AUTO"):P->Height==1?TEXT("LIFT"):TEXT("LOW"));
    else if(P->Room)Action=TEXT("I   Return to street");
    else if(P->Free)Action=TEXT("Q / E   Down / up");
    else if(FVector::Dist(At,P->City->Car->GetActorLocation())<590.)Action=TEXT("E   Enter car");
    else for(FVector Door:Doors)if(FVector::Dist2D(At,Door)<620.)Action=TEXT("I   Enter building");
    DrawRect(Panel,20,20,222,66);
    DrawRect(Ice,20,20,3,66);
    Label(TEXT("MIDTOWN   /   ")+Mode,36,30,Ice,1.12f);
    Label(Action,36,56,White,1.1f);
    if(P->Step>=0){
        DrawRect(Panel,W*.5f-136,20,272,44);
        if(P->Step<5){
            const FVector Goal=Route[P->Step]+FVector(0,0,200);
            const double Angle=FRotator::NormalizeAxis((Goal-At).Rotation().Yaw-P->GetControlRotation().Yaw);
            Label(FString::Printf(TEXT("%d / 5    %.0f m    %s      %.1f s"),P->Step+1,FVector::Dist2D(At,Goal)/100.,
                Angle>18?TEXT("RIGHT"):Angle< -18?TEXT("LEFT"):TEXT("AHEAD"),P->Clock),W*.5f-119,33,Gold);
            const FVector Mark=Project(Goal);
            if(Mark.Z>0)DrawRect(Gold,Mark.X-5,Mark.Y-5,10,10);
        }else Label(FString::Printf(TEXT("CIRCUIT COMPLETE    %.2f s"),P->Clock),W*.5f-117,33,Gold);
    }

    DrawRect(Panel,20,H-54,670,34);
    const bool Full=InFullscreen(GetWorld());
    if(W>875){
        DrawRect(Panel,W-184,H-54,164,34);
        Label(Full?TEXT("F11   Exit fullscreen"):TEXT("F11   Fullscreen"),W-170,H-45,Ice);
    }
    Label(TEXT("WASD   Move      R   Rain      N   Time      L   Headlights      M   Map      1   Reset      2   Circuit      H   Controls"),34,H-45,White);
    if(P->RampBlend>.02)Label(FString::Printf(TEXT("SPEED RAMP   %.2fx"),UGameplayStatics::GetGlobalTimeDilation(P)),W-186,36,Gold);
    if(P->Help){
        DrawRect(Panel,20,94,338,250);
        Label(TEXT("E   Enter or exit a stopped car"),35,108,Gold);
        Label(TEXT("C   Camera       J   Air suspension"),35,134,White);
        Label(TEXT("Space   Brake or jump      Shift   Sprint"),35,160,White);
        Label(TEXT("F   Fly      Q / E   Down / up      I   Interior"),35,186,White);
        Label(TEXT("+ / -   Look speed      O   Ambient occlusion"),35,212,White);
        Label(FString::Printf(TEXT("Hold T   Speed ramp      K   Shake %s"),P->ShakeEnabled?TEXT("on"):TEXT("off")),35,238,White);
        Label(FString::Printf(TEXT("P   Planar reflections %s"),P->City->PlanarEnabled?TEXT("on"):TEXT("off")),35,264,White);
        const bool Hot=HoverDisplay(Cast<APlayerController>(P->GetController()));
        const FLinearColor Ink=Hot?Panel:Ice;
        const FVector2D O=DisplayButton.Min,D=DisplayButton.GetSize();
        DrawRect(Hot?Ice:FLinearColor(.022f,.116f,.165f,.98f),O.X,O.Y,D.X,D.Y);
        for(int32 I:{-1,1})for(int32 J:{-1,1}){
            const float X=O.X+22+I*(Full?3:8),Y=O.Y+18+J*(Full?2:6);
            DrawLine(X,Y,X+I*(Full?5:-5),Y,Ink,1.75f);
            DrawLine(X,Y,X,Y+J*(Full?4:-4),Ink,1.75f);
        }
        Label(Full?TEXT("Exit fullscreen"):TEXT("Fullscreen"),O.X+44,O.Y+10,Ink,1.13f);
        Label(TEXT("F11"),O.X+D.X-42,O.Y+10,Ink,1.07f);
    }
}
