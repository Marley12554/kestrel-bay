#if WITH_DEV_AUTOMATION_TESTS
    // Opt-in local acceptance pass. Only the -FleetCheck command line uses
    // this fixed street and advances the boarding animation at preview speed.
    struct FFleetSample {
        Motor::FRig* Sample=nullptr;
        UBoxComponent* Hull=nullptr;
        FVector Camera{},Aim{};
        TArray<FColor> Pages[2];
        FVector ParkingSpot{};
        float Ortho=0;
        bool Stand=false;
        UProceduralMeshComponent* Backdrop=nullptr;
        UProceduralMeshComponent* Plinth=nullptr;
        int32 Frame=0,Type=0,Stage=0,Steps=0,Shots=0,Failures=0,Passed=0,Live=0;
        bool CameraOn=false,Entered=false,Exited=false,Sound=false,Moving=false,Steered=false,Opened=false,Ground=false;
        double Last=0.,Wall=0.,Game=0.,Render=0.,GPU=0.,CPU=0.,Traffic=0.,Motion=0.,Error=0.,Distance=0.;
        double Top=0.,Damage=0.,MaxDoor=0.,MaxRoll=0.;
        bool Lamp=false,Beam=false,Flash=false;
        FVector ParkedAt{};
        int Samples=0;
        FDelegateHandle Grab;
    };
    TUniquePtr<FFleetSample> Check;
    void Collect(FFleetSample& Q,int Slot){
        const int TileW=400,TileH=225,Cols=4,Rows=7;
        int Id=Q.Type;
        auto& Page=Q.Pages[Slot/4];
        if(Page.Num()==0)Page.Init(FColor::Black,TileW*TileH*Cols*Rows);
        if(Q.Grab.IsValid())UGameViewportClient::OnScreenshotCaptured().Remove(Q.Grab);
        Q.Grab=UGameViewportClient::OnScreenshotCaptured().AddLambda([&Q,Slot,Id](int W,int H,const TArray<FColor>& In){
            if(In.Num()!=W*H||H<2||W<2)return;
            for(int Y=0;Y<TileH;Y++)for(int X=0;X<TileW;X++){
                int U=(X*W+W/2)/TileW,V=(Y*H+H/2)/TileH;
                auto C=In[FMath::Clamp(V*W+U,0,In.Num()-1)];C.A=255;
                Q.Pages[Slot/4][((Id%Rows)*TileH+Y)*TileW*Cols+(Slot%Cols)*TileW+X]=C;
            }
            Q.Shots++;
            if((Id%Rows)==Rows-1&&Slot%Cols==Cols-1){
                TArray64<uint8> Encoded;
                FImageUtils::PNGCompressImageArray(TileW*Cols,TileH*Rows,TArrayView64<const FColor>(Q.Pages[Slot/4]),Encoded);
                FFileHelper::SaveArrayToFile(Encoded,*(FPaths::ProjectSavedDir()/FString::Printf(TEXT("%s-%d.png"),Slot<4?TEXT("Profiles"):TEXT("Cockpits"),Id/Rows+1)));
            }
        });
        FScreenshotRequest::RequestScreenshot(false);
    }
    bool FleetCheck(ABayWalker* P,double Dt){
        if(!Check)Check=MakeUnique<FFleetSample>();
        auto& Q=*Check;Q.Frame++;
        if(Q.Frame<210){
            // Sample steady rendering before enabling screenshots or moving a
            // single vehicle for inspection. Read RHI times in native cycles.
            double Now=FPlatformTime::Seconds();
            if(Q.Frame>70){
                Q.Samples++;Q.Wall+=Now-Q.Last;
                Q.Game+=FPlatformTime::ToMilliseconds(GGameThreadTime);
                Q.Render+=FPlatformTime::ToMilliseconds(GRenderThreadTime);
                Q.GPU+=FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
                Q.CPU+=FPlatformTime::GetCPUTime().CPUTimePct;
                Q.Traffic+=TrafficCost;Q.Motion+=AnimCost;
                int Live=0;
                for(auto& Rig:Garage)if(Rig->Live&&!Rig->Owned){
                    Live++;Q.Error=FMath::Max(Q.Error,FMath::Abs(Rig->At().Z-Rig->Data->Rest));
                    Q.Distance+=FMath::Abs(Rig->Speed)*Dt/100.;
                }
                Q.Live=FMath::Max(Live,Q.Live);
            }
            Q.Last=Now;
            if(Q.Frame==209){
                double N=Q.Samples;
                UE_LOG(LogTemp,Display,TEXT("Fleet review baseline: %.1f fps, %.2f ms, game %.2f, render %.2f, GPU %.2f, CPU %.1f%%, memory %lld MiB, routing %.3f ms, animation+audio %.3f ms, %d traffic, %.2f cm max lift, %.0f m driven"),
                    N/Q.Wall,Q.Wall*1000./N,Q.Game/N,Q.Render/N,Q.GPU/N,Q.CPU/N,int64(FPlatformMemory::GetStats().UsedPhysical>>20),
                    Q.Traffic/N,Q.Motion/N,Q.Live,Q.Error,Q.Distance);
            }
            return false;
        }
        if(Q.Type>=Motor::Count){
            if(Q.Grab.IsValid())UGameViewportClient::OnScreenshotCaptured().Remove(Q.Grab);
            UE_LOG(LogTemp,Display,TEXT("Fleet review end: %d passed, %d failed, %d views"),Q.Passed,Q.Failures,Q.Shots);
            FPlatformMisc::RequestExit(false);return true;
        }
        Q.Steps++;
        auto Advance=[&](){Q.Stage++;Q.Steps=0;};
        if(Q.Stage==0){
            Q.Sample=nullptr;
            for(auto& Rig:Garage)if(int(Rig->Data->Type)==Q.Type){Q.Sample=Rig.Get();break;}
            if(!Q.Sample){Q.Failures++;Q.Type++;return true;}
            auto& R=*Q.Sample;
            Q.Hull=R.Root;Q.Entered=Q.Exited=Q.Sound=Q.Moving=Q.Steered=Q.Opened=Q.Ground=false;
            Q.Top=Q.Damage=Q.MaxDoor=Q.MaxRoll=0.;
            G->Night=G->Raining=false;G->Atmosphere();
            R.Root->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            R.Root->SetVisibility(true,true);R.Live=true;R.Parked=true;R.Owned=false;
            FVector Here=ClearPosition(R,{2640.,8320.,R.Data->Rest},FRotator(0,180,0));
            R.Root->SetWorldLocationAndRotation(Here,FRotator(0,180,0),false,nullptr,ETeleportType::TeleportPhysics);
            Park(R);R.Owned=false;R.Occupied=R.Motor=Q.Type!=0;R.Speed=0.;
            R.Lights=true;R.Hazard=false;R.Parked=true;R.HasPassenger=R.Passenger.Base!=nullptr;
            R.OpenDoor=-1;R.HoodOpen=R.AllDoors=R.BootOpen=false;
            DetailLevel(R,true,true);Repair(R.Root);
            P->Driving=P->Free=false;P->Transfer=0;P->View=0;P->Speed=0.;
            P->SetActorEnableCollision(true);
            FVector Feet=R.Access(R.Data->Type==Motor::Transit?1:0);Feet.Z=104.;
            P->SetActorLocation(Feet,false,nullptr,ETeleportType::TeleportPhysics);
            Q.ParkingSpot=R.At();
            Q.Stand=Q.CameraOn=true;
            R.Root->SetSimulatePhysics(false);
            FVector Stand(0,0,47000.);
            R.Root->SetWorldLocationAndRotation(Stand+NY::Z*R.Data->Rest,FRotator::ZeroRotator);
            if(!Q.Backdrop){
                Motor::FSurface Surface;
                FColor Grey(107,116,128,80);
                Motor::FSurface Ground;
                Ground.Block(Stand-NY::Z*5.,FVector(3500.,3500.,5.),Grey);
                Q.Plinth=Ground.Install(Root,R.Finish,false);
                Q.Plinth->SetCastShadow(false);
                for(double Side:{-1.,1.}){
                    Surface.Block(Stand+FVector(0,Side*3200.,0.),FVector(3300.,10.,2250.),Grey);
                    Surface.Block(Stand+FVector(Side*3200.,0,0.),FVector(10.,3300.,2250.),Grey);
                }
                Q.Backdrop=Surface.Install(Root,R.Finish,false);
                Q.Backdrop->SetCastShadow(false);
            }
            G->Mist->GetComponent()->SetFogDensity(.00001f);
            G->Sun->GetLightComponent()->SetLightColor(FLinearColor::White);
            G->Sun->SetActorRotation(FRotator(-49,133,0));
            Q.Aim=Stand+NY::Z*(R.Data->Height*.52);
            Advance();
        }
        auto& R=*Q.Sample;
        const auto& D=*R.Data;
        if(Q.Stage==1){
            const int ViewIndex=FMath::Min(4,Q.Steps/6);
            const FVector Offsets[]={R.Fwd(),-R.Side(),-R.Fwd(),NY::Z+R.Fwd()*.00001,(R.Fwd()*.77-R.Side()*.95+NY::Z*.34)};
            // A horizontal orthographic camera looks through the slab below
            // wheel level. Use the uninterrupted wall for these elevations.
            Q.Plinth->SetVisibility(ViewIndex>=3);
            Q.Ortho=ViewIndex==4?0.f:ViewIndex%2==0?D.Height*(D.Type==Motor::Patrol?1.66:1.46):D.Length*.745;
            Q.Camera=Q.Aim+Offsets[ViewIndex]*(ViewIndex==4?D.Length*.81:1520.);
            if(Q.Steps%6==5)Collect(Q,ViewIndex);
            if(Q.Steps==31){
                Q.CameraOn=Q.Stand=false;Q.Ortho=0;
                G->Atmosphere();
                R.Root->SetWorldLocationAndRotation(Q.ParkingSpot,FRotator(0,0,0),false,nullptr,ETeleportType::TeleportPhysics);
                RoadMode(R,false);
                FVector Feet=R.Access(R.Data->Type==Motor::Transit?1:0);Feet.Z=105;
                P->SetActorLocation(Feet,false,nullptr,ETeleportType::TeleportPhysics);
                P->Interact();
                if(P->Transfer!=1||Current!=&R){
                    UE_LOG(LogTemp,Display,TEXT("Fleet review interaction failed %s at %s: %s"),D.Name,*R.At().ToString(),*Message);
                    P->Transfer=0;SetActive(R,P);P->EnterCar();Advance();
                }else{Q.Entered=true;Advance();}
            }
        }else if(Q.Stage==2){
            if(P->Transferring())P->Transition(.112);
            Q.MaxDoor=FMath::Max(Q.MaxDoor,FMath::Max(R.DoorT[0],R.DoorT[1]));
            if(!P->Transferring()){
                R.Horn=true;R.Signal=-1;R.SignalTime=1.5;R.HighBeam=true;
                P->Lights=true;P->CarLights(false);
                P->View=2;P->CenterView();Advance();
            }
        }else if(Q.Stage==3){
            P->Drive(Dt,.77,.23,false);P->UpdateChase(Dt);
            Q.Ground|=P->Contacts==4;Q.Sound|=R.Audible&&R.Audio.Wave;
            Q.Top=FMath::Max(Q.Top,P->Speed);Q.Steered|=FMath::Abs(R.Steer)>1.;
            Q.MaxRoll=FMath::Max(Q.MaxRoll,FMath::Abs(R.Tires[0].Angle));
            if(Q.Steps==4)R.Horn=false;
            if(Q.Steps==14)Collect(Q,5);
            if(Q.Steps>=16){
                P->View=0;P->CenterView();G->Night=true;G->Raining=true;G->Atmosphere();R.Hazard=true;
                R.Beacons=D.Service();Advance();
            }
        }else if(Q.Stage==4){
            P->Drive(Dt,0.,0.,true);P->UpdateChase(Dt);
            if(Q.Steps==12)Collect(Q,6);
            if(Q.Steps>=14&&(R.Root->GetPhysicsLinearVelocity().Size()<64.||Q.Steps>42)){
                Strike(R.Root,R.ToWorld({D.Length*.47,-D.Width*.32,3.}),-R.Fwd(),415.);
                UpdateCrashes(Dt);Q.Damage=ChassisStates.FindChecked(R.Root).Damage;
                Q.Lamp=R.Lights;Q.Beam=R.HighBeam;Q.Flash=R.Hazard;
                P->LeaveCar();Advance();
            }
        }else if(Q.Stage==5){
            if(P->Transferring())P->Transition(.094);
            if(!P->Transferring()){
                Q.Exited=!P->Driving&&R.Parked;
                Q.CameraOn=true;
                Q.ParkedAt=R.At();
                Q.Camera=R.ToWorld({-D.Length*.85,-FMath::Min(447.,D.Length*.71),D.Height*1.34-D.Rest});
                Q.Aim=R.ToWorld({-20.,0.,D.Height*.52-D.Rest});
                R.HoodOpen=R.BootOpen=R.AllDoors=true;
                G->Night=false;G->Atmosphere();Advance();
            }
        }else if(Q.Stage==6){
            if(Q.Steps==11)Collect(Q,7);
            if(Q.Steps>=13){
                Q.Opened=R.HoodT>.6&&R.BootT>.6&&R.DoorT[0]>.55;
                R.HoodOpen=R.BootOpen=R.AllDoors=false;
                if(Q.Exited)P->Interact();
                Advance();
            }
        }else if(Q.Stage==7){
            if(P->Transferring())P->Transition(.25);
            if(!P->Transferring()){
                auto& S=ChassisStates.FindChecked(R.Root);
                bool Stable=R.Lights==Q.Lamp&&R.HighBeam==Q.Beam&&R.Hazard==Q.Flash;
                bool Same=Current==&R&&P->Driving&&Q.Hull==G->Body&&Q.Damage>0&&S.Damage==Q.Damage&&R.Broken[0]&&Stable&&FVector::Dist(R.At(),Q.ParkedAt)<5.;
                if(!Same)UE_LOG(LogTemp,Display,TEXT("Fleet review detail: identity %d drive %d lamp %d hazard %d break %d damage preserved %d moved %.1f cm"),
                    int(Current==&R&&Q.Hull==G->Body),int(P->Driving),int(Stable),int(R.Hazard),int(R.Broken[0]),int(S.Damage==Q.Damage),FVector::Dist(R.At(),Q.ParkedAt));
                bool Good=Same&&Q.Entered&&Q.Exited&&Q.Top>2.&&Q.Steered&&Q.Ground&&Q.Sound&&Q.MaxRoll>0.&&Q.Opened;
                if(Good)Q.Passed++;else Q.Failures++;
                UE_LOG(LogTemp,Display,TEXT("Fleet review %s %s entry %d exit %d persist %d speed %.1f cm/s contacts %d steer %d roll %.1f audio %d doors %.2f panels %d damage %.3f"),
                    Good?TEXT("PASS"):TEXT("CHECK"),D.Name,int(Q.Entered),int(Q.Exited),int(Same),Q.Top,int(Q.Ground),int(Q.Steered),Q.MaxRoll,int(Q.Sound),Q.MaxDoor,int(Q.Opened),S.Damage);
                R.Owned=false;Recycle(R.Root);
                Q.CameraOn=false;Q.Stage=Q.Steps=0;Q.Type++;P->Driving=false;
                return true;
            }
        }
        UpdateCrashes(Dt);
        Seconds+=Dt;
        UpdateFleet(P,Q.Stage==2||Q.Stage==5||Q.Stage==6?.093f:float(Dt));
        return true;
    }
#endif
