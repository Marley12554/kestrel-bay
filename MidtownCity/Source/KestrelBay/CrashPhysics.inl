// All vehicles use Chaos contacts. AI only supplies a drive velocity until
// impact. It cannot overwrite a skid, a rebound or an off-axis rotation.
    struct FCrush {
        UBoxComponent* Hull=nullptr;
        Motor::FRig* Unit=nullptr;
        TMap<UProceduralMeshComponent*,TArray<FVector>> Rest;
        FVector Point{},Direction{};
        float Pending=0,Damage=0,Quiet=0,Coast=0;
        double Mass=1450;
        int32 Blows=0;
    };
    TMap<UPrimitiveComponent*,FCrush> ChassisStates;
    UBoxComponent* CabHull=nullptr;
    void RegisterHull(UBoxComponent* Hull,double Mass){
        auto& State=ChassisStates.Add(Hull);
        State.Hull=Hull;State.Mass=Mass;
        Hull->SetUseCCD(true);
        Hull->SetNotifyRigidBodyCollision(true);
        Hull->OnComponentHit.AddDynamic(G,&ABayMode::CrashContact);
        if(Hull==G->Body)return;
        Hull->SetCollisionObjectType(ECC_Vehicle);
        Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
        Hull->SetCollisionResponseToChannel(ECC_Vehicle,ECR_Block);
        Hull->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
        Hull->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
        Hull->SetLinearDamping(.14f);Hull->SetAngularDamping(1.9f);
        Hull->SetMassOverrideInKg(NAME_None,Mass,true);
        Hull->SetEnableGravity(false);
        auto* Phys=NewObject<UPhysicalMaterial>(Hull);
        Phys->Friction=.35f;Phys->Restitution=.11f;
        Hull->SetPhysMaterialOverride(Phys);
    }
    bool Deploy(UBoxComponent* Hull,FVector P,FRotator Facing,double Speed){
        auto& R=Unit(Hull);P.Z=R.Data->Rest;
        // Check the actual rotated, lane-offset chassis, including the cab.
        // Never start a physics body embedded in a barrier or another car.
        if(G->GetWorld()->OverlapBlockingTestByChannel(P,Facing.Quaternion(),ECC_Vehicle,
            FCollisionShape::MakeBox(Hull->GetScaledBoxExtent()),FCollisionQueryParams::DefaultQueryParam,
            FCollisionResponseParams(Hull->GetCollisionResponseToChannels())))return false;
        Hull->SetWorldLocationAndRotation(P,Facing,false,nullptr,ETeleportType::TeleportPhysics);
        Hull->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        RoadMode(R,false);
        Hull->SetPhysicsLinearVelocity(Facing.Vector()*Speed);
        Hull->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        Hull->SetVisibility(true,true);
        R.Live=true;R.Occupied=!R.Parked;R.Motor=R.Occupied;R.Speed=Speed;
        R.HasPassenger=R.Passenger.Base&&R.Occupied&&R.Serial%3==0;
        R.Lights=R.Motor&&(G->Night||G->Raining);R.Gear=R.Motor?1:0;
        R.ServiceDelay=R.Random.FRandRange(6.f,16.f);
        R.Beacons=R.Data->Service()&&R.Serial%2==0;
        DetailLevel(R,false,true);
        return true;
    }
    void Repair(UPrimitiveComponent* Hull){
        auto* S=ChassisStates.Find(Hull);if(!S)return;
        for(auto& Pair:S->Rest)if(IsValid(Pair.Key))Pair.Key->UpdateMeshSection(0,Pair.Value,{},{},{},{});
        S->Rest.Empty();
        auto& R=*S->Unit;
        for(auto* Scratch:R.Scars)if(Scratch)Scratch->DestroyComponent();
        R.Scars.Reset();
        for(int I=0;I<2;I++)if(R.Loose[I]){
            R.Bumper[I]->AttachToComponent(R.Root,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            R.Loose[I]=false;
        }
        for(auto* Debris:R.Debris)Debris->DestroyComponent();
        R.Debris.Reset();
        for(auto& W:R.Tires){W.Damage=0.;W.Rotor->SetRelativeScale3D(FVector::OneVector);}
        for(bool& Broken:R.Broken)Broken=false;
        for(auto* Glass:R.Shattered)Glass->SetVisibility(true);
        R.Shattered.Empty();R.BrokenGlass=false;
        R.Grime=0.;S->Damage=S->Pending=S->Quiet=S->Coast=0;S->Blows=0;
    }
    void Recycle(UBoxComponent* Hull){
        auto& R=Unit(Hull);
        if(R.Owned)return;
        Motor::Silence(R);Repair(Hull);
        R.Live=R.Occupied=R.Parked=R.Motor=R.Horn=R.Hazard=R.ServiceStop=false;
        R.Planned=R.Reserved=R.Signal=0;R.StopTime=R.Stall=R.Request=R.Passing=R.Yield=0.;
        R.OpenDoor=-1;R.Throttle=R.BrakeForce=R.Steer=R.RPM=0.;
        Hull->SetSimulatePhysics(false);Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Hull->SetVisibility(false,true);
    }
    void Strike(UPrimitiveComponent* Hull,const FVector& Point,const FVector& Normal,double DV){
        auto* S=ChassisStates.Find(Hull);
        if(!S||!Hull->IsSimulatingPhysics()||DV<94.||FMath::Abs(Normal.Z)>.72||DV<=S->Pending||S->Quiet>0)return;
        S->Pending=FMath::Min(DV,4500.);
        S->Point=Hull->GetComponentTransform().InverseTransformPosition(Point);
        S->Direction=Hull->GetComponentTransform().InverseTransformVectorNoScale(Normal).GetSafeNormal2D();
        if((S->Point|S->Direction)>0)S->Direction*=-1;
        S->Coast=FMath::Clamp(DV/162.,.85,8.);
    }
    void CollisionWear(FCrush& S,const FVector& Impact){
        auto& R=*S.Unit;const auto& D=*R.Data;
        const double Severity=S.Pending;
        R.Audio.Impact=FMath::Clamp(Severity*.001,.08,1.);
        R.Grime=FMath::Min(.85,R.Grime+.023);
        const int EndIndex=S.Point.X>0?0:1;
        const int SideIndex=S.Point.Y>0?1:0;
        if(FMath::Abs(S.Point.X)>D.Length*.34&&Severity>353.)
            R.Broken[EndIndex*2+SideIndex]=true;
        const int Tire=EndIndex*2+SideIndex;
        if(FVector::Dist2D(D.Mount(Tire),S.Point)<96.&&Severity>278.){
            auto& W=R.Tires[Tire]; W.Damage=FMath::Min(1.,W.Damage+Severity*.00062);
            W.Rotor->SetRelativeScale3D(FVector(1.-.22*W.Damage,1.,1.-.22*W.Damage));
        }
        if(Severity>570.){
            UProceduralMeshComponent* Nearest=nullptr;
            double Dist=FMath::Square(104.+Severity*.145);
            for(auto* Window:R.Windows){
                if(R.Shattered.Contains(Window))continue;
                const double Sq=Window->Bounds.GetBox().ComputeSquaredDistanceToPoint(Impact);
                if(Sq<Dist){Dist=Sq;Nearest=Window;}
            }
            if(Nearest){
                R.Shattered.Add(Nearest);Nearest->SetVisibility(false);
                R.BrokenGlass=true;
            }
        }
        if(Severity>1020.&&FMath::Abs(S.Point.X)>D.Length*.4&&R.Bumper[EndIndex]&&!R.Loose[EndIndex]){
            auto* Panel=R.Bumper[EndIndex]; R.Loose[EndIndex]=true;
            auto* Loose=NewObject<UBoxComponent>(R.Root->GetOwner());
            Loose->SetMobility(EComponentMobility::Movable);
            Loose->InitBoxExtent({7.,D.Width*.43,9.});Loose->SetCollisionObjectType(ECC_PhysicsBody);
            Loose->SetCollisionResponseToAllChannels(ECR_Ignore);
            Loose->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            Loose->SetWorldLocationAndRotation(Panel->Bounds.Origin,R.Root->GetComponentRotation());
            Loose->RegisterComponent();
            Panel->AttachToComponent(Loose,FAttachmentTransformRules::KeepWorldTransform);
            Loose->SetMassOverrideInKg(NAME_None,14.f,true);Loose->SetSimulatePhysics(true);
            Loose->SetPhysicsLinearVelocity(R.Root->GetPhysicsLinearVelocity()*.37+FVector(0,0,67));
            Loose->SetPhysicsAngularVelocityInDegrees(FVector(12.,115.,68.));
            R.Debris.Add(Loose);
        }
    }
    void Crumple(FCrush& S){
        const FTransform Car=S.Hull->GetComponentTransform();
        auto& R=*S.Unit;
        const FVector Point=Car.TransformPosition(S.Point);
        const FVector Push=Car.TransformVectorNoScale(S.Direction);
        const double Depth=FMath::Clamp(S.Pending*.035,4.,58.);
        const double Reach=68.+Depth*1.8;
        int32 Modified=0;
        double Best=Reach*Reach;
        UProceduralMeshComponent* Scuffed=nullptr;
        FVector ScarHere{},ScarNormal{};
        for(auto* Panel:R.Panels){
            auto* Sec=Panel->GetProcMeshSection(0);if(!Sec)continue;
            FVector Hit=Panel->GetComponentTransform().InverseTransformPosition(Point);
            FVector Dir=Panel->GetComponentTransform().InverseTransformVectorNoScale(Push);
            if(!Sec->SectionLocalBox.ExpandBy(Reach).IsInsideOrOn(Hit))continue;
            TArray<FVector> Points;Points.Reserve(Sec->ProcVertexBuffer.Num());
            for(auto& V:Sec->ProcVertexBuffer)Points.Add(V.Position);
            if(!S.Rest.Contains(Panel))S.Rest.Add(Panel,Points);
            const auto& OriginalPoints=S.Rest.FindChecked(Panel);
            for(int32 I=0;I<Points.Num();I++){
                FVector& V=Points[I];
                const FVector Delta=V-Hit;
                const double Radius=(Delta*FVector(1.,1.,.83)).Size()/Reach;
                if(Radius>=1.)continue;
                const double Fall=FMath::Square(1.-Radius*Radius);
                const double Fold=FMath::Sin(Delta.X*.173+Delta.Y*.147+Delta.Z*.12);
                V+=(Dir*(1.+.12*Fold)+FVector::UpVector*(.14+.16*Fold))*Depth*Fall;
                V=OriginalPoints[I]+(V-OriginalPoints[I]).GetClampedToMaxSize(68.);
                if(Delta.SizeSquared()<Best){
                    Best=Delta.SizeSquared();Scuffed=Panel;ScarHere=V;ScarNormal=Sec->ProcVertexBuffer[I].Normal;
                }
                Modified++;
            }
            Panel->UpdateMeshSection(0,Points,{},{},{},{});
        }
        if(Scuffed&&R.Scars.Num()<10){
            Motor::FSurface Marks;
            FVector Across=FVector::CrossProduct(ScarNormal,FVector::UpVector).GetSafeNormal();
            if(Across.IsZero())Across=FVector::RightVector;
            for(int I=0;I<6;I++){
                FVector A=ScarHere+ScarNormal*.47+FVector::UpVector*(I*.68);
                Marks.Rod(A-Across*(4.+I),A+Across*(Depth*.4+I),.14+I*.023,I%2?Motor::Metal:Motor::Rubber,4);
            }
            R.Scars.Add(Marks.Put(R,Scuffed));
        }
        CollisionWear(S,Point);
        S.Damage=FMath::Min(1.f,S.Damage+S.Pending/2900.f);
        ++S.Blows;
        if(G->DebugImpacts)UE_LOG(LogTemp,Display,TEXT("Crash deformation: player=%d speed change=%.1f vertices=%d"),S.Hull==G->Body,S.Pending,Modified);
        S.Pending=0;S.Quiet=.29f;
    }
    void UpdateCrashes(float Dt){
        for(auto& Pair:ChassisStates){
            auto& S=Pair.Value;S.Quiet-=Dt;S.Coast-=Dt;
            if(S.Pending>0)Crumple(S);
        }
    }
    bool Sliding(UBoxComponent* Hull,float Dt){
        auto& S=ChassisStates.FindChecked(Hull);
        if(S.Coast<=0&&S.Pending<=0&&S.Damage<.62f)return false;
        // Let tire scrub dissipate momentum while keeping the solver's spin.
        FVector V=Hull->GetPhysicsLinearVelocity();
        if(V.SizeSquared2D()>20.){
            FVector TireDrag=-V.GetSafeNormal2D()*FMath::Min(V.Size2D()/FMath::Max(double(Dt),.001),G->Raining?196.:285.);
            Hull->AddForce(TireDrag*Hull->GetMass());
        }
        return true;
    }
