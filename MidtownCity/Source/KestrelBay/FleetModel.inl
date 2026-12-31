// One runtime actor class, fourteen editable child Blueprints. Keep the
// reference stations separate from the material and collision configuration.
namespace Motor {
static const TCHAR* const Codes[]={TEXT("Electric"),TEXT("Roadster"),TEXT("Town"),TEXT("Taxi"),TEXT("Patrol"),TEXT("Grand"),TEXT("Crew"),TEXT("Cargo"),TEXT("BoxTruck"),TEXT("Transit"),TEXT("Medic"),TEXT("Engine"),TEXT("Hybrid"),TEXT("Luxe")};
static_assert(UE_ARRAY_COUNT(Codes)==Count);
static bool ReadSockets(const TArray<uint8>& Bytes,FVector (&Pins)[36],int32& Sections){
    if(Bytes.Num()<444||FMemory::Memcmp(Bytes.GetData(),"MTR3",4))return false;
    int32 Sockets=0;
    FMemory::Memcpy(&Sections,Bytes.GetData()+4,4);
    FMemory::Memcpy(&Sockets,Bytes.GetData()+8,4);
    if(Sockets!=36||Sections<1||Sections>96)return false;
    for(int I=0;I<36;I++){
        FVector3f Loc;
        FMemory::Memcpy(&Loc,Bytes.GetData()+12+I*12,12);
        Pins[I]=FVector(Loc);
        if(Pins[I].ContainsNaN()||Pins[I].SizeSquared()>2000000.)return false;
    }
    return true;
}
}
void AMidtownVehicle::ApplyFleetDefaults(int32 Slot){
    using namespace Motor;
    if(Slot<0||Slot>=Count)return;
    const auto& D=Spec(Kind(Slot));
    ModelId=Slot;VehicleName=D.Name;MassKg=D.Kg;PeakTorque=D.Torque;FinalDrive=D.FinalDrive;
    TopMph=D.SpeedMph;SteeringLimit=D.Lock;SpringRate=D.Spring;DamperRate=D.Damping;
    WheelRadius=D.Radius;Wheelbase=D.Base;WheelTrack=D.Track;FrontAxle=D.Axle(0);
    FrontWeight=D.FrontWeight;DoorDegrees=D.CabOver()?74.f:64.f;
    BodyMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Fleet.M_Fleet"));
    GlassMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_FleetGlass.M_FleetGlass"));
    CollisionExtent=FVector(D.Length*.489,D.Width*.492,D.Rest-16.);
    CenterOffset=FVector(0.,0.,-D.Rest*.12);AudioGain=D.Heavy()?.89f:1.f;
    CameraOffset=FVector::ZeroVector;
    if(D.CabOver())CameraOffset=FVector(-8.,0.,0.);
    if(Slot==Electric)CameraOffset=FVector(-3.,0.,0.);
    DriverSeat=D.HipPoint()+Z*D.Rest;
    Pivots.Reset();LampSockets.Reset();
    if(Slot>=Town){
        MeshSource=FString::Printf(TEXT("Bay/Fleet/%s.bin"),Codes[Slot]);
        TArray<uint8> Raw;FVector Pins[36];int Sections=0;
        if(FFileHelper::LoadFileToArray(Raw,*(FPaths::ProjectContentDir()/MeshSource))&&ReadSockets(Raw,Pins,Sections)){
            DriverSeat=Pins[31];
            for(int I=1;I<=6;I++)Pivots.Add(Pins[I]);
            for(int I=32;I<36;I++)LampSockets.Add(Pins[I]);
        }
    }else{
        MeshSource=Slot==Electric?TEXT("Bay/Midtown.bin"):TEXT("Bay/CoupeDetail.bin");
        for(int I=0;I<4;I++)Pivots.Emplace(I<2?D.DoorX():D.Pillar,(I%2?1.:-1.)*(D.Width*.5-5.),D.Belt-22.);
        Pivots.Emplace(D.Dash+13.,0.,D.Belt-5.);Pivots.Emplace(D.Back-5.,0.,D.Belt-2.);
        for(int I=0;I<4;I++)LampSockets.Emplace((I<2?1.:-1.)*D.Length*.49,(I%2?1.:-1.)*D.Width*.37,I<2?66.:82.);
    }
    PassengerSeat=DriverSeat;PassengerSeat.Y*=-1;
    if(Slot==Taxi)PassengerSeat.X-=98.;
    if(Slot==Transit)PassengerSeat=FVector(188.,71.,88.);
}

namespace Motor {
static TArray<TFuture<TArray<uint8>>> PendingModels;
static TArray<TArray<uint8>> ModelBytes;
static bool Prepare(ABayMode& G){
    PendingModels.Reset();ModelBytes.Reset();
    ModelBytes.SetNum(Count);G.VehicleClasses.Reset();
    for(int I=0;I<Count;I++){
        FString Path=FString::Printf(TEXT("/Game/Vehicles/BP_%s.BP_%s_C"),Codes[I],Codes[I]);
        UClass* C=LoadClass<AMidtownVehicle>(nullptr,*Path);
        if(!C||C->GetDefaultObject<AMidtownVehicle>()->ModelId!=I){
            UE_LOG(LogTemp,Error,TEXT("Missing or mismatched fleet Blueprint %s"),*Path);return false;
        }
        G.VehicleClasses.Add(C);
        if(I<Town)continue;
        FString File=FPaths::ProjectContentDir()/C->GetDefaultObject<AMidtownVehicle>()->MeshSource;
        PendingModels.Add(Async(EAsyncExecution::ThreadPool,[File](){
            TArray<uint8> Bytes;FFileHelper::LoadFileToArray(Bytes,*File);return Bytes;
        }));
    }
    return true;
}
static bool FinishLoad(){
    for(int I=Town;I<Count;I++){
        auto& Bytes=ModelBytes[I];
        Bytes=PendingModels[I-Town].Get();
        FVector Sockets[36];int32 N;
        if(!ReadSockets(Bytes,Sockets,N))return false;
        int64 At=444;
        for(int J=0;J<N;J++){
            if(At+12>Bytes.Num())return false;
            uint32 Trio[3];FMemory::Memcpy(Trio,Bytes.GetData()+At,12);
            const int64 V=Trio[1],T=Trio[2];
            if(Trio[0]>96||V<3||T<3||T%3||V>750000||T>3000000)return false;
            At+=12+V*24+T*4;
        }
        if(At!=Bytes.Num())return false;
    }
    PendingModels.Reset();return true;
}
static void Configure(FRig& R,AMidtownVehicle& A){
    auto& D=R.Configuration;
    D=Spec(Kind(A.ModelId));R.Data=&D;
    D.Kg=A.MassKg;D.Torque=A.PeakTorque;D.FinalDrive=A.FinalDrive;D.SpeedMph=A.TopMph;
    D.Lock=A.SteeringLimit;D.Spring=A.SpringRate;D.Damping=A.DamperRate;
    D.FrontWeight=A.FrontWeight;D.Radius=A.WheelRadius;D.Base=A.Wheelbase;
    D.Nose=D.Length*.5-A.FrontAxle;D.Track=A.WheelTrack;D.Gain=A.AudioGain;D.MassShift=A.CenterOffset;
    D.SeatAnchor=A.DriverSeat;D.Hip=A.DriverSeat.Z;D.HingeAngle=A.DoorDegrees;
    D.PassengerAnchor=A.PassengerSeat;D.CameraOffset=A.CameraOffset;
}
struct FVertexRecord {
    int16 P[3];int8 N[3];uint8 C[4],Tile;
    uint16 UV[2];int8 T[4];uint8 Rough,Pad;
};
static_assert(sizeof(FVertexRecord)==24);
static UProceduralMeshComponent* PanelMesh(USceneComponent* Parent,UMaterialInterface* Mat,FVector Point){
    auto* M=NewObject<UProceduralMeshComponent>(Parent->GetOwner());
    M->SetupAttachment(Parent);M->SetRelativeLocation(Point);
    M->SetMobility(EComponentMobility::Movable);M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    M->SetCanEverAffectNavigation(false);M->SetMaterial(0,Mat);
    return M;
}
static void ImportedBody(FRig& R,AMidtownVehicle& A,FBodyDesigner& B){
    auto& D=*R.Data;
    auto& Raw=ModelBytes[int(D.Type)];
    int Sections=0;
    ReadSockets(Raw,R.Socket,Sections);R.Imported=true;
    auto& P=R.Socket;FVector Floor=Z*D.Rest;
    if(A.Pivots.Num()==6)for(int I=0;I<6;I++)P[I+1]=A.Pivots[I];
    if(A.LampSockets.Num()==4)for(int I=0;I<4;I++)P[I+32]=A.LampSockets[I];
    USceneComponent* Parent[24]{};
    for(int I=0;I<24;I++)Parent[I]=R.Root;
    for(int I=0;I<4;I++){
        R.Doors[I]->SetRelativeLocation(P[I+1]-Floor);
        Parent[I+1]=R.Doors[I];R.DoorHandle[I]=P[24+I]-Floor;
        auto& Tire=R.Tires[I];
        Tire.Pivot=Joint(R.Root,D.Mount(I)+Z*(D.Radius-D.Rest));
        Tire.Rotor=Parent[I+7]=Joint(Tire.Pivot,FVector::ZeroVector);
    }
    Parent[5]=R.Hood;Parent[6]=R.Trunk;
    R.Hood->SetRelativeLocation(P[5]-Floor);R.Trunk->SetRelativeLocation(P[6]-Floor);
    R.Steering=Parent[11]=Joint(R.Root,P[11]-Floor);
    R.ColumnTilt=D.CabOver()?32.:22.;
    if(D.Type==Transit)R.ColumnTilt=42.;
    for(int I=0;I<2;I++){
        R.Wipers[I]=Parent[12+I]=Joint(R.Root,P[12+I]-Floor);
        if(P[14+I].IsZero())P[14+I]=D.HipPoint()+Floor+FVector(55.,I?11.:-4.,-10.);
        R.Pedals[I]=Parent[14+I]=Joint(R.Root,P[14+I]-Floor);
        if(D.Type==Transit){
            FSurface T;T.Rod({0,0,0},{-10.,0.,-11.},1.12,Metal);
            T.Pad({-11.,0.,-11.},{1.8,4.2,5.2},Rubber,.42,12,6);T.Put(R,R.Pedals[I]);
        }
    }
    for(int I=18;I<24;I++)if(!P[I].IsZero())R.ExtraLeaves[I-18]=Parent[I]=Joint(R.Root,P[I]-Floor);
    const uint8* Ptr=Raw.GetData()+444;
    for(int J=0;J<Sections;J++){
        int32 Meta[3];FMemory::Memcpy(Meta,Ptr,12);Ptr+=12;
        const int K=Meta[0]%32,V=Meta[1],T=Meta[2];
        const bool Pane=(Meta[0]&32)!=0,Far=Meta[0]>=64;
        check(K<24);
        auto* Target=Parent[K];
        const FVector Base=Target==R.Root?Floor:P[K];
        FProcMeshSection Sec;
        Sec.ProcVertexBuffer.SetNumUninitialized(V);
        Sec.ProcIndexBuffer.SetNumUninitialized(T);
        for(int I=0;I<V;I++,Ptr+=24){
            FVertexRecord Data;FMemory::Memcpy(&Data,Ptr,24);
            auto& U=Sec.ProcVertexBuffer[I];
            U.Position=FVector(Data.P[0],Data.P[1],Data.P[2])*.025-Base;
            U.Normal=FVector(Data.N[0],Data.N[1],Data.N[2]).GetSafeNormal();
            U.Color=Data.C[3]==33?R.Paint:FColor(Data.C[0],Data.C[1],Data.C[2],Data.C[3]);
            FFloat16 X0,Y0;X0.Encoded=Data.UV[0];Y0.Encoded=Data.UV[1];
            U.UV0=FVector2D(X0.GetFloat(),Y0.GetFloat());
            U.UV1=FVector2D(Data.Tile,Data.Rough/255.);
            U.UV2=U.UV3=FVector2D::ZeroVector;
            U.Tangent=FProcMeshTangent(FVector(Data.T[0],Data.T[1],Data.T[2]).GetSafeNormal(),Data.T[3]<0);
            Sec.SectionLocalBox+=U.Position;
        }
        FMemory::Memcpy(Sec.ProcIndexBuffer.GetData(),Ptr,T*4);Ptr+=T*4;
        for(uint32 At:Sec.ProcIndexBuffer)check(At<uint32(V));
        auto* Mesh=PanelMesh(Target,Pane?R.Glass:R.Finish,FVector::ZeroVector);
        Mesh->SetProcMeshSection(0,Sec);
        Mesh->SetCastShadow(!Pane);
        if(Pane)Mesh->SetTranslucentSortPriority(1);
        Mesh->SetVisibility(!Far);
        if(Far){R.DistanceMesh.Add(Mesh);Mesh->SetVisibleInRayTracing(false);}
        else{
            R.FullMesh.Add(Mesh);
            if(Pane)R.Windows.Add(Mesh);
            else if(K<7||K==16||K==17||K>=18)R.Panels.Add(Mesh);
            if(K==16||K==17)R.Bumper[K-16]=Mesh;
        }
        Mesh->RegisterComponent();
    }
    for(int I=0;I<2;I++){
        R.Head[I]=Beam(R.Root,P[32+I]-Floor,true);
        R.Head[I]->SetCastShadows(false);R.Head[I]->SetCastVolumetricShadow(false);
        auto* L=NewObject<UPointLightComponent>(&A);
        L->SetupAttachment(R.Root);L->SetRelativeLocation(P[34+I]-Floor);
        L->SetCastShadows(false);L->SetAttenuationRadius(280.f);
        L->SetIntensityUnits(ELightUnits::Candelas);L->RegisterComponent();R.Tail[I]=L;
        double Scale=D.Heavy()?1.6:1.;
        FVector Pos=P[28+I];
        if(Pos.IsNearlyZero())Pos=FVector(D.Dash-26.,(I?1.:-1.)*(D.Width*.5+9.),D.Belt+8.);
        B.Mirror(R.Doors[I],Pos-P[I+1]-X*1.45,Y*7.65*Scale,Z*4.55*Scale,I);
        R.Detail.Add(R.SideFaces[I]);
    }
    // Mounts follow the seat and column, independent of the camera offset.
    const FVector Eye=P[31]+FVector(-7.,0,FMath::Min(70.,D.Height-D.Hip-16.));
    const FVector Foot=P[0].IsNearlyZero()?Eye+FVector(61.,43.,15.):P[0];
    const FVector Top=Foot-FVector(6.,D.Heavy()?5.:3.,4.);
    FSurface Mount;
    Mount.Pad(Top,{2.,12.6,3.8},Black,.34);
    Mount.Pad(Foot,{1.6,2.1,1.6},Black,.52,12,6);
    Mount.Rod(Top+Z*1.5,Foot,1.06,Black);
    B.Mirror(R.Root,Top-Floor-X*2.17,Y*11.4,Z*3.05,2);
    R.Detail.Add(R.MirrorFace);
    R.Dome=NewObject<UPointLightComponent>(&A);
    R.Dome->SetupAttachment(R.Root);R.Dome->SetRelativeLocation(D.Eye()+FVector(-6.,24.,9.));
    R.Dome->SetCastShadows(false);R.Dome->SetIntensityUnits(ELightUnits::Candelas);
    R.Dome->SetLightColor(FLinearColor(1.f,.78f,.51f));R.Dome->SetAttenuationRadius(163.f);R.Dome->SetIntensity(0);R.Dome->RegisterComponent();

    // The display and animated pointer sit on the donor's physical dash.
    FVector Dash=P[30];
    if(Dash.IsNearlyZero())Dash=Eye+FVector(56.,25.,-27.);
    if(D.CabOver())Dash=Eye+FVector(58.,38.,-26.);
    if(D.Type==Cargo)Dash.Y=-8.;
    if(D.Type==Crew)Dash.Z+=3.;
    Dash.X-=2.;
    double Scale=D.CabOver()?.89:.82;
    Mount.Pad(Dash+X*.56,{1.26,17.3*Scale,9.6*Scale},Black,.21,18,9);
    Mount.Rod(Dash+X*1.,Dash+X*9.-Z*9.,1.66,Steel);
    R.Display=PanelMesh(R.Root,R.Finish,Dash-Floor-X*.96);
    R.Display->SetCastShadow(false);R.Display->SetRelativeScale3D(FVector(Scale));
    R.Display->RegisterComponent();R.Detail.Add(R.Display);Instruments(R,false);

    const bool Work=D.Heavy()||D.Type==Cargo;
    const double Dial=Work?7.8:6.65;
    const FColor Mark=D.Plant==Mixed?FColor(62,201,189,105):
        D.Type==Patrol?FColor(123,182,255,105):Work?FColor(245,178,85,105):FColor(196,214,242,105);
    const FVector Pod=P[11]+FVector(Work?12.:10.,0,Work?17.:16.);
    Mount.Pad(Pod+X*3.,{4.,Dial*2.38,Dial*1.33},Rubber,.27,20,8);
    for(int I=0;I<2;I++){
        const FVector Face=Pod-X*1.2+Y*((I?1.:-1.)*Dial*1.07);
        Mount.Rod(Face+X*1.3,Face,Dial,Black,28);
        Mount.Ring(Face,X,Dial,.24,Steel,28);
        for(int J=0;J<=20;J++){
            const double T=FMath::DegreesToRadians(-122.+12.2*J);
            const FVector N=Y*FMath::Sin(T)+Z*FMath::Cos(T);
            const FVector At=Face-X*.23;
            Mount.Rod(At+N*Dial*(J%2?.78:.68),At+N*Dial*.91,.145,
                      !I&&J>=17?FColor(255,55,21,105):Mark,5);
        }
        R.Needle[I]=Joint(R.Root,Face-Floor-X*.61);
        FSurface Hand;
        Hand.Rod({0.,0.,-1.4},{0.,0.,Dial*.76},.29,FColor(255,61,25,105),7,.12);
        Hand.Rod(X*.25,-X*.39,.84,Metal,12);
        Hand.Put(R,R.Needle[I],FVector::ZeroVector,false,false,true);
    }
    if(D.Type==Transit){
        R.Destination=PanelMesh(R.Root,R.Finish,{D.Length*.5+2.,0.,257.-D.Rest});
        R.Destination->SetRelativeRotation(FRotator(0,180,0));
        R.Destination->SetCastShadow(false);R.Destination->RegisterComponent();
    }
    if(D.Type==Cargo){
        // Steel shelving and ratchet rails replace the medical donor's kit.
        for(double S:{-1.,1.}){
            for(double H:{86.,137.,189.}){
                Mount.Pad({-118.,S*75.,H},{148.,16.,1.2},Steel,.17,20,7);
                Mount.Rod({-261.,S*59.,H+4.},{26.,S*59.,H+4.},1.6,Metal);
            }
            for(double U:{-263.,-121.,28.})Mount.Rod({U,S*85.,65.},{U,S*85.,238.},2.6,Metal);
        }
    }
    Mount.Put(R,R.Root,Floor,false,false,true);
}
}
