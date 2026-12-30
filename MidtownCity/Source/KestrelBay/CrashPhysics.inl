// All vehicles use Chaos contacts. AI only supplies a drive velocity until
// impact. It cannot overwrite a skid, a rebound or an off-axis rotation.
    struct FCrush {
        UBoxComponent* Hull=nullptr;
        UProceduralMeshComponent* Skin=nullptr;
        TMap<UProceduralMeshComponent*,TArray<FVector>> Rest;
        FVector Point{},Direction{};
        float Pending=0,Damage=0,Quiet=0,Coast=0;
        double Mass=1450;
        int32 Blows=0;
    };
    TMap<UPrimitiveComponent*,FCrush> ChassisStates;
    UBoxComponent* CabHull=nullptr;
    int32 CabStart=0;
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
        Hull->BodyInstance.bLockXRotation=true;Hull->BodyInstance.bLockYRotation=true;
        Hull->SetConstraintMode(EDOFMode::SixDOF);
        auto* Phys=NewObject<UPhysicalMaterial>(Hull);
        Phys->Friction=.35f;Phys->Restitution=.11f;
        Hull->SetPhysMaterialOverride(Phys);
    }
    void Deploy(UBoxComponent* Hull,FVector P,FRotator Facing,double Speed){
        Hull->SetWorldLocationAndRotation(P,Facing,false,nullptr,ETeleportType::TeleportPhysics);
        Hull->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Hull->SetSimulatePhysics(true);
        Hull->SetPhysicsLinearVelocity(Facing.Vector()*Speed);
        Hull->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        Hull->SetVisibility(true,true);
    }
    void Repair(UPrimitiveComponent* Hull){
        auto* S=ChassisStates.Find(Hull);if(!S)return;
        for(auto& Pair:S->Rest)if(IsValid(Pair.Key))Pair.Key->UpdateMeshSection(0,Pair.Value,{},{},{},{});
        S->Rest.Empty();
        if(S->Skin){S->Skin->DestroyComponent();S->Skin=nullptr;}
        S->Damage=S->Pending=S->Quiet=S->Coast=0;S->Blows=0;
    }
    void Recycle(UBoxComponent* Hull){
        Hull->SetSimulatePhysics(false);Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Hull->SetVisibility(false,true);
        Repair(Hull);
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
    void Crumple(FCrush& S){
        const FTransform Car=S.Hull->GetComponentTransform();
        TArray<USceneComponent*> Parts;
        if(S.Hull==G->Body||S.Hull==CabHull){
            (S.Hull==CabHull?G->StreetActors[0].Get():static_cast<USceneComponent*>(S.Hull))->GetChildrenComponents(false,Parts);
        }else for(auto& Unit:Fleet)if(Unit.Root==S.Hull){
            if(!S.Skin&&Unit.Detailed){
                auto* Skin=NewObject<UProceduralMeshComponent>(S.Hull->GetOwner());
                Skin->SetupAttachment(S.Hull);
                Skin->SetRelativeTransform(Unit.Detailed->GetRelativeTransform());
                Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Skin->SetCanEverAffectNavigation(false);
                Skin->RegisterComponent();
                UKismetProceduralMeshLibrary::CopyProceduralMeshFromStaticMeshComponent(Unit.Detailed,0,Skin,false);
                Skin->SetMaterial(0,Unit.Detailed->GetMaterial(0));
                if(Skin->GetProcMeshSection(0)){
                    Unit.Detailed->SetVisibility(false);S.Skin=Skin;
                }else Skin->DestroyComponent();
            }
            if(S.Skin)Parts.Add(S.Skin);
            Parts.Add(Unit.Distant);break;
        }
        const FVector Point=Car.TransformPosition(S.Point);
        const FVector Push=Car.TransformVectorNoScale(S.Direction);
        const double Depth=FMath::Clamp(S.Pending*.035,4.,58.);
        const double Reach=68.+Depth*1.8;
        int32 Modified=0;
        for(auto* Part:Parts){
            auto* Panel=Cast<UProceduralMeshComponent>(Part);
            if(!Panel)continue;
            auto* Sec=Panel->GetProcMeshSection(0);if(!Sec)continue;
            FVector Hit=Panel->GetComponentTransform().InverseTransformPosition(Point);
            FVector Dir=Panel->GetComponentTransform().InverseTransformVectorNoScale(Push);
            if(!Sec->SectionLocalBox.ExpandBy(Reach).IsInsideOrOn(Hit))continue;
            TArray<FVector> Points;Points.Reserve(Sec->ProcVertexBuffer.Num());
            for(auto& V:Sec->ProcVertexBuffer)Points.Add(V.Position);
            if(Panel!=S.Skin&&!S.Rest.Contains(Panel))S.Rest.Add(Panel,Points);
            for(int32 I=0;I<Points.Num();I++){
                FVector& V=Points[I];
                const FVector D=V-Hit;
                const double Radius=(D*FVector(1.,1.,.83)).Size()/Reach;
                if(Radius>=1.)continue;
                const double Fall=FMath::Square(1.-Radius*Radius);
                const double Fold=FMath::Sin(D.X*.173+D.Y*.147+D.Z*.12);
                V+=(Dir*(1.+.12*Fold)+FVector::UpVector*(.14+.16*Fold))*Depth*Fall;
                if(Panel!=S.Skin){
                    const FVector Rest=S.Rest.FindChecked(Panel)[I];
                    V=Rest+(V-Rest).GetClampedToMaxSize(68.);
                }
                Modified++;
            }
            Panel->UpdateMeshSection(0,Points,{},{},{},{});
        }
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
    void FollowRoute(UBoxComponent* Hull,FVector Target,FVector D,double Speed,float Dt){
        const FVector At=Hull->GetComponentLocation();
        const FVector Error=(Target-At)*FVector(1,1,0);
        FVector Want=(D*Speed+Error.GetClampedToMaxSize(300.)*1.95).GetClampedToMaxSize(1670.);
        const FVector V=Hull->GetPhysicsLinearVelocity();
        Want.Z=V.Z;
        Hull->SetPhysicsLinearVelocity(FMath::VInterpConstantTo(V,Want,Dt,830.));
        const double Angle=FRotator::NormalizeAxis(D.Rotation().Yaw-Hull->GetComponentRotation().Yaw);
        Hull->SetPhysicsAngularVelocityInDegrees({0,0,FMath::Clamp(Angle*5.,-135.,135.)});
    }
    void PrepareTaxi(){
        RegisterHull(G->Body,1650.);
        auto* Actor=G->GetWorld()->SpawnActor<AActor>();
        CabHull=NewObject<UBoxComponent>(Actor);Actor->SetRootComponent(CabHull);
        CabHull->SetMobility(EComponentMobility::Movable);
        CabHull->InitBoxExtent(FVector(233,98,53));
        CabHull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        CabHull->SetGenerateOverlapEvents(false);CabHull->RegisterComponent();
        RegisterHull(CabHull,1680.);
        G->StreetActors[0]->AttachToComponent(CabHull,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        G->StreetActors[0]->SetRelativeLocation(FVector(0,0,-53));
    }
