    // Own one persistent rig per vehicle. Possession only rebinds the active
    // actor references. It never creates a replacement actor or repairs a car.
    TArray<TUniquePtr<Motor::FRig>> Garage;
    Motor::FRig* Original=nullptr;
    Motor::FRig* Current=nullptr;
    Motor::FRig* CabUnit=nullptr;
    Motor::FRig* RequestCar=nullptr;
    double Seconds=0.,TrafficCost=0.,AnimCost=0.,MessageLife=0.;
    FString Message;
    void Notify(const FString& Hint,double Lifetime=2.25){Message=Hint;MessageLife=Lifetime;}
    Motor::FRig& Unit(UPrimitiveComponent* Part){return *ChassisStates.FindChecked(Part).Unit;}
    void SetActive(Motor::FRig& R,ABayWalker* Walker){
        Current=&R;
        G->Car=R.Root->GetOwner();G->Body=R.Root;
        G->LastTrafficCar=R.At();
        G->Wheels.Reset();G->Headlights.Reset();G->Tails.Reset();
        for(auto& W:R.Tires)G->Wheels.Add(W.Pivot);
        for(auto* L:R.Head)G->Headlights.Add(L);
        for(auto* L:R.Tail)G->Tails.Add(L);
        if(Walker){
            Walker->Speed=R.Speed;Walker->Steer=R.Steer;Walker->Height=R.Height;
            Walker->Lights=R.Lights;Walker->Braking=R.Brake;
            Walker->LastCarPosition=R.At();Walker->LastCarRotation=R.Root->GetComponentQuat();
        }
    }
    void RoadMode(Motor::FRig& R,bool Driven){
        auto* Hull=R.Root;const auto& D=*R.Data;
        if(!Hull->IsSimulatingPhysics())Hull->SetSimulatePhysics(true);
        Hull->SetConstraintMode(Driven?EDOFMode::None:EDOFMode::XYPlane);
        Hull->SetEnableGravity(Driven);
        Hull->SetLinearDamping(Driven?.015f:.095f);Hull->SetAngularDamping(Driven?2.62f:2.f);
        Hull->SetMassOverrideInKg(NAME_None,D.Kg,true);
        Hull->SetCenterOfMass(D.MassShift+FVector(D.Axle(2)+D.Base*D.FrontWeight,0.,0.));
        Hull->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
        Hull->WakeAllRigidBodies();
    }
    void Park(Motor::FRig& R){
        R.Owned=true;R.Parked=true;R.Occupied=false;R.Motor=false;
        R.Signal=0;R.Brake=false;R.Steer=R.Speed=R.Throttle=R.BrakeForce=0.;R.Gear=0;
        R.Audio.Clunk=.64;R.Audio.Start=.23;R.Horn=false;
        R.Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
        R.Root->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
        FVector P=R.At();P.Z=R.Data->Rest+R.Ride;
        R.Root->SetWorldLocationAndRotation(P,FRotator(0,R.Root->GetComponentRotation().Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
        RoadMode(R,false);
        R.Root->SetLinearDamping(3.2f);
        R.Root->PutRigidBodyToSleep();
    }
    static FColor FinishColor(Motor::Kind K,int ID){
        using namespace Motor;
        static const FColor Colors[]={FColor(166,179,194,32),Snow,FColor(14,25,37,32),FColor(110,14,22,32),
            FColor(58,62,64,32),FColor(32,54,51,32),FColor(135,113,87,32),FColor(15,13,17,32)};
        switch(K){
        case Electric:return FColor(5,29,48,32);
        case Taxi:return FColor(252,154,5,32);
        case BoxTruck:case Patrol:case Medic:return Snow;
        case Transit:return FColor(12,85,162,32);
        case Engine:return Red;
        case Cargo:return ID%2?Snow:FColor(50,29,19,32);
        case Grand:return FColor(12,14,19,32);
        case Roadster:return FColor(205,214,231,32);
        default:return Colors[(ID*3+int(K))%UE_ARRAY_COUNT(Colors)];
        }
    }
    Motor::FRig& BuildVehicle(Motor::Kind KindID,bool RouteCab=false){
        using namespace Motor;
        const bool Factory=KindID==Electric;
        auto* Vehicle=Factory?CastChecked<AMidtownVehicle>(G->Car.Get()):G->GetWorld()->SpawnActor<AMidtownVehicle>(G->VehicleClasses[KindID]);
        check(Vehicle&&Vehicle->ModelId==int(KindID));
        Garage.Add(MakeUnique<FRig>());
        FRig& R=*Garage.Last();
        Configure(R,*Vehicle);
        const auto& D=*R.Data;
        R.Serial=Garage.Num();R.Paint=FinishColor(KindID,R.Serial);
        R.Random.Initialize(16741+R.Serial*509);
        R.Personality=R.Random.FRandRange(.84f,1.13f);
        R.ServiceDelay=8.+R.Serial%12;
        R.IsTaxi=RouteCab;
        R.Finish=UMaterialInstanceDynamic::Create(Vehicle->BodyMaterial?Vehicle->BodyMaterial.Get():G->FleetFinish.Get(),G);
        R.Glass=UMaterialInstanceDynamic::Create(Vehicle->GlassMaterial?Vehicle->GlassMaterial.Get():G->FleetGlass.Get(),G);
        if(Factory){
            R.Root=G->Body;R.Owned=true;R.Live=true;R.Parked=true;Original=&R;Current=&R;
            for(int J=0;J<2;J++){R.Head[J]=G->Headlights[J];R.Tail[J]=G->Tails[J];}
            for(int J=0;J<4;J++){
                auto& Tire=R.Tires[J];Tire.Rotor=G->Wheels[J];
                Tire.Pivot=Joint(R.Root,Tire.Rotor->GetRelativeLocation());
                Tire.Rotor->AttachToComponent(Tire.Pivot,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            }
        }else{
            R.Root=NewObject<UBoxComponent>(Vehicle);Vehicle->SetRootComponent(R.Root);
            R.Root->SetMobility(EComponentMobility::Movable);
            R.Root->InitBoxExtent(Vehicle->CollisionExtent);
            R.Root->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            R.Root->SetGenerateOverlapEvents(false);
            R.Root->RegisterComponent();
            if(RouteCab){
                CabHull=R.Root;CabUnit=&R;
                G->StreetActors[0]->AttachToComponent(R.Root,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
                G->StreetActors[0]->SetRelativeLocation({0.,0.,-D.Rest});
            }
        }
        RegisterHull(R.Root,D.Kg);ChassisStates.FindChecked(R.Root).Unit=&R;
        FBodyDesigner Builder(R);
        if(Factory)Builder.OriginalSedan(G->PanoramicGlass);
        else if(KindID==Roadster){
            auto* Mat=UMaterialInstanceDynamic::Create(G->ScanFinish,G);
            Mat->SetVectorParameterValue(TEXT("Paint"),FLinearColor::FromSRGBColor(R.Paint));
            G->CoupePaint.Add(Mat);Builder.RoadsterSkin(Mat);
        }else ImportedBody(R,*Vehicle,Builder);
        if(!R.Imported){
            Builder.Fittings();Cabin(Builder);Builder.FinishBuild();
            Chassis(R);
            for(int I=0;I<4;I++){
                AssembleWheel(R,I,Factory);
                R.Head[I%2]->SetRelativeLocation(Vehicle->LampSockets[I%2]-Z*D.Rest);
                R.Tail[I%2]->SetRelativeLocation(Vehicle->LampSockets[2+I%2]-Z*D.Rest);
            }
        }
        BuildPerson(R,R.Pilot,G,false);
        if(KindID==Taxi||KindID==Transit||KindID==Patrol||KindID==Grand||KindID==Medic||KindID==Luxe||KindID==Hybrid)
            BuildPerson(R,R.Passenger,G,true);
        R.Pilot.Base->SetVisibility(false,true);
        if(R.Passenger.Base)R.Passenger.Base->SetVisibility(false,true);
        if(!Factory)R.Root->SetVisibility(false,true);
        return R;
    }
    bool CreateFleet(){
        G->FleetFinish=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Fleet.M_Fleet"));
        G->FleetGlass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_FleetGlass.M_FleetGlass"));
        G->ScanFinish=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_ScanCoupe.M_ScanCoupe"));
        G->FleetSpray=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_FleetMist.M_FleetMist"));
        if(!G->FleetFinish||!G->FleetGlass||!G->ScanFinish||!G->FleetSpray)return false;
        using namespace Motor;
        if(!FinishLoad())return false;
        BuildVehicle(Electric);
        BuildVehicle(Taxi,true);
        const Kind Types[]={Town,Hybrid,Taxi,Luxe,Patrol,Grand,Crew,Cargo,BoxTruck,Transit,Medic,Engine,
            Roadster,Taxi,Town,Hybrid,Luxe,Grand,Cargo,Taxi,Hybrid,Town,Patrol,Crew,Taxi,Hybrid};
        for(Kind Type:Types){
            auto& R=BuildVehicle(Type);
            NY::FCar& Car=Fleet.AddDefaulted_GetRef();
            Car.Root=R.Root;
        }
        ModelBytes.Reset();
        SetActive(*Original,nullptr);
        UE_LOG(LogTemp,Display,TEXT("Motor pool: %d physical vehicles, %d body designs"),Garage.Num(),int(Count));
        return true;
    }
    void DetailLevel(Motor::FRig& R,bool Near,bool Force=false){
        if(R.Near==Near&&!Force)return;
        R.Near=Near;
        for(auto* Part:R.Detail)Part->SetVisibility(Near,false);
        for(auto* Part:R.FullMesh)Part->SetVisibility(Near,false);
        for(auto* Part:R.DistanceMesh)Part->SetVisibility(!Near,false);
        for(auto* Part:R.Windows)Part->SetVisibility((!R.Imported||Near)&&!R.Shattered.Contains(Part));
        if(R.Pilot.Base)R.Pilot.Base->SetVisibility(Near&&R.Occupied,true);
        if(R.Passenger.Base)R.Passenger.Base->SetVisibility(Near&&R.HasPassenger,true);
    }
