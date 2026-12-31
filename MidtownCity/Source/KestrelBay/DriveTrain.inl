namespace Motor {
struct FCommand {
    double Accel=0,Resist=0;
    bool Stop=false;
};
static double Ratio(const FSpec& D,int G){
    if(D.Plant==EV)return 1.;
    static const double Car[]={3.33,4.16,2.64,1.76,1.22,1.,.77,.63,.52};
    static const double Commercial[]={4.75,4.98,2.91,1.69,1.19,.92,.72};
    static const double Classic[]={2.32,2.84,1.55,1.,.70};
    if(D.Type==Town)return Classic[FMath::Clamp(G,0,4)];
    return D.Heavy()?Commercial[FMath::Clamp(G,0,6)]:Car[FMath::Clamp(G,0,8)];
}
static FCommand Powertrain(FRig& R,double GasIn,bool Hand,double Dt){
    const auto& D=*R.Data;
    const bool EVMode=D.Plant==EV,DieselMode=D.Plant==Diesel;
    const double Idle=DieselMode?630.:790.,Redline=EVMode?18100.:DieselMode?3600.:D.Type==Town?5350.:6750.;
    double V=FMath::Abs(R.Speed);
    const bool Reversing=R.Speed< -55.;
    bool Stopping=Hand||(GasIn*R.Speed<0.&&V>55.);
    double Request=R.Motor&&!Stopping?GasIn:0.;
    R.Throttle=FMath::FInterpConstantTo(R.Throttle,Request,Dt,Stopping?25.:EVMode?11.:6.);
    R.BrakeForce=Hand?1.:Stopping?FMath::Abs(GasIn):0.;
    R.Brake=Stopping;
    int32 Last=R.Gear;
    R.Clutch=FMath::Max(0.,R.Clutch-Dt);
    int High=D.Type==Town?4:D.Heavy()?6:8;
    double Base=V*60./(2.*UE_PI*D.Radius)*D.FinalDrive;
    if(!R.Motor)R.Gear=0;
    else if(Reversing||Request<0.)R.Gear=-1;
    else if(R.Gear<1)R.Gear=1;
    else if(!EVMode&&R.Clutch==0.){
        double Rev=Base*Ratio(D,R.Gear);
        if(Rev>Redline*(.56+.34*FMath::Abs(Request))&&R.Gear<High)R.Gear++;
        else if(R.Gear>1&&Rev<Redline*(.23+.11*FMath::Abs(Request))&&Base*Ratio(D,R.Gear-1)<Redline*.83)R.Gear--;
    }
    if(Last!=R.Gear&&!EVMode){
        R.Clutch=D.Heavy()?.32:.21;
        R.Audio.Clunk=.56;
    }
    const double Gear=Ratio(D,R.Gear),Axle=Gear*D.FinalDrive;
    double RPM=Base*Gear;
    if(!EVMode)RPM=FMath::Max(Idle+FMath::Abs(R.Throttle)*1080.,RPM);
    if(D.Plant==Mixed&&V<325.&&FMath::Abs(Request)<.34)RPM=V*.6;
    R.RPM=FMath::FInterpTo(R.RPM,R.Motor?FMath::Min(RPM,Redline):0.,Dt,10.);
    double Rev=R.RPM/Redline;
    double Curve=EVMode?FMath::Min(1.,.39/FMath::Max(.02,Rev)):
        FMath::Clamp(1.-1.48*FMath::Square(Rev-(DieselMode?.47:.61)),.42,1.);
    if(!EVMode&&R.Clutch>0.)Curve*=.46;
    // Convert torque at the crankshaft to acceleration at the tire contact.
    const double Tractive=10000.*D.Torque*Curve*Axle*.91/(D.Radius*D.Kg);
    double Requested=R.Throttle*Tractive;
    double MaxSpeed=R.Throttle<0.?(D.Heavy()?810.:1270.):D.Top();
    if(V>=MaxSpeed&&R.Speed*Requested>0.)Requested=0.;
    if(!EVMode&&Rev>.985)Requested*=.45;
    double Area=.0001*D.Width*D.Height*.82;
    double Drag=.5*1.225*(D.Heavy()?.68:EVMode?.225:.325)*Area*FMath::Square(V*.01)*100./D.Kg;
    double Loss=Drag+FMath::Min(16.,V*1.4);
    if(Stopping)Loss+=R.BrakeForce*(D.Heavy()?752.:D.Type==Roadster?1260.:1080.);
    else if(FMath::Abs(GasIn)<.025)Loss+=FMath::Min(V*1.8,EVMode?162.:D.Plant==Mixed?105.:44.);
    Loss=FMath::Min(V/FMath::Max(.001,Dt),Loss);
    if(Stopping)Requested=0.;
    return {Requested,-FMath::Sign(R.Speed)*Loss,Stopping};
}
static double TireShare(const FSpec& D,int I){
    if(D.Drive==Both)return I<2?.47:.53;
    return (D.Drive==Front)==(I<2)?1.:0.;
}
static void WheelPose(FRig& R,int I,double Travel,double LocalSpeed,double WheelYaw,double Dt){
    auto& W=R.Tires[I];const auto& D=*R.Data;
    const double Radius=D.Radius*(1.-.24*W.Damage);
    W.Extension=Travel;
    W.Omega=LocalSpeed/Radius;
    W.Angle=FMath::Fmod(W.Angle-FMath::RadiansToDegrees(W.Omega*Dt),360.);
    W.Pivot->SetRelativeLocationAndRotation(D.Mount(I)+Z*(Radius-Travel),FRotator(0,WheelYaw,0));
    W.Rotor->SetRelativeRotation(FRotator(W.Angle,0,0));
    if(W.Strut)W.Strut->SetRelativeScale3D(FVector(1,1,FMath::Clamp((Travel-Radius)/(D.Rest-D.Radius),.38,1.6)));
}
// The same torque, brake, gear and steering state drives human and AI cars.
// Vehicles under direct control use independent contact patches at each hub.
static int WheelForces(FRig& R,ABayMode& G,ACharacter* Driver,double Gas,double Turn,bool Hand,double Dt){
    const FSpec& D=*R.Data;
    auto* Body=R.Root;
    const FVector Up=Body->GetUpVector(),Fwd=Body->GetForwardVector();
    const FVector Velocity=Body->GetPhysicsLinearVelocity();
    R.Speed=Velocity|Fwd;
    const double Fraction=FMath::Min(1.,FMath::Abs(R.Speed)/D.Top());
    if(R.Speed>D.Top()||R.Speed< -1300.)Body->SetPhysicsLinearVelocity(Velocity+Fwd*(FMath::Clamp(R.Speed,-1300.,D.Top())-R.Speed));
    auto Cmd=Powertrain(R,Gas,Hand,Dt);
    const double Ride=D.Rest+(R.Height==1?8.:R.Height==2?-6.:-4.*Fraction);
    R.Steer=FMath::FInterpTo(R.Steer,Turn*D.Lock/(1.+(D.Heavy()?4.6:5.)*Fraction),Dt,D.Heavy()?5.1:8.4);
    const double MaxTravel=D.Rest+(D.Heavy()?26.:19.);
    double Slip=0.;int Contacts=0;
    FCollisionQueryParams Params;
    Params.AddIgnoredActor(Body->GetOwner());Params.AddIgnoredActor(Driver);
    FVector Acceleration[4]{},Apply[4]{};
    double Remaining[4]{},Torque[4]{};
    for(int I=0;I<4;I++){
        auto& Wheel=R.Tires[I];
        double Yaw=0.;
        if(I<2&&FMath::Abs(R.Steer)>.01){
            const double TrackRadius=D.Base/FMath::Tan(FMath::DegreesToRadians(R.Steer));
            Yaw=FMath::RadiansToDegrees(FMath::Atan(D.Base/(TrackRadius-D.Mount(I).Y)));
        }
        FVector Axle=Body->GetComponentTransform().TransformPosition(D.Mount(I));
        const FVector Speed=Body->GetPhysicsLinearVelocityAtPoint(Axle);
        FHitResult Hit;
        double Travel=MaxTravel;
        Wheel.Ground=G.GetWorld()->LineTraceSingleByChannel(Hit,Axle+Up*19.,Axle-Up*MaxTravel,ECC_Visibility,Params)&&Hit.Normal.Z>.62;
        const FVector N=Wheel.Ground?Hit.Normal:Up;
        const FVector Along=FVector::VectorPlaneProject(Fwd.RotateAngleAxis(Yaw,Up),N).GetSafeNormal();
        Wheel.Slip=0.;Wheel.Load=0.;
        if(Wheel.Ground){
            ++Contacts;
            Travel=Hit.Distance-19.;
            double Damage=Wheel.Damage;
            const double Compression=Ride-Travel-Damage*7.;
            double Damper=D.Damping*(1.-Damage*.44);
            // Keep rebound damping stable when a render frame spans many substeps.
            Damper=FMath::Min(Damper,.97/FMath::Max(Dt,.004));
            double Spring=FMath::Clamp(980.+Compression*D.Spring-(Speed|N)*Damper,0.,3650.);
            Wheel.Load=Spring*(I<2?2.*D.FrontWeight:2.*(1.-D.FrontWeight));
            if(Travel<Ride-10.&&(Speed|N)<-150.)R.Audio.Thump=FMath::Max(R.Audio.Thump,.55);
            const FVector Across=N^Along;
            const double Grip=Wheel.Load*(G.Raining?.84:1.115)*(1.-Damage*.5);
            const double Lateral=Speed|Across;
            const double SideForce=FMath::Clamp(-Lateral*(Hand&&I>1?1.35:10.8),-.97*Grip,.97*Grip);
            double Available=FMath::Sqrt(FMath::Max(0.,Grip*Grip-SideForce*SideForce));
            double Brake=Cmd.Resist*(I<2?1.12:.88);
            if(Hand&&I>=2)Brake=Cmd.Resist*1.45;
            // Bound wheel braking by local load to keep steering under braking.
            Brake=FMath::Clamp(Brake,-Available,Available);
            double Drive=Cmd.Accel*2.*TireShare(D,I);
            double Force=FMath::Clamp(Drive,-Available,Available);
            Remaining[I]=Available-FMath::Abs(Force);
            Torque[I]=Drive-Force;
            Wheel.Slip=FMath::Clamp((FMath::Abs(Torque[I])+FMath::Abs(Lateral)*2.)/1360.,0.,1.);
            Slip+=Wheel.Slip;
            Acceleration[I]=N*Wheel.Load+Along*(Brake+Force)+Across*SideForce;
            Apply[I]=Axle-Up*FMath::Min(D.Rest*.53,Travel*.57);
        }
        double Local=Speed|Along;
        if(Hand&&I>=2)Local*=.08;
        else Local+=FMath::Sign(Gas)*Wheel.Slip*FMath::Abs(Gas)*85.;
        WheelPose(R,I,FMath::Clamp(Travel,D.Radius+3.,MaxTravel),Local,Yaw,Dt);
    }
    for(int I=0;I<4;I++)if(R.Tires[I].Ground){
        // Limited-slip redistribution across the driven axle.
        double Transfer=FMath::Clamp(.46*Torque[I^1],-Remaining[I],Remaining[I]);
        Body->AddForceAtLocation((Acceleration[I]+Fwd*Transfer)*(Body->GetMass()*.25),Apply[I]);
    }
    R.Slip=Slip*.25;
    return Contacts;
}
}
