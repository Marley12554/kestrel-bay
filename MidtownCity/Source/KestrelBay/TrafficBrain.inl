    struct FLaneData {uint8 Limit=25,Lanes=1,Parking=0,Borough=0;};
    struct FStop {int32 Link;float Along;FString Line;};
    struct FClaim {int32 Car=0;double Expiry=0.;};
    TArray<FLaneData> LaneInfo;
    TArray<FStop> Stops;
    TMultiMap<int32,int32> StopIndex;
    TMultiMap<FString,int32> ByLine;
    TMap<int32,FClaim> Claims;
    int32 FrameNumber=0;
    bool ReadTraffic(){
        TArray<uint8> Bytes;
        if(!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Bay/Traffic.bin"))))return false;
        FMemoryReader File(Bytes);
        int32 Header,M,N;File<<Header<<M<<N;
        if(Header!=0x31465254||M!=Roads.Num()||N<0||12LL+M*4LL+N*20LL!=Bytes.Num())return false;
        LaneInfo.SetNum(M);File.Serialize(LaneInfo.GetData(),M*4LL);
        for(int I=0;I<N;I++){
            FStop Stop;char Name[13]={};File<<Stop.Link<<Stop.Along;File.Serialize(Name,12);
            if(Stop.Link==0||FMath::Abs(Stop.Link)>M)return false;
            Stop.Line=UTF8_TO_TCHAR(Name);
            StopIndex.Add(Stop.Link,I);ByLine.Add(Stop.Line,I);Stops.Add(Stop);
        }
        UE_LOG(LogTemp,Display,TEXT("Fleet streets: %d links, %d bus stop services"),M,N);
        return !File.IsError();
    }
    const FLaneData& Rules(int32 L)const{return LaneInfo[FMath::Abs(L)-1];}
    int Lanes(int32 L)const{
        auto& Info=Rules(L);
        return FMath::Max(1,int(Info.Lanes)/(Road(L).Both?2:1));
    }
    double LaneCenter(int L,const Motor::FSpec& D,double Passing=0.)const{
        const bool Two=Road(L).Both!=0;
        const double Radius=Road(L).Radius;
        const double Side=Two?Radius*.5:0.;
        double Across=Radius*(Two?1.:2.)-(Rules(L).Parking?FMath::Min(Radius*.25,168.):0.);
        double Offset=Two?FMath::Min(Side,Across*.5):0.;
        if(Lanes(L)>1&&Across>=D.Width*2.6)Offset+=(1.-2.*Passing)*FMath::Min(157.,Across*.225);
        return FMath::Clamp(Offset,-Radius+D.Width*.5+15.,Radius-D.Width*.5-15.);
    }
    bool StopSign(int L)const{
        if(Nodes[End(L)].Adj.Num()<3||NY::Core(B(L))||Rules(L).Limit>25||Lanes(L)>1)return false;
        return Road(L).Kind==1&&Road(L).Radius<615.;
    }
    void Furniture(int L,Motor::FSurface& Signs){
        const FVector Direction=(B(L)-A(L)).GetSafeNormal2D(),Side=NY::Right(Direction),Up=NY::Z;
        double Length=FVector::Dist2D(A(L),B(L));
        if(Length<1650.)return;
        if(StopSign(L)){
            const FVector At=B(L)-Direction*599.+Side*(Road(L).Radius+43.);
            Signs.Rod(At,At+Up*272.,3.3,Motor::Metal,8);
            const FVector C=At+Up*247.;
            for(int I=0;I<8;I++){
                auto Edge=[&](int J){double T=(J+.5)*UE_PI/4.;return Side*FMath::Cos(T)+Up*FMath::Sin(T);};
                const FVector P=C+Edge(I)*39.,Q=C+Edge(I+1)*39.;
                Signs.Rod(P,Q,1.7,Motor::Snow,6);
                int Id=Signs.Points.Num();
                for(auto Point:{C,P,Q})Signs.Add(Point,-Direction,FColor(210,5,7,255));
                Signs.Tri(Id,Id+1,Id+2);
            }
            Motor::FSurface Word;
            Motor::Caption(Word,{0,-25.,7.},TEXT("STOP"),FColor(215,214,199,255),3.4);
            Signs.Copy(Word,C-Direction*2.,Direction);
        }
        if(const int* IndexOfStop=StopIndex.Find(L)){
            auto& Stop=Stops[*IndexOfStop];
            const FVector At=A(L)+Direction*Stop.Along+Side*(Road(L).Radius+57.);
            Signs.Rod(At,At+Up*300.,3.,Motor::Metal,9);
            Signs.Rod(At+Up*274.,At+Up*274.-Direction*5.,34.,FColor(8,44,145,255),20);
            Motor::FSurface Word;
            Motor::Caption(Word,{0,-20.,8.},Stop.Line.Left(5),FColor(232,244,254,0),2.55);
            Signs.Copy(Word,At+Up*274.-Direction*6.,Direction);
        }
    }
    // Find a connected route to the next real stop on this service using a
    // bounded graph search. GPS routing has its own independent search state.
    void BusPlan(Motor::FRig& R,int Link){
        R.RouteQueue.Reset();R.Platform=0;
        if(R.Line.IsEmpty()){
            if(const int* Id=StopIndex.Find(Link))R.Line=Stops[*Id].Line;
            else return;
        }
        const FVector Here=R.At(),D=(B(Link)-A(Link)).GetSafeNormal2D();
        int32 Best=-1;double Cost=115000.;
        for(auto It=ByLine.CreateConstKeyIterator(R.Line);It;++It){
            const auto& Stop=Stops[It.Value()];
            if(Stop.Link==R.LastPlatform||!Nodes[End(Stop.Link)].Reach)continue;
            FVector Facing=(B(Stop.Link)-A(Stop.Link)).GetSafeNormal2D();
            FVector Diff=A(Stop.Link)+Facing*Stop.Along-Here;
            if((Diff|D)<360.||(Facing|D)<-.34)continue;
            double Score=Diff.Size2D()+FMath::Abs(Diff|NY::Right(D))*.45;
            if(Score<Cost){Cost=Score;Best=It.Value();}
        }
        if(Best<0){R.Line.Empty();return;}
        auto& Target=Stops[Best];
        if(Target.Link!=Link){
            TArray<int> Queue;TMap<int,int> Via;
            Queue.Add(End(Link));Via.Add(End(Link),0);
            for(int I=0;I<Queue.Num()&&I<400&&!Via.Contains(Begin(Target.Link));I++){
                for(int L:Nodes[Queue[I]].Adj){
                    if((L<0&&!Road(L).Both)||Via.Contains(End(L))||L==-Link||Road(L).Radius<335.)continue;
                    Via.Add(End(L),L);Queue.Add(End(L));
                }
            }
            if(!Via.Contains(Begin(Target.Link)))return;
            R.RouteQueue.Add(Target.Link);
            for(int N=Begin(Target.Link);N!=End(Link);){
                int32 L=Via.FindChecked(N);R.RouteQueue.Add(L);N=Begin(L);
            }
        }
        R.Platform=Target.Link;R.PlatformAt=Target.Along;
    }
    int NextStreet(Motor::FRig& R,int Link,FVector D){
        if(R.Data->Type==Motor::Transit&&R.RouteQueue.Num()){
            int GoalLink=R.RouteQueue.Last();
            if(Begin(GoalLink)==End(Link))return GoalLink;
            R.RouteQueue.Reset();
        }
        int Best=0;double Score=-100.;
        for(int Choice:Nodes[End(Link)].Adj){
            if(Choice==-Link||(Choice<0&&!Road(Choice).Both)||!Nodes[End(Choice)].Reach)continue;
            if(Road(Choice).Radius<R.Data->Width+42.)continue;
            const FVector Facing=(B(Choice)-A(Choice)).GetSafeNormal2D();
            double Value=(D|Facing)+R.Random.FRandRange(0.f,R.Data->Heavy()?.78f:1.57f);
            if(Road(Choice).Name==Road(Link).Name)Value+=.12;
            if(R.Data->Type==Motor::Transit&&StopIndex.Contains(Choice))Value+=.8;
            if(R.Stall>3.&&Choice==R.Planned)Value-=3.;
            for(auto& UnitPtr:Garage)if(UnitPtr->Live&&UnitPtr.Get()!=&R&&FVector::DistSquared2D(UnitPtr->At(),A(Choice)+Facing*680.)<590.*590.)Value-=1.4;
            if(Value>Score){Score=Value;Best=Choice;}
        }
        return Best;
    }
    bool SpawnTraffic(NY::FCar& Car,Motor::FRig& R,FVector Player,FVector Facing,bool WantParked){
        if(Nearby.IsEmpty())return false;
        const auto& D=*R.Data;
        const bool Bus=D.Type==Motor::Transit;
        for(int Try=0;Try<(Bus?35:12);Try++){
            int L=Nearby[R.Random.RandRange(0,Nearby.Num()-1)];
            if(Road(L).Both&&R.Random.FRand()<.5f)L=-L;
            if(Bus&&Try<28&&!StopIndex.Contains(L)){if(Road(L).Both&&StopIndex.Contains(-L))L=-L;else continue;}
            const FLaneData& Info=Rules(L);
            if(D.Heavy()&&Road(L).Radius<415.)continue;
            bool Commercial=Info.Borough==1||Info.Borough==3;
            bool Avenue=Lanes(L)>=2||Road(L).Radius>=612.;
            bool Local=!Avenue&&Info.Limit<=25;
            if(Try<8&&((D.Type==Motor::Taxi&&!Commercial&&!Avenue)||(D.Type==Motor::Crew&&Commercial&&!Local)||
                (D.Type==Motor::BoxTruck&&!Avenue)||(D.Type==Motor::Roadster&&Local)))continue;
            if(WantParked&&(!Info.Parking||Info.Limit>35||Road(L).Radius<465.))continue;
            const double Len=FVector::Dist2D(A(L),B(L));if(Len<D.Length+1170.)continue;
            const double T=R.Random.FRandRange(.215f,.785f);
            FVector Dir=(B(L)-A(L)).GetSafeNormal2D();
            double Lane=LaneCenter(L,D);
            if(WantParked)Lane=Road(L).Radius-D.Width*.5-20.;
            FVector P=FMath::Lerp(A(L),B(L),T)+NY::Right(Dir)*Lane;
            double Dist=FVector::Dist2D(P,Player);
            if(Dist<1760.||Dist>19600.||((P-Player)|Facing)<-7500.)continue;
            if(FrameNumber>5&&Dist<12200.&&((P-Player)|Facing)>Dist*.45)continue;
            bool Clear=true;
            for(auto& Other:Garage)if(Other->Live&&FVector::Dist2D(P,Other->At())<.5*(Other->Data->Length+D.Length)+405.){Clear=false;break;}
            if(!Clear)continue;
            R.Parked=WantParked;Car.Speed=WantParked?0.:R.Random.FRandRange(365.f,715.f);
            if(!Deploy(R.Root,P,Dir.Rotation(),Car.Speed))continue;
            Car.Link=L;Car.Along=T*Len;Car.Lane=Lane;
            R.Planned=0;R.StoppedAt=-1;R.Sight=0;R.Obstacle=99999.;R.LastPlatform=0;
            R.Platform=0;R.Line.Empty();R.RouteQueue.Reset();R.Seen=Seconds;
            if(Bus){BusPlan(R,L);R.Choice=1.1;}
            if(R.Parked){R.Root->SetLinearDamping(3.2f);R.Root->PutRigidBodyToSleep();}
            return true;
        }
        return false;
    }
    void FollowRoute(UBoxComponent* Hull,FVector Target,FVector D,double Speed,float Dt){
        auto& R=Unit(Hull);const auto& Data=*R.Data;
        const FVector At=R.At(),V=Hull->GetPhysicsLinearVelocity()*FVector(1.,1.,0.);
        R.Speed=V|R.Fwd();
        if(R.Request>0||R.Parked||R.ServiceStop)Speed=0.;
        const double Along=(Target-At)|D;
        const double Cross=(Target-At)|NY::Right(D);
        const double Aim=FMath::Clamp(Speed+(Speed>50.?FMath::Clamp(Along*.6,-170.,136.):0.),0.,1900.);
        double Gap=Aim-R.Speed;
        double Pedal=Gap>0.?FMath::Min(.84,Gap/330.):R.Speed>45.?FMath::Max(-1.,Gap/241.):0.;
        bool Hold=Aim<23.&&R.Speed<70.;
        auto Cmd=Motor::Powertrain(R,Pedal,Hold,Dt);
        double Limit=Data.Heavy()?215.:341.;
        double Acc=FMath::Clamp(Cmd.Accel+Cmd.Resist,G->Raining?-690.:-830.,Limit*R.Personality);
        double Forward=FMath::Max(0.,R.Speed+Acc*Dt);
        if(Hold)Forward=0.;
        double Yaw=FRotator::NormalizeAxis(D.Rotation().Yaw+FMath::Clamp(Cross*.083,-26.,26.)-Hull->GetComponentRotation().Yaw);
        double Curvature=FMath::Atan(Data.Base*FMath::DegreesToRadians(Yaw*3.6)/FMath::Max(150.,Forward));
        R.Steer=FMath::FInterpTo(R.Steer,FMath::Clamp(FMath::RadiansToDegrees(Curvature),-Data.Lock,Data.Lock),double(Dt),6.4);
        double Turn=FMath::RadiansToDegrees(Forward/Data.Base*FMath::Tan(FMath::DegreesToRadians(R.Steer)));
        double SideSlip=(V|R.Side())*FMath::Exp(-Dt*7.9);
        Hull->SetPhysicsLinearVelocity(R.Fwd()*Forward+R.Side()*SideSlip);
        Hull->SetPhysicsAngularVelocityInDegrees({0.,0.,FMath::Clamp(Turn,-117.,117.)});
    }
    void Observe(Motor::FRig& R,FVector Direction,double Dt,double& Speed,bool CanPass){
        const auto& D=*R.Data;
        FVector P=R.At();
        const FVector Side=NY::Right(Direction);
        const double Front=D.Length*.5;
        double Nearest=99999.,Lead=0.;
        bool LeftFree=true,RightFree=true,Emergency=false;
        for(auto& Other:Garage){
            if(Other.Get()==&R||!Other->Live)continue;
            FVector Diff=Other->At()-P;
            if(Diff.SizeSquared2D()>4300.*4300.)continue;
            double Ahead=Diff|Direction,Width=Diff|Side;
            const auto& T=*Other->Data;
            if(Other->Beacons&&Other->Motor&&Ahead<0.&&Ahead>-3700.&&FMath::Abs(Width)<455.&&!D.Service())Emergency=true;
            double Len=Front+.5*T.Length;
            if(Ahead>-Len-720.&&Ahead<Len+660.){
                if(Width< -125.&&Width>-523.)LeftFree=false;
                if(Width>125.&&Width<523.)RightFree=false;
            }
            const double ProjectedHalf=(T.Width*FMath::Abs(Other->Side()|Side)+T.Length*FMath::Abs(Other->Fwd()|Side))*.5;
            if(Ahead<35.||FMath::Abs(Width)>D.Width*.5+ProjectedHalf+21.)continue;
            if(Ahead-Len<Nearest){Nearest=Ahead-Len;Lead=FMath::Max(0.,Other->Root->GetPhysicsLinearVelocity()|Direction);}
        }
        for(auto& Person:G->People){
            FVector Diff=Person.Position+Person.SideStep-P;
            double Ahead=Diff|Direction;
            if(Ahead>0.&&Ahead<Front+2170.&&FMath::Abs(Diff|Side)<D.Width*.5+(Person.Moving?113.:52.)&&Ahead-Front-82.<Nearest){
                Nearest=Ahead-Front-82.;Lead=0.;
            }
        }
        R.Sight-=Dt;
        if(R.Sight<=0.){
            R.Sight=R.Near?.115:.27;R.Obstacle=99999.;
            FHitResult Hit;FCollisionQueryParams Params;Params.AddIgnoredActor(R.Root->GetOwner());
            FVector Start=P+Direction*(Front-24.);
            if(G->GetWorld()->SweepSingleByChannel(Hit,Start,Start+Direction*1820.,Direction.Rotation().Quaternion(),
                ECC_Vehicle,FCollisionShape::MakeBox(FVector(21.,D.Width*.431,21.)),Params)){
                auto* Part=Hit.GetComponent();
                if(Part&&Part->GetCollisionObjectType()!=ECC_Vehicle)R.Obstacle=Hit.Distance;
            }
        }
        if(R.Obstacle<Nearest){Nearest=R.Obstacle;Lead=0.;}
        if(Emergency&&RightFree)R.Yield=1.8;
        else R.Yield=FMath::Max(0.,R.Yield-Dt);
        if(R.Yield>0.)Speed=FMath::Min(Speed,280.);
        if(Nearest<3900.){
            const double Margin=D.Heavy()?244.:143.;
            double Buffer=Nearest-Margin;
            double Target=FMath::Min(Lead+Buffer*.96*R.Personality,FMath::Sqrt(FMath::Max(0.,Lead*Lead+1040.*Buffer)));
            if(Buffer<0.)Target=0.;
            Speed=FMath::Min(Speed,FMath::Max(0.,Target));
            if(CanPass&&R.Passing==0.&&LeftFree&&Lead<R.Speed*.65&&Nearest>230.&&Nearest<1620.&&R.Yield<=0.){
                R.Passing=5.;R.Signal=-1;R.SignalTime=1.7;
            }
        }
        if(R.Passing>0.){
            R.Passing=FMath::Max(.05,R.Passing-Dt);
            if(R.Passing<.15&&RightFree){R.Passing=0.;R.Signal=1;R.SignalTime=1.6;}
        }
    }
    void TrafficService(Motor::FRig& R,double Dt,double& Speed,double Along,int L){
        if(!R.ServiceStop){
            if(R.Data->Type==Motor::Transit&&L==R.Platform){
                double Gap=R.PlatformAt-Along-120.;
                Speed=FMath::Min(Speed,FMath::Sqrt(750.*FMath::Max(0.,Gap)));
                if(Gap<65.)R.ServiceStop=true;
            }else if(R.Data->Type==Motor::Taxi){
                R.ServiceDelay-=Dt;
                if(R.ServiceDelay<0.&&Rules(L).Parking&&Along>1150.&&FVector::Dist2D(R.At(),B(L))>1320.)R.ServiceStop=true;
            }
        }
        if(!R.ServiceStop)return;
        Speed=0.;R.Signal=1;R.SignalTime=1.;
        if(R.Root->GetPhysicsLinearVelocity().Size2D()>20.)return;
        R.StopTime+=Dt;
        bool Bus=R.Data->Type==Motor::Transit;
        R.OpenDoor=Bus?1:3;
        if(R.StopTime>=1.1&&!R.Loaded){
            R.HasPassenger=!R.HasPassenger;R.Loaded=true;
            R.Audio.Hiss=Bus?1.:.3;
        }
        if(R.StopTime>(Bus?4.64:3.3)){
            R.ServiceStop=false;R.Loaded=false;R.OpenDoor=-1;R.StopTime=0.;R.ServiceDelay=R.Random.FRandRange(26.,74.);
            R.Signal=-1;R.SignalTime=1.3;R.ServiceCount++;
            if(Bus){R.LastPlatform=R.Platform;BusPlan(R,L);}
        }
    }
    void Cars(FVector Player,FVector Facing,float Dt){
        uint64 StartCycles=FPlatformTime::Cycles64();
        Seconds+=Dt;FrameNumber++;
        if(FrameNumber%240==0)for(auto It=Claims.CreateIterator();It;++It)if(It->Value.Expiry<Seconds)It.RemoveCurrent();
        int Alive=0;
        for(auto& Car:Fleet)if(Car.Link&&!Unit(Car.Root).Owned)Alive++;
        int DesiredCount=(G->Night?19:24)+(NY::Core(Player)?2:-2);
        for(auto& Car:Fleet){
            auto& R=Unit(Car.Root);const auto& D=*R.Data;
            if(R.Owned)continue;
            FVector Offset=R.At()-Player;double Dist=Offset.Size2D();
            bool InFront=(Offset|Facing)>-.25*Dist;
            if(InFront)R.Seen=Seconds;
            if(Car.Link&&R.Request<=0.&&((!InFront&&Dist>14300.&&Seconds-R.Seen>.72)
                ||Dist>56000.||(!InFront&&Dist>9800.&&Alive>DesiredCount&&Seconds-R.Seen>1.4))){
                Car.Link=0;Recycle(R.Root);--Alive;
            }
            if(!Car.Link){
                if(Alive>=DesiredCount||((FrameNumber+R.Serial)%8&&FrameNumber>2))continue;
                bool ParkAtCurb=(R.Serial%5==0||R.Serial==3)&&!D.Heavy()&&!D.Service();
                if(!SpawnTraffic(Car,R,Player,Facing,ParkAtCurb))continue;
                Alive++;
            }
            if(R.Parked)continue;
            if(Sliding(R.Root,Dt)){Car.Speed=0.;continue;}
            const FVector At=R.At(),Heading=(B(Car.Link)-A(Car.Link)).GetSafeNormal2D();
            const double Length=FVector::Dist2D(A(Car.Link),B(Car.Link));
            // Progress follows measured position. Blocking a vehicle must not
            // let its invisible route target run ahead through a red light.
            Car.Along=FMath::Clamp((At-A(Car.Link))|Heading,0.,Length);
            double Distance=Length-Car.Along;
            int Junction=End(Car.Link);const auto& Info=Rules(Car.Link);
            if(D.Type==Motor::Transit&&!R.Platform&&(R.Choice-=Dt)<0.){BusPlan(R,Car.Link);R.Choice=2.;}
            if(!R.Planned&&Distance<3400.)R.Planned=NextStreet(R,Car.Link,Heading);
            double Desired=FMath::Clamp((Info.Limit?Info.Limit:25)*44.704*R.Personality,510.,D.Cruise()+(Info.Limit>=40?620.:0.));
            bool Regulated=Nodes[Junction].Adj.Num()>2;
            bool Crossing=Regulated&&Distance<2260.;
            double Front=D.Length*.5;
            double Line=Distance-Front-FMath::Min(592.,Road(Car.Link).Radius*.83);
            double Bend=0.;
            if(R.Planned){
                FVector Next=(B(R.Planned)-A(R.Planned)).GetSafeNormal2D();
                Bend=Heading.X*Next.Y-Heading.Y*Next.X;
                if(FMath::Abs(Bend)>.49&&Distance<2350.){
                    R.Signal=Bend>0?1:-1;R.SignalTime=1.;
                    Desired=FMath::Min(Desired,(D.Heavy()?294.:415.)+.24*Distance);
                }
            }
            bool MustWait=false;
            if(Crossing&&Line> -110.){
                if(StopSign(Car.Link)){
                    if(Line<125.&&R.Speed<42.)R.Waited+=Dt;
                    if(R.Waited>1.05)R.StoppedAt=Junction;
                    MustWait=R.StoppedAt!=Junction;
                }else{
                    bool Avenue=FMath::Abs(Heading.X)>FMath::Abs(Heading.Y);
                    bool Green=Avenue?G->Cycle<17.:G->Cycle>=23.&&G->Cycle<40.;
                    MustWait=!Green&&Line> -9.;
                }
                if(!MustWait&&Line<455.){
                    auto& Claim=Claims.FindOrAdd(Junction);
                    if(Claim.Expiry>Seconds&&Claim.Car!=R.Serial)MustWait=true;
                    else{Claim.Car=R.Serial;Claim.Expiry=Seconds+(D.Heavy()?3.15:1.86);}
                }
                if(MustWait)Desired=FMath::Min(Desired,FMath::Sqrt(FMath::Max(0.,Line)*895.));
            }
            if(!R.Planned&&Distance<1800.)Desired=FMath::Min(Desired,300.);
            if(D.Type==Motor::Transit||D.Type==Motor::Taxi)TrafficService(R,Dt,Desired,Car.Along,Car.Link);
            Observe(R,Heading,Dt,Desired,!Crossing&&Lanes(Car.Link)>1&&!D.Heavy()&&R.SignalTime<=0.);
            if(R.Request>0.)Desired=0.;
            R.Stall=!MustWait&&R.Request<=0.&&!R.ServiceStop&&FMath::Abs(R.Speed)<27.?R.Stall+Dt:0.;
            if(R.Stall>4.4){
                if(Lanes(Car.Link)>1&&R.Obstacle<850.)R.Passing=3.;
                if(Distance<1850.)R.Planned=NextStreet(R,Car.Link,Heading);
                if(R.Personality>1.02)R.HornTimer=.24;
                R.Stall=1.1;
            }
            if(Distance<FMath::Max(84.,FMath::Abs(R.Speed)*Dt+36.)&&R.Planned){
                if(R.RouteQueue.Num()&&R.RouteQueue.Last()==R.Planned)R.RouteQueue.Pop();
                Car.Link=R.Planned;R.Planned=0;R.Waited=0.;R.StoppedAt=-1;Car.Along=0.;Trips++;
            }
            const FVector Face=(B(Car.Link)-A(Car.Link)).GetSafeNormal2D();
            double Lane=LaneCenter(Car.Link,D,R.Passing>0.?1.:0.);
            if(R.Yield>0.||R.ServiceStop)Lane=Road(Car.Link).Radius-D.Width*.5-24.;
            Car.Lane=FMath::FInterpConstantTo(Car.Lane,Lane,double(Dt),D.Heavy()?90.:133.);
            Car.Speed=FMath::FInterpConstantTo(Car.Speed,Desired,double(Dt),Car.Speed<Desired?298.:978.);
            const FVector Target=A(Car.Link)+Face*Car.Along+NY::Right(Face)*Car.Lane;
            FollowRoute(R.Root,Target,Face,Car.Speed,Dt);
        }
        TrafficCost=FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64()-StartCycles);
    }
