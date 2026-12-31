// The pawn follows the selected hull while driving. The hull and all its
// attached components stay in the world during both phases of a handoff.
void ABayWalker::ResetAt(bool Race){
    auto& A=*City->Atlas;
    A.RequestCar=nullptr;A.MessageLife=0.;
    if(A.Current!=A.Original){
        A.Current->OpenDoor=-1;
        A.Park(*A.Current);
        A.SetActive(*A.Original,this);
    }
    Transfer=0;TransferTime=0;ChangeDriver=false;
    auto& R=*A.Original;
    auto* B=R.Root;
    A.Repair(B);
    A.LensTime=0.f;
    R.Request=0.;R.Ride=0.;R.Height=0;R.OpenDoor=-1;
    R.HoodOpen=R.BootOpen=R.AllDoors=R.Hazard=R.HighBeam=false;
    R.HoodT=R.BootT=R.Grime=0.;
    R.Lights=Lights=true;
    for(auto& T:R.DoorT)T=0.;
    // If a car the player left on Fifth is over the original parking spot,
    // look along the same curb. Never spawn two vehicles inside each other.
    FVector Place=A.ClearPosition(R,Parking,FRotator(0,180,0));
    B->SetWorldLocationAndRotation(Place,FRotator(0,180,0),false,nullptr,ETeleportType::TeleportPhysics);
    A.Park(R);
    for(int I=0;I<4;I++)Motor::WheelPose(R,I,R.Data->Rest,0.,0.,0.);
    CarLights(false);
    Driving=Free=MapOpen=false;Room=0;View=0;Speed=Spin=Steer=0;Height=0;
    Step=Race?0:-1;Clock=0;
    SetActorLocation(FifthSpawn+(Place-Parking),false,nullptr,ETeleportType::TeleportPhysics);
    SetActorEnableCollision(true);
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    if(Controller)Controller->SetControlRotation(FRotator(2,-137,0));
    if(Race)EnterCar();
}
void ABayWalker::CenterView(){
    CameraReset=true;Orbit=0.;Pitch=RestPitch;ReturnTime=0.;
}
void ABayWalker::EnterCar(){
    auto& A=*City->Atlas;
    auto& R=*A.Current;
    R.Owned=R.Occupied=R.Live=true;
    R.Parked=R.ServiceStop=R.Loaded=R.Horn=false;
    R.Request=0.;R.OpenDoor=-1;R.DoorAction=0.;
    if(!R.Motor)R.Audio.Start=1.;
    R.Motor=true;if(!R.Gear)R.Gear=1;
    R.Audio.Clunk=.64;
    Transfer=0;ChangeDriver=false;A.RequestCar=nullptr;
    Driving=true;Free=MapOpen=false;Room=0;CenterView();
    GetCharacterMovement()->DisableMovement();
    SetActorEnableCollision(false);
    City->RefreshBarriers(R.At());
    A.RoadMode(R,true);A.SetActive(R,this);
    SetActorLocation(R.At()+FVector(0,0,90),false,nullptr,ETeleportType::TeleportPhysics);
    if(Controller)Controller->SetControlRotation(FRotator(0,R.Root->GetComponentRotation().Yaw,0));
}
bool ABayWalker::FindExit(int Side,FVector& Destination){
    auto& R=*City->Atlas->Current;
    if(R.Data->Type==Motor::Transit&&Side==0)return false;
    FVector Door=R.Access(Side);
    const double Radius=GetCapsuleComponent()->GetScaledCapsuleRadius();
    const double Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(DoorClearance),false,this);
    Params.AddIgnoredActor(R.Root->GetOwner());
    auto* W=GetWorld();
    FHitResult Ground;
    if(!W->LineTraceSingleByChannel(Ground,Door+Motor::Z*45.,Door-Motor::Z*172.,ECC_Visibility,Params)
        ||Ground.Normal.Z<.72||FMath::Abs(Ground.ImpactPoint.Z-R.At().Z+R.Data->Rest)>43.)return false;
    Destination=Ground.ImpactPoint+Motor::Z*(Half+4.);
    if(W->OverlapBlockingTestByChannel(Destination,FQuat::Identity,ECC_Pawn,
        FCollisionShape::MakeCapsule(Radius,Half),Params))return false;
    FHitResult Hit;
    const FVector Hinge=R.ToWorld(R.Doors[Side]->GetRelativeLocation());
    const FVector From=FVector(Hinge.X,Hinge.Y,Destination.Z);
    return !W->SweepSingleByChannel(Hit,From,Destination,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(24.f),Params);
}
void ABayWalker::Interact(){
    if(Transferring()||Free||Room)return;
    if(Driving){LeaveCar();return;}
    auto& A=*City->Atlas;
    int Side=0;
    auto* Pick=A.Closest(GetActorLocation(),Side);
    if(!Pick){A.Notify(TEXT("Move closer to a front door."));return;}
    auto& R=*Pick;
    if(R.Root->GetPhysicsLinearVelocity().Size2D()>27.){
        if(!R.Owned&&FMath::Abs(R.Speed)<1150.){
            A.RequestCar=&R;R.Request=4.5;
            A.Notify(TEXT("Driver stopping. Wait beside the door."));
        }else A.Notify(TEXT("Wait for the vehicle to slow down."));
        return;
    }
    auto* Prev=A.Current;
    A.SetActive(R,this);
    FVector Spot;
    if(!FindExit(Side,Spot)||!A.CanReach(R,GetActorLocation(),Spot)){
        Side=1-Side;
        if(!FindExit(Side,Spot)||!A.CanReach(R,GetActorLocation(),Spot)){
            A.SetActive(*Prev,this);A.RequestCar=nullptr;
            A.Notify(TEXT("Door blocked. Try the other side."));return;
        }
    }
    A.RequestCar=nullptr;A.MessageLife=0.;
    ChangeDriver=R.Occupied&&!R.Owned;
    Transfer=1;TransferTime=0.;TransferDuration=ChangeDriver?2.15:1.26;
    EntrySide=Side;EntryFoot=Spot;
    StartEye=GetActorLocation()+Motor::Z*68.;StartAim=GetControlRotation();
    EndEye=Spot+Motor::Z*68.;
    R.Owned=true;R.Request=0.;R.Parked=true;R.Brake=true;R.OpenDoor=Side;
    R.ServiceStop=false;R.Loaded=false;R.Occupied=true;R.Horn=false;
    R.Audio.Clunk=.5;
    R.Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
    R.Root->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    R.Root->SetLinearDamping(3.f);
    R.Speed=0.;R.Steer=0.;R.Throttle=0.;
    GetCharacterMovement()->DisableMovement();SetActorEnableCollision(false);
    CenterView();
}
void ABayWalker::LeaveCar(){
    if(Transferring()||!Driving)return;
    auto& A=*City->Atlas;
    auto& R=*A.Current;
    GuardWalls();
    if(R.Root->GetPhysicsLinearVelocity().Size()>110.||R.Root->GetUpVector().Z<.86){
        A.Notify(TEXT("Stop on level ground to get out."));return;
    }
    for(int Side:{0,1}){
        if(!FindExit(Side,EntryFoot))continue;
        EntrySide=Side;
        Transfer=-1;TransferTime=0.;TransferDuration=1.24;ChangeDriver=false;
        R.OpenDoor=Side;R.Audio.Clunk=.48;R.Horn=false;
        EndEye=EntryFoot+Motor::Z*68.;
        R.Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
        R.Root->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        return;
    }
    A.Notify(TEXT("Both doors are blocked. Move to a clear spot."));
}
void ABayWalker::Transition(double Dt){
    auto& A=*City->Atlas;
    auto& R=*A.Current;
    const double Before=TransferTime;
    TransferTime=FMath::Min(TransferDuration,TransferTime+Dt);
    double T=TransferTime/TransferDuration;
    R.OpenDoor=T<.8?EntrySide:-1;
    R.LeaveSide=EntrySide;
    if(Transfer>0){
        if(ChangeDriver&&Before<.91&&TransferTime>=.91)A.StepAside(R,EntrySide);
        R.DoorAction=ChangeDriver&&TransferTime<.91?FMath::SmoothStep(.24,.86,TransferTime):
            1.-FMath::SmoothStep(ChangeDriver?.99:.33,TransferDuration-.26,TransferTime);
        SetActorLocation(FMath::Lerp(StartEye-Motor::Z*68.,EntryFoot,FMath::SmoothStep(0.,.39,TransferTime)));
    }else{
        Drive(Dt,0,0,true);UpdateChase(Dt);
        R.DoorAction=FMath::SmoothStep(.23,.81,T);
    }
    if(T<1.)return;
    if(Transfer>0){EnterCar();return;}
    Transfer=0;R.OpenDoor=-1;R.DoorAction=0.;
    if(!FindExit(EntrySide,EntryFoot)){
        A.Notify(TEXT("Door obstructed. Try again in a moment."));return;
    }
    A.Park(R);
    Driving=false;Step=-1;Speed=Steer=0.;Braking=false;
    SetActorLocation(EntryFoot,false,nullptr,ETeleportType::TeleportPhysics);
    SetActorEnableCollision(true);
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Controller->SetControlRotation(FRotator(-7.,R.Root->GetComponentRotation().Yaw+(EntrySide?-52.:52.),0.));
}
void ABayWalker::CarLights(bool Brake){
    Braking=Brake;
    auto& R=*City->Atlas->Current;R.Lights=Lights;R.Brake=Brake;
}
