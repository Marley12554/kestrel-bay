    Motor::FRig* Closest(FVector Position,int& Side)const{
        Motor::FRig* Best=nullptr;double Limit=415.*415.;
        for(const auto& Item:Garage){
            auto& R=*Item;
            if(!R.Live||FMath::Abs(R.At().Z-Position.Z)>195.)continue;
            for(int I:{0,1}){
                if(R.Data->Type==Motor::Transit&&I==0)continue;
                double Dist=FVector::DistSquared2D(Position,R.Access(I));
                if(Dist<Limit){Best=&R;Limit=Dist;Side=I;}
            }
        }
        return Best;
    }
    bool CanReach(Motor::FRig& R,FVector From,FVector To){
        if(FVector::Dist2D(From,To)>458.)return false;
        const FVector Here=R.Root->GetComponentTransform().InverseTransformPosition(From);
        const FVector There=R.Root->GetComponentTransform().InverseTransformPosition(To);
        if(Here.Y*There.Y<0&&FMath::Abs(Here.X)<R.Data->Length*.5)return false;
        FCollisionQueryParams Params;
        Params.AddIgnoredActor(G->GetWorld()->GetFirstPlayerController()->GetPawn());
        FHitResult Hit;
        return !G->GetWorld()->SweepSingleByChannel(Hit,From,To,FQuat::Identity,ECC_Pawn,
            FCollisionShape::MakeSphere(16.f),Params);
    }
    FVector ClearPosition(Motor::FRig& R,FVector PinAt,FRotator Aim){
        FCollisionQueryParams Params;
        Params.AddIgnoredActor(R.Root->GetOwner());
        if(auto* PC=G->GetWorld()->GetFirstPlayerController())Params.AddIgnoredActor(PC->GetPawn());
        for(int I=0;I<15;I++){
            FVector Here=PinAt+Aim.Vector()*((I+1)/2*(I%2?-1.:1.)*(R.Data->Length+96.));
            Here.Z=R.Data->Rest;
            if(G->GetWorld()->OverlapBlockingTestByChannel(Here,Aim.Quaternion(),ECC_Vehicle,
                FCollisionShape::MakeBox(R.Root->GetScaledBoxExtent()),Params,
                FCollisionResponseParams(R.Root->GetCollisionResponseToChannels())))continue;
            FHitResult Ground;
            if(G->GetWorld()->LineTraceSingleByChannel(Ground,Here+NY::Z*31.,Here-NY::Z*180.,ECC_Visibility,Params)&&Ground.Normal.Z>.82){
                Here.Z=Ground.ImpactPoint.Z+R.Data->Rest;return Here;
            }
        }
        return R.At();
    }

    // A former driver walks clear of the door before joining the sidewalk.
    struct FDeparture {
        Motor::FOccupant Person;
        Motor::FRig* Rig=nullptr;
        FVector Here{},Direction{},Sidewalk{};
        double Age=0.;
    };
    TArray<FDeparture> Departures;
    void StepAside(Motor::FRig& R,int Side){
        FDeparture& D=Departures.AddDefaulted_GetRef();
        D.Person=R.Pilot;D.Rig=&R;
        D.Person.Base->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        D.Here=R.Access(Side);D.Here.Z=88.;
        D.Sidewalk=R.Side()*(Side?1.:-1.);D.Direction=-R.Fwd();
        R.Pilot={};Motor::BuildPerson(R,R.Pilot,G,false);
    }
    void WalkAway(FVector Listener,double Dt){
        for(int I=Departures.Num()-1;I>=0;I--){
            auto& D=Departures[I];D.Age+=Dt;
            if(D.Age>2.&&FVector::Dist2D(Listener,D.Here)>10500.){
                TArray<USceneComponent*> Parts;D.Person.Base->GetChildrenComponents(true,Parts);
                for(int J=Parts.Num()-1;J>=0;J--)Parts[J]->DestroyComponent();
                D.Person.Base->DestroyComponent();Departures.RemoveAtSwap(I);continue;
            }
            const FVector Aim=(D.Direction+D.Sidewalk*FMath::Clamp(2.15-D.Age*.96,0.,2.)).GetSafeNormal2D();
            FVector Next=D.Here+Aim*(145.*Dt);
            FHitResult Hit;
            if(G->GetWorld()->SweepSingleByChannel(Hit,D.Here,Next,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(24.))){
                D.Direction*=-1.;D.Sidewalk=FVector::ZeroVector;
            }else if(G->GetWorld()->LineTraceSingleByChannel(Hit,Next,Next-NY::Z*145.,ECC_Visibility)&&Hit.Normal.Z>.75){
                D.Here=Hit.ImpactPoint+NY::Z*88.;
            }
            Motor::Pose(*D.Rig,D.Person,false,1.,FMath::Sin(D.Age*8.));
            D.Person.Base->SetWorldLocationAndRotation(D.Here,Aim.Rotation());
        }
    }
    void LightRig(Motor::FRig& R,bool Driver,double Dist){
        if(!R.Owned)R.Lights=R.Motor&&(G->Night||G->Raining);
        bool Blink=FMath::Fmod(R.Time,.76)<.38;
        bool Left=Blink&&(R.Signal<0||R.Hazard),Right=Blink&&(R.Signal>0||R.Hazard);
        bool Red=R.Beacons&&FMath::Fmod(R.Time,.46)<.23,Blue=R.Beacons&&!Red;
        bool Lit=R.Lights,On=R.OpenDoor>=0||R.AllDoors,Reverse=R.Gear<0;
        bool Close=Driver||Dist<4650.;
        int Code=int(Lit)+2*int(R.HighBeam)+4*int(R.Brake)+8*int(Left)+16*int(Right)+32*int(Red)+64*int(Blue)
            +128*int(Reverse)+256*int(On)+512*int(Close)+1024*int(G->Night)+2048*int(G->Raining)+4096*int(Driver);
        for(int I=0;I<4;I++)if(R.Broken[I])Code|=1<<(13+I);
        if(R.LampCode==Code)return;
        if(R.LampCode>=0&&((R.LampCode^Code)&24)&&(R.Hazard||R.Signal))R.Audio.Tick=1.;
        R.LampCode=Code;
        auto Set=[&](FName Key,float V){R.Finish->SetScalarParameterValue(Key,V);};
        Set(TEXT("Night"),G->Night);Set(TEXT("Headlights"),Lit?(R.HighBeam?1.77f:1.f):0.f);
        Set(TEXT("Braking"),R.Brake);Set(TEXT("Left"),Left);Set(TEXT("Right"),Right);
        Set(TEXT("Reverse"),Reverse);Set(TEXT("Red"),Red);Set(TEXT("Blue"),Blue);Set(TEXT("Cabin"),On);
        Set(TEXT("HL"),!R.Broken[0]);Set(TEXT("HR"),!R.Broken[1]);Set(TEXT("TL"),!R.Broken[2]);Set(TEXT("TR"),!R.Broken[3]);
        R.Glass->SetScalarParameterValue(TEXT("Night"),G->Night);
        R.Dome->SetIntensity(Close&&On?4.f:0.f);
        R.Dome->SetVisibility(Close&&On);
        for(int I=0;I<2;I++){
            bool Working=Lit&&Close&&!R.Broken[I];
            auto* High=R.Head[I];
            High->SetVisibility(Working);High->SetIntensity(R.HighBeam?1790.f:620.f);
            High->SetAttenuationRadius(R.HighBeam?6420.f:3680.f);
            High->SetRelativeRotation(FRotator(R.HighBeam?-2.:-6.,0,0));
            High->SetCastShadows(Driver);High->SetCastVolumetricShadow(Driver);
            auto* Rear=R.Tail[I];
            Rear->SetVisibility(Close&&(R.Brake||Lit||Reverse)&&!R.Broken[I+2]);
            Rear->SetIntensity(R.Brake?4.5f:Reverse?2.25f:1.1f);
            Rear->SetLightColor(Reverse&&!R.Brake?FLinearColor(.82f,.86f,.97f):FLinearColor(1.f,.013f,.005f));
        }
    }
    void BusDisplay(Motor::FRig& R){
        if(!R.Destination)return;
        FString Line=R.Line.IsEmpty()?TEXT("NOT IN SERVICE"):R.Line.ToUpper()+TEXT("  LOCAL");
        if(Line==R.DisplayedLine)return;
        R.DisplayedLine=Line;
        Motor::FSurface S;
        S.Pad({2.,0.,0.},{1.9,101.,13.},Motor::Black,.29,10,6);
        Motor::Caption(S,{-.26,-Line.Len()*6.68,7.},Line,FColor(255,155,36,105),3.34);
        R.Destination->CreateMeshSection(0,S.Points,S.Indices,S.Normals,{},S.Colors,S.Tangents,false);
    }
    void Components(Motor::FRig& R,bool Driver,bool Inside,double Dt){
        const auto& D=*R.Data;
        const double V=FMath::Abs(R.Speed);
        if(Inside!=R.FirstPerson){
            R.FirstPerson=Inside;
            R.Glass->SetScalarParameterValue(TEXT("CabinView"),Inside?1.f:0.f);
        }
        if(!R.Near&&R.Imported)return;
        if(!Driver){
            for(int I=0;I<4;I++)Motor::WheelPose(R,I,D.Rest+R.Ride,R.Speed,I<2?R.Steer:0.,Dt);
        }
        if(V>160.)R.HoodOpen=R.AllDoors=R.BootOpen=false;
        auto Move=[&](double& T,bool Open,double Rate){
            double Last=T;T=FMath::FInterpConstantTo(T,Open?1.:0.,Dt,Rate);
            if(Last>0.&&T==0.)R.Audio.Clunk=.54;
            if(Last==0.&&Open)R.Audio.Clunk=.33;
            return FMath::SmoothStep(0.,1.,T);
        };
        for(int I=0;I<4;I++){
            const bool Open=R.OpenDoor==I||R.AllDoors;
            const double Tilt=Move(R.DoorT[I],Open,Open?3.05:3.6);
            if(D.Type==Motor::Cargo&&I==3)R.Doors[I]->SetRelativeLocation(R.Socket[4]-NY::Z*D.Rest+FVector(-118.*Tilt,11.*FMath::Min(1.,Tilt*5.),0.));
            else R.Doors[I]->SetRelativeRotation(FRotator(0,(I%2?-1.:1.)*Tilt*D.HingeAngle,0));
        }
        double Hood=Move(R.HoodT,R.HoodOpen,1.4),Boot=Move(R.BootT,R.BootOpen,1.47);
        R.Hood->SetRelativeRotation(FRotator(Hood*(D.CabOver()||D.Type==Motor::Medic? -66.:56.),0,0));
        auto Extra=[&](int K,double Angle){if(auto* Part=R.ExtraLeaves[K])Part->SetRelativeRotation(FRotator(0,Angle,0));};
        if(D.Type==Motor::BoxTruck){
            R.Trunk->SetRelativeScale3D({1.,1.,1.-Boot*.95});
            if(R.ExtraLeaves[0])R.ExtraLeaves[0]->SetRelativeRotation(FRotator(-86.*Boot,0.,0.));
        }else if(D.Type==Motor::Medic||D.Type==Motor::Cargo){
            R.Trunk->SetRelativeRotation(FRotator(0,98.*Boot,0));Extra(0,-98.*Boot);
        }else if(D.Type==Motor::Transit){
            R.Trunk->SetRelativeRotation(FRotator(0,88.*Boot,0));
            Extra(1,74.*R.DoorT[1]);
            for(int I=2;I<6;I++)Extra(I,(I%2?76.:-76.)*R.DoorT[2]);
        }else if(D.Type==Motor::Engine)R.Trunk->SetRelativeRotation(FRotator(0,95.*Boot,0));
        else R.Trunk->SetRelativeRotation(FRotator(Boot*(D.Type==Motor::Crew?86.:-67.),0,0));
        if(R.AutoWipe&&R.Motor&&G->Raining)R.Wipe=FMath::Fmod(R.Wipe+Dt*(4.4+V*.0006),2.*UE_PI);
        else R.Wipe=FMath::FInterpConstantTo(R.Wipe,R.Wipe>UE_PI?2.*UE_PI:0.,Dt,5.6);
        R.Sweep=(1.-FMath::Cos(R.Wipe))*.665;
        const FVector Axis=FVector(D.Belt-D.Height,0.,D.RoofF-D.Dash-12.).GetSafeNormal();
        for(int I=0;I<2;I++){
            R.Wipers[I]->SetRelativeRotation(FQuat(Axis,R.Sweep));
            R.Pedals[I]->SetRelativeRotation(FRotator(-19.*(I?FMath::Abs(R.Throttle):R.BrakeForce),0,0));
            if(R.Needle[I]){
                double Level=I?V/D.Top():R.RPM/(D.Plant==Motor::Diesel?3600.:6800.);
                R.Needle[I]->SetRelativeRotation(FRotator(0,0,-122.+244.*FMath::Clamp(Level,0.,1.)));
            }
        }
        R.WheelAngle=R.Steer*(D.Heavy()?11.4:9.15);
        if(R.Imported)R.Steering->SetRelativeRotation(FQuat(FVector::ForwardVector.RotateAngleAxis(R.ColumnTilt,FVector::RightVector),-FMath::DegreesToRadians(R.WheelAngle)));
        else R.Steering->SetRelativeRotation(FRotator(-13.,0,R.WheelAngle));
        if(R.Shifter)R.Shifter->SetRelativeRotation(FRotator(R.Gear<0?12.:R.Gear? -14.:0.,0.,0.));
        if(R.Pilot.Base->IsVisible()!=R.Occupied)R.Pilot.Base->SetVisibility(R.Occupied,true);
        if(R.Occupied){
            if(R.Pilot.Head->IsVisible()==Inside)R.Pilot.Head->SetVisibility(!Inside,true);
            Motor::Pose(R,R.Pilot,false,R.DoorAction,FMath::Sin(R.DoorAction*UE_PI));
        }
        if(R.Passenger.Base){
            bool GettingIn=R.ServiceStop&&R.OpenDoor>=0&&!R.Loaded;
            bool Show=R.HasPassenger||GettingIn;
            if(R.Passenger.Base->IsVisible()!=Show)R.Passenger.Base->SetVisibility(Show,true);
            if(Show){
                double F=GettingIn?FMath::SmoothStep(.12,1.09,R.StopTime):1.;
                Motor::Pose(R,R.Passenger,true,GettingIn?(R.HasPassenger?F:1.-F):0.);
            }
        }
        BusDisplay(R);
        R.DisplayDelay-=Dt;
        if(R.DisplayDelay<=0.&&(Driver||R.Near)){
            Motor::Instruments(R,Driver&&Goal>=0);
            R.DisplayDelay=Inside?.05:Driver?.12:.32;
        }
    }
    Motor::FRig* Reflected=nullptr;
    double LastMirror=0.;
    void RearView(Motor::FRig* Rig,ABayWalker* Driver){
        if(!Rig&&!Reflected)return;
        if(!G->RearCamera){
            auto* Master=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_FleetMirror.M_FleetMirror"));
            if(!Master)return;
            G->RearImage=NewObject<UTextureRenderTarget2D>(G);
            G->RearImage->InitCustomFormat(512,160,PF_B8G8R8A8,false);
            G->RearImage->UpdateResourceImmediate(true);
            G->RearMaterial=UMaterialInstanceDynamic::Create(Master,G);
            G->RearMaterial->SetTextureParameterValue(TEXT("RoadBehind"),G->RearImage);
            auto* C=NewObject<USceneCaptureComponent2D>(G);
            G->RearCamera=C;
            C->SetMobility(EComponentMobility::Movable);
            C->bCaptureEveryFrame=C->bCaptureOnMovement=false;C->bAlwaysPersistRenderingState=true;
            C->FOVAngle=106.f;C->MaxViewDistanceOverride=21800.f;C->LODDistanceFactor=2.4f;
            C->TextureTarget=G->RearImage;C->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;
            C->ShowFlags.SetMotionBlur(false);C->ShowFlags.SetVolumetricFog(false);
            C->ShowFlags.SetDynamicShadows(false);C->ShowFlags.SetScreenSpaceReflections(false);
            C->RegisterComponent();
        }
        auto* C=G->RearCamera.Get();
        if(Reflected!=Rig){
            auto Bind=[](Motor::FRig* R,UMaterialInterface* M){
                for(auto* Face:{R->MirrorFace,R->SideFaces[0],R->SideFaces[1]})
                    if(auto* Mesh=Cast<UPrimitiveComponent>(Face))Mesh->SetMaterial(0,M);
            };
            if(Reflected)Bind(Reflected,Reflected->Finish);
            Reflected=Rig;LastMirror=-1.;
            if(!Rig)return;
            Bind(Rig,G->RearMaterial);
            C->HiddenActors.Reset();C->HiddenActors.Add(Rig->Root->GetOwner());C->HiddenActors.Add(Driver);
        }
        if(!Rig||Seconds-LastMirror<.091)return;
        LastMirror=Seconds;
        FVector Pos=Rig->ToWorld(Rig->Data->Eye());
        auto Rot=(-Rig->Fwd()).Rotation();Rot.Pitch-=3.;
        C->SetWorldLocationAndRotation(Pos,Rot);
        C->CaptureSceneDeferred();
    }
    // All local wheel spray, dry-road dust and tailpipe condensation share one
    // translucent draw. Particles keep their velocity in world coordinates.
    struct FDrop {FVector P,V;double Life,Span,Size;FColor Color;};
    TArray<FDrop> MistDrops;
    FRandomStream MistRandom{8307};
    void Emit(Motor::FRig& R,double Dt){
        const auto& D=*R.Data;
        bool Spray=G->Raining&&FMath::Abs(R.Speed)>335.;
        bool Rubber=!G->Raining&&R.Slip>.62;
        bool Vapor=R.Motor&&D.Plant!=Motor::EV&&R.RPM>490.&&FMath::Abs(R.Speed)<370.;
        if(!(Spray||Vapor||Rubber))return;
        R.MistClock+=Dt*(Spray?FMath::Min(118.,FMath::Abs(R.Speed)*.041):Rubber?54.:11.);
        int Count=FMath::Min(9,FMath::FloorToInt(R.MistClock));
        R.MistClock-=FMath::FloorToDouble(R.MistClock);
        for(int I=0;I<Count&&MistDrops.Num()<360;I++){
            int Side=MistRandom.RandRange(0,1);
            FVector P=Vapor?FVector(-D.Length*.5,-D.Width*.27,24.):D.Mount(2+Side)+FVector(-D.Radius*.53,0,9.);
            FVector V=R.Fwd()*(Vapor?-63.:-R.Speed*.09)+R.Side()*(Side?1.:-1.)*(Vapor?8.:97.)+NY::Z*(Spray?155.:69.);
            V+=MistRandom.VRand()*(Vapor?17.:56.);
            double Life=MistRandom.FRandRange(.25f,.59f)*(Spray?1.:1.52);
            MistDrops.Add({R.ToWorld(P-NY::Z*D.Rest),V,Life,Life,Spray?13.:Vapor?6.:18.,
                Spray?FColor(129,148,168,61):Vapor?FColor(153,161,171,34):FColor(82,84,89,52)});
        }
    }
    void Drift(FVector Eye,double Dt){
        if(!MistDrops.Num()){
            if(G->Spindrift&&G->Spindrift->IsVisible())G->Spindrift->SetVisibility(false);
            return;
        }
        if(!G->Spindrift){
            auto* Mesh=NewObject<UProceduralMeshComponent>(G);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);Mesh->SetCastShadow(false);
            Mesh->SetVisibleInRayTracing(false);Mesh->SetMaterial(0,G->FleetSpray);
            Mesh->RegisterComponent();G->Spindrift=Mesh;
        }
        Motor::FSurface S;
        for(int I=MistDrops.Num()-1;I>=0;I--){
            auto& Drop=MistDrops[I];Drop.Life-=Dt;
            if(Drop.Life<=0.||Drop.P.Z<0.){MistDrops.RemoveAtSwap(I);continue;}
            double T=Drop.Life/Drop.Span;
            Drop.P+=Drop.V*Dt;Drop.V.Z-=Dt*(Drop.Color.A==61?580.:16.);
            FVector N=(Eye-Drop.P).GetSafeNormal(),U=(N^NY::Z).GetSafeNormal(),V=N^U;
            double Radius=Drop.Size*(2.68-2.1*T);
            int First=S.Points.Num();
            S.Add(Drop.P,N,Motor::Finish(Drop.Color,uint8(Drop.Color.A*T)));
            for(int J=0;J<7;J++){
                double Angle=2.*UE_PI*J/7.;
                S.Add(Drop.P+(U*FMath::Sin(Angle)+V*FMath::Cos(Angle))*Radius,N,Motor::Finish(Drop.Color,0));
                S.Indices.Append({First,First+J+1,First+(J+1)%7+1});
            }
        }
        G->Spindrift->SetVisibility(S.Points.Num()>0);
        if(S.Points.Num())G->Spindrift->CreateMeshSection(0,S.Points,S.Indices,S.Normals,{},S.Colors,S.Tangents,false);
    }
    void UpdateFleet(ABayWalker* P,float Dt){
        const uint64 Start=FPlatformTime::Cycles64();
        MessageLife=FMath::Max(0.,MessageLife-Dt);
        FVector Listener=P->GetActorLocation(),Velocity=P->Driving?Current->Root->GetPhysicsLinearVelocity():P->GetVelocity();
        const bool Inside=P->Driving&&P->View==2&&!P->MapOpen&&!P->Transferring();
        if(P->MapOpen){for(auto& Car:Garage)Motor::Silence(*Car);return;}
        WalkAway(Listener,Dt);
        TArray<Motor::FRig*,TInlineAllocator<32>> Voices;
        for(auto& Item:Garage){
            auto& R=*Item;if(!R.Live)continue;
            bool Driver=P->Driving&&Current==&R;
            bool Hero=Driver||(P->Transferring()&&Current==&R);
            const double Dist=FVector::Dist2D(Listener,R.At());
            R.Time+=Dt;R.Request=FMath::Max(0.,R.Request-Dt);
            R.HornTimer=FMath::Max(0.,R.HornTimer-Dt);
            if(R.Signal&&R.SignalTime>0.&&(R.SignalTime-=Dt)<=0.)R.Signal=0;
            R.AnimationDebt+=Dt;
            bool Near=Hero||R.Owned||R.BrokenGlass||!R.Scars.IsEmpty()||Dist<(R.Near?10200.:9000.);
            DetailLevel(R,Near);
            if(!Driver)R.Speed=R.Root->GetPhysicsLinearVelocity()|R.Fwd();
            if(R.AnimationDebt>=(Hero||Dist<2650.?0.:Near?.052:Dist<15800.?.114:.29)){
                double Interval=R.AnimationDebt;R.AnimationDebt=0.;
                R.DistanceDriven+=FMath::Abs(R.Speed)*Interval;
                R.Grime=FMath::Min(.91,R.Grime+FMath::Abs(R.Speed)*Interval*(G->Raining?.00000071:.00000037));
                R.Rain=FMath::FInterpConstantTo(R.Rain,G->Raining?1.:0.,Interval,G->Raining?.56:.21);
                LightRig(R,Driver,Dist);
                R.Finish->SetScalarParameterValue(TEXT("Grime"),float(R.Grime));
                R.Finish->SetScalarParameterValue(TEXT("Wet"),float(R.Rain));
                R.Glass->SetScalarParameterValue(TEXT("Wet"),float(R.Rain));
                Components(R,Driver,Inside&&Driver,Interval);
                if(Dist<4400.)Emit(R,Interval);
            }
            if(Dist<7100.&&(R.Motor||R.Audio.Clunk>.001||R.Audio.Impact>.001||R.Horn||R.Hazard||R.Audio.Start>.001))
                Voices.Add(&R);
            else Motor::Silence(R);
        }
        Voices.Sort([Listener](const Motor::FRig& A,const Motor::FRig& B){
            return FVector::DistSquared(Listener,A.At())<FVector::DistSquared(Listener,B.At());
        });
        for(int I=0;I<Voices.Num();I++){
            auto& R=*Voices[I];
            if(I>=6){Motor::Silence(R);continue;}
            Motor::Synthesize(R,Listener,Velocity,Inside&&Current==&R,G->Raining,R.Data->Gain*(Current==&R?1.:Inside?.24:.67));
        }
        RearView(Inside?Current:nullptr,P);
        Drift(Listener+NY::Z*73.,Dt);
        AnimCost=FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64()-Start);
    }
