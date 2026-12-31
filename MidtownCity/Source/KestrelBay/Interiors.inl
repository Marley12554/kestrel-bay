namespace Motor {
// Raster lettering is built from real, lit faces on the cluster. Only redraw
// when the gauges change. The instruments remain attached to the dashboard.
static uint16 Glyph(TCHAR C){
    switch(C){
    case '0':return 075557;case '1':return 026227;case '2':return 071747;case '3':return 071717;
    case '4':return 055711;case '5':return 074717;case '6':return 074757;case '7':return 071124;
    case '8':return 075757;case '9':return 075717;
    case 'A':return 025755;case 'B':return 065656;case 'C':return 074447;case 'D':return 065556;
    case 'E':return 074647;case 'F':return 074644;case 'G':return 074557;case 'H':return 055755;
    case 'I':return 072227;case 'J':return 011152;case 'K':return 055655;case 'L':return 044447;
    case 'M':return 057755;case 'N':return 057775;case 'O':return 025552;case 'P':return 075744;
    case 'Q':return 075573;case 'R':return 065655;case 'S':return 074217;case 'T':return 072222;
    case 'U':return 055557;case 'V':return 055552;case 'W':return 055775;case 'X':return 055255;
    case 'Y':return 055222;case 'Z':return 071247;case '-':return 000700;case '.':return 000002;
    default:return 0;
    }
}
static void Caption(FSurface& Mesh,FVector Origin,const FString& CaptionText,FColor C,double Unit){
    for(TCHAR Ch:CaptionText){
        int Mask=Glyph(Ch);
        for(int I=0;I<15;I++)if(Mask&(1<<(14-I))){
            FVector At=Origin+Y*((I%3)*Unit)-Z*((I/3)*Unit),U=Y*(Unit*.46),V=Z*(Unit*.46);
            Mesh.Quad(At-U+V,At+U+V,At+U-V,At-U-V,C);
        }
        Origin+=Y*(Unit*4.);
    }
}
static void Instruments(FRig& R,bool Guide){
    int MPH=FMath::Clamp(FMath::RoundToInt(FMath::Abs(R.Speed)/44.704),0,199);
    int Code=MPH+200*(R.Gear+1)+3000*FMath::Clamp(FMath::FloorToInt(R.Data->Plant==EV?FMath::Abs(R.Throttle)*15.:R.RPM/350.),0,28)+(R.Motor?90000:0)+(Guide?180000:0)+(R.Signal+1)*400000+(R.Brake?2000000:0)+(R.Hazard?4000000:0);
    if(Code==R.DisplayCode||!R.Display)return;
    R.DisplayCode=Code;
    FSurface S;
    if(R.Motor){
        const bool EVCar=R.Data->Plant==EV;
        FColor Aqua(74,204,222,105),Amber(250,156,35,105),White(226,235,248,105);
        Caption(S,{0,-14.4,6.3},FString::FromInt(MPH),White,1.02);
        Caption(S,{0,-13.8,.46},TEXT("MPH"),Aqua,.34);
        Caption(S,{0,-2.2,6.1},R.Gear<0?TEXT("R"):R.Gear==0?TEXT("N"):EVCar?TEXT("D"):FString::Printf(TEXT("D%d"),R.Gear),Amber,.62);
        for(int I=0;I<15;I++){
            const double Frac=EVCar?FMath::Abs(R.Throttle):R.RPM/(R.Data->Plant==Diesel?3600.:6650.);
            FColor C=I<15.*Frac?(I<12?Aqua:Amber):Steel;
            S.Block({0,-14.+I*.88,-3.2},{.03,.32,.53+I*.063},C);
        }
        Caption(S,{0,-14.,-5.4},EVCar?TEXT("POWER"):TEXT("RPM"),Aqua,.29);
        // Display map lanes, the vehicle marker and live indicator state.
        for(double Side:{-1.,1.}){
            S.Rod({0,9.+Side*1.4,5.8},{0,9.+Side*5.,-6.2},.10,Metal,5);
            if(Guide)S.Rod({0,9.+Side*.32,4.},{0,9.+Side*.62,-5.},.11,Aqua,5);
            if(R.Signal==Side||R.Hazard){
                S.Rod({0,8.+Side*3.,6.},{0,8.+Side*5.,6.},.28,Amber,5);
            }
        }
        S.Pad({-.05,9.,-2.},{.14,1.15,2.},R.Brake?FColor(230,36,5,105):White,.36,8,4);
        S.Rod({0,9.,4.},{0,9.,-4.},.03,LED,4);
    }else Caption(S,{0,-6.,1.5},TEXT("PARK"),Metal,.63);
    R.Display->CreateMeshSection(0,S.Points,S.Indices,S.Normals,{},S.Colors,S.Tangents,false);
}
static void Cabin(FBodyDesigner& Build){
    FRig& R=Build.R;
    const FSpec& D=*R.Data; const Kind K=D.Type;
    const bool Luxury=K==Luxe||K==Grand, ElectricDrive=K==Electric, Bus=K==Transit;
    const bool Truck=D.Heavy()||K==Crew||K==Cargo;
    const FColor Upholstery=Finish(D.Trim,64),Edging=Luxury?Bright:Metal;
    FSurface CabinShell,Controls,Trim,Disk,Seat;
    const double W=Build.W,Height=Build.Top,L=Build.L;
    const FVector Floor=Z*D.Rest;
    const double Dash=D.Dash-14.,Top=D.Belt+1.,Bottom=D.Hip-23.;
    const FVector Wheel=D.Helm()+Floor;
    const double SteerRadius=Truck?20.6:17.7;
    const double Rear=Bus?-L+25.:D.Back;
    CabinShell.Block({(Rear+D.Dash)*.5,0,Bottom},{(D.Dash-Rear)*.5,W-9.,2.5},Cloth);
    CabinShell.Block({D.Dash,0,(Bottom+Top)*.5},{2.,W-6.,(Top-Bottom)*.5},Black);
    CabinShell.Pad({Dash+1.,0,Top-9.},{18.,W-9.,10.},Hide,.27,22,10);
    CabinShell.Pad({Dash+3.,0,Top-21.},{12.,W-9.,9.},Upholstery,.24,18,8);
    Trim.Block({Dash-15.,0,Top-11.},{1.,W-11.,1.6},Luxury?FColor(82,40,12,64):Edging);
    Trim.Block({Dash-15.,0,Top-9.},{.81,W-10.,.22},LED);
    Trim.Rod({Dash-10.,26.,Top-23.},{Dash-10.,61.,Top-23.},.49,Black);
    Trim.Pad({Dash-10.,39.,Top-20.},{.87,7.,1.25},Steel,.3);
    for(double Sign:{-1.,1.}){
        for(int J=0;J<2;J++){
            double U=Sign*(J?W-22.:18.);
            Controls.Pad({Dash-16.,U,Top-7.},{1.4,9.,3.5},Black,.18,10,6);
            for(int I=-2;I<=2;I++)Trim.Block({Dash-17.6,U,Top-7.+I*1.1},{.35,8.8,.17},Steel);
            Trim.Block({Dash-18.,U,Top-7.},{.38,1.9,.86},Bright);
        }
        if(!Bus){
            Trim.Pad({D.RoofF-7.,Sign*32.,Height-11.},{7.,24.,1.},Upholstery,.34,10,6);
            Trim.Rod({D.RoofF-28.,Sign*(Build.TopWidth-3.),Height-12.},{D.RoofF-45.,Sign*(Build.TopWidth-3.),Height-12.},1.1,Edging);
        }
    }
    for(int Row=0;Row<D.Rows;Row++){
        for(int J=0;J<2;J++){
            double U=Row==0?D.SeatX():Bus?D.SeatX()-Row*91.-55.:D.SeatX()-Row*(D.Rows>2?89.:94.);
            if(U<Rear+10.)continue;
            const double Y0=(J?1.:-1.)*(Bus?77.:-D.SeatY());
            if(!Row&&J>0&&Bus)continue;
            const double SeatZ=Bus&&Row?D.Hip-12.:D.Hip;
            const FVector H(U,Y0,SeatZ);
            double SW=Bus&&Row?41.:23.6;
            const int Tess=Row?10:18,Steps=Row?5:9;
            Seat.Pad(H+FVector(12,0,-5),{25.,SW,6.},Upholstery,.37,Tess,Steps);
            Seat.Pad(H+FVector(-13.5,0,22.),{7.,SW,28.},Upholstery,.47,Tess,Steps,FRotator(11,0,0).Quaternion());
            Seat.Block(H-Z*16.,{11.,16.,6.},Black);
            if(Bus&&Row){
                Seat.Rod(H-Y*39.+Z*51.,H+Y*39.+Z*51.,1.8,FColor(221,134,26,64));
                Seat.Rod(H+Y*(J?-41.:41.)-Z*18.,H+Y*(J?-41.:41.)+Z*165.,2.,Metal,9);
                continue;
            }
            double Head=FMath::Min(62.,Height-SeatZ-21.);
            Trim.Pad(H+FVector(-19.,0,Head),{7.,14.,10.4},Upholstery,.49,Tess,Steps);
            for(double S:{-1.,1.}){
                Trim.Rod(H+FVector(-17.,S*7.,40.),H+FVector(-19.,S*7.,Head),.8,Metal);
                Trim.Pad(H+FVector(11.,S*21.,-.75),{23.,3.5,5.},Upholstery,.55,Tess,6);
                Trim.Pad(H+FVector(-7.,S*20.,20.),{7.,4.,25.},Upholstery,.55,Tess,6,FRotator(11,0,0).Quaternion());
                Trim.Rod(H+FVector(-5.,S*15.,1.),H+FVector(-13.,S*15.,44.),.37,Edging,5);
            }
            if(Luxury||K==Roadster)for(int I=-2;I<=2;I++){
                for(int J0=0;J0<4;J0++){
                    FVector A=H+FVector(-6.2-J0*1.9,I*5.,5.+J0*9.);
                    Trim.Rod(A,A+FVector(-1.9,4,9),.22,Metal,4);
                    Trim.Rod(A,A+FVector(-1.9,-4,9),.22,Metal,4);
                }
            }
            if(Row>0||J==1){
                double S=J?1.:-1.;
                Trim.Rod(H+FVector(-6.,18.*S,43.),H+FVector(.5,-17.*S,2.),1.2,Rubber,6);
            }
            if(Row>0&&K!=Roadster)Seat.Pad(H-Y*Y0+X*13.-Z*5.,{22.,19.,5.},Upholstery,.34,10,6);
        }
    }
    for(int I=0;I<(D.Rows>1&&!Bus?4:2);I++){
        const double S=I%2?1.:-1.;
        auto& Card=Build.Parts[I];
        double A=I>1?D.Back:D.Pillar,B=I>1?D.Pillar:D.DoorX();
        if(I>1&&D.Rows>2)A=FMath::Lerp(B,A,.63);
        const double Size=FMath::Min((B-A)*.425,55.);
        const double U=B-Size-6.;
        const FVector P(U,S*(W-(K==Roadster?25.:13.)),D.Belt-17.);
        Card.Pad(P,{Size,3.8,16.5},Upholstery,.27,14,6);
        Card.Pad(P+FVector(-5.,-S*4.,-7.),{Size*.63,4.7,3.15},Hide,.32,12,6);
        Card.Rod(P+FVector(-Size*.8,-S*4.,7.),P+FVector(Size*.8,-S*4.,7.),.69,Edging);
        Card.Pad(P+FVector(Size*.55,-S*4.,2.),{7.,1.,1.75},Bright,.44,10,6);
        Card.Rod(P+FVector(Size*.59,0,-12.),P+FVector(Size*.59,-S*4.6,-12.),4.75,Black,16);
        R.DoorHandle[I]=FVector(A+22.,S*W,D.Belt-12.)-Floor;
    }
    if(!Bus){
        double Length=(Dash-D.SeatX()+21.)*.5;
        const FVector Console(Dash-Length,0,D.Hip);
        CabinShell.Pad(Console,{Length,14.,10.},Black,.27);
        Trim.Pad(Console-X*24.+Z*12.,{18.,14.,5.},Upholstery,.43);
        for(int J=0;J<2;J++){
            const FVector P=Console+FVector(2.+J*10.,0,10.4);
            Trim.Rod(P-Z,P,4.1,Black,20);Trim.Ring(P,Z,4.36,.37,Metal,20);
        }
        if(!ElectricDrive){
            R.Shifter=Joint(R.Root,Console-Floor+FVector(22.,0,9.));
            FSurface Lever; Lever.Rod({0,0,0},{-2,0,13},1.38,Metal);
            Lever.Pad({-2,0,13},{3.,3.7,4.4},Hide,.54);
            Lever.Put(R,R.Shifter);
        }
    }else{
        for(double S:{-1.,1.})Trim.Rod({-L+60.,S*35.,Top+112.},{L-165.,S*35.,Top+112.},2.4,Metal,10);
        Trim.Block({D.Dash-50.,-17.,99.},{14.,14.,24.},Stripe);
        R.Destination=NewObject<UProceduralMeshComponent>(R.Root->GetOwner());
        R.Destination->SetupAttachment(R.Root);
        R.Destination->SetRelativeLocationAndRotation({L+3.,0.,D.Height-35.-D.Rest},FRotator(0,180,0));
        R.Destination->SetMaterial(0,R.Finish);
        R.Destination->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        R.Destination->SetCastShadow(false);R.Destination->RegisterComponent();
    }
    // Instrument deck includes a high refresh numeric panel and moving needles.
    const FVector Screen(Dash-(ElectricDrive?34.:22.),Bus?D.SeatY()+35.:0.,D.Belt+(ElectricDrive?4.:1.));
    Controls.Pad(Screen,{1.5,17.5,10.8},Black,.17,18,8);
    auto* Cluster=NewObject<UProceduralMeshComponent>(R.Root->GetOwner());
    Cluster->SetupAttachment(R.Root);Cluster->SetRelativeLocation(Screen-Floor-X*1.65);
    Cluster->SetMaterial(0,R.Finish);Cluster->SetCastShadow(false);Cluster->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cluster->SetCanEverAffectNavigation(false);Cluster->SetVisibleInRayTracing(false);Cluster->RegisterComponent();
    R.Display=Cluster;Instruments(R,false);
    if(!ElectricDrive){
        for(int I=0;I<2;I++){
            const FVector P(Dash-19.,D.SeatY()+(I?8.8:-8.8),Top-5.);
            Controls.Rod(P+X*2.,P,8.6,Black,32);
            Controls.Ring(P-X*.2,X,8.4,.28,Metal,30);
            for(int J=0;J<23;J++){
                double T=UE_PI*(-.75+J*1.5/22.);
                FVector N=Y*FMath::Sin(T)+Z*FMath::Cos(T);
                Trim.Rod(P-X*.36+N*6.75,P-X*.36+N*7.72,.19,J>18?FColor(233,53,21,105):LED,5);
            }
            R.Needle[I]=Joint(R.Root,P-Floor-X*.71);
            FSurface Pointer;Pointer.Rod({0,0,-1.6},{0,0,6.5},.36,FColor(250,67,22,105),7,.13);
            Pointer.Put(R,R.Needle[I]);
            const FVector Knob(Dash-21.,I?11.:-11.,D.Belt-14.);
            Controls.Rod(Knob+X*4.,Knob,2.7,Metal,16);
            Controls.Rod(Knob,Knob-X*.8,2.,Black,16);
        }
    }
    Controls.Rod(Wheel,Wheel+X*27.-Z*12.,4.8,Rubber,18);
    R.Steering=Joint(R.Root,Wheel-Floor);
    Disk.Ring({},X,SteerRadius,1.78,Hide,44,9);
    Disk.Pad({}, {3.,7.,5.},Hide,.42);
    for(double S:{-1.,1.}){
        Disk.Rod(Y*S*4.,Y*S*SteerRadius+Z*2.6,2.45,Black);
        Disk.Block({-2.,S*10.,.3},{.9,2.7,2.3},Steel);
        Disk.Rod(Y*S*10.-X*2.9,Y*S*10.-X*3.35,1.24,Metal,10);
    }
    Disk.Rod(-Z*4.,-Z*SteerRadius,2.15,Steel);
    Disk.Put(R,R.Steering);
    for(int I=0;I<2;I++){
        FVector At=Floor+D.HipPoint()+FVector(55.,I?11.:-4.,-7.);
        R.Pedals[I]=Joint(R.Root,At-Floor);
        FSurface Pedal;Pedal.Rod({},-Z*10.-X*4.,.86,Steel);
        Pedal.Pad({-4.,0.,-10.},{1.25,I?3.6:5.25,4.5},Rubber,.34,10,6);
        for(int M=-2;M<=2;M++)Pedal.Block({-5.4,0,-10.+M*1.4},{.21,3.,.26},Metal);
        Pedal.Put(R,R.Pedals[I],{},false,false,true);
    }
    if(K==Taxi||K==Patrol){
        Trim.Block({D.Pillar-12.,0,69.},{2.,W-14.,17.},Black);
        Build.Pane.Quad({D.Pillar-11.,-70.,85.},{D.Pillar-11.,70.,85.},{D.Pillar-11.,70.,124.},{D.Pillar-11.,-70.,124.},Black);
        Trim.Pad({Dash-13.,21.,Top+5.},{4.,10.,5.1},Black,.36,14,6);
        Caption(Trim,{Dash-17.4,15.,Top+6.},K==Taxi?TEXT("3.00"):TEXT("UNIT"),LED,.68);
    }
    CabinShell.Put(R,R.Root,Floor);
    Controls.Put(R,R.Root,Floor,false,false,true);
    Trim.Put(R,R.Root,Floor,false,false,true);
    Seat.Put(R,R.Root,Floor);
}
static void BuildPerson(FRig& R,FOccupant& A,ABayMode* G,bool Guest){
    A.Base=Joint(R.Root,R.Data->HipPoint());
    A.Head=Joint(A.Base,{-5.,0.,60.});
    FColor Coat=Guest?FColor(86,43,32,80):R.Data->Service()?FColor(15,27,43,80):
        R.Serial%3?FColor(44,56,68,80):FColor(33,45,34,80);
    FColor Skin(157,93,64,150),Pants(19,26,36,80);
    FSurface Body,Head,Strap;
    Body.Pad({-3,0,23},{13.,20.5,25.},Coat,.65,16,9);
    Body.Pad({-5,0,43},{13.6,23.,11.2},Coat,.62,16,8);
    Body.Rod({-5,0,48},{-5,0,66},6.,Skin,12);
    Body.Ring({-5,0,51},Z,7.,1.72,Hide);
    for(int J=0;J<6;J++)Body.Pad({9.,0.,10.+J*6.},{.9,1.,1.},Steel,.64,6,4);
    A.Torso=Body.Put(R,A.Base);
    // Reuse the actual scan from the pedestrian rig, including vertex tint.
    if(!G->Joints.IsEmpty()){
        auto* Bone=G->Joints[5*((R.Serial+int(Guest))%(G->Joints.Num()/5))].Get();
        TArray<USceneComponent*> Nodes;Bone->GetChildrenComponents(false,Nodes);
        for(auto* Part:Nodes){
            auto* Mesh=Cast<UProceduralMeshComponent>(Part);if(!Mesh)continue;
            auto* Original=Mesh->GetProcMeshSection(0);if(!Original)continue;
            const int First=Head.Points.Num();
            for(const auto& V:Original->ProcVertexBuffer)
                Head.Add(FVector(V.Position.Y,-V.Position.X,V.Position.Z)*.88,FVector(V.Normal.Y,-V.Normal.X,V.Normal.Z),Finish(V.Color,150));
            for(uint32 Index:Original->ProcIndexBuffer)Head.Indices.Add(First+Index);
        }
    }
    Head.Put(R,A.Head);
    const double Side=Guest?1.:-1.;
    Strap.Rod({5.,Side*16.,48.},{10.,-Side*13.,2.},1.58,Rubber,6);
    Strap.Rod({10.,-Side*13.,2.},{11.,Side*14.,2.},1.24,Rubber,6);
    A.Belt=Strap.Put(R,A.Base);
    for(int I=0;I<2;I++){
        for(int N=0;N<2;N++){
            FSurface Arm,Leg;
            Arm.Pad({.5,0,0},{.62,N?5.7:6.9,N?5.7:7.3},Coat,.72,10,6);
            Leg.Pad({.5,0,0},{.61,N?7.1:9.,N?7.2:9.1},Pants,.66,12,6);
            A.Arm[I][N]=Arm.Put(R,A.Base);A.Leg[I][N]=Leg.Put(R,A.Base);
        }
        FSurface Hand,Shoe;
        Hand.Pad({0,0,0},{4.6,3.4,5.2},Skin,.67,12,6);
        for(int J=0;J<4;J++)Hand.Pad({3.4,0,J*1.96-3.},{2.9,2.9,.99},Skin,.73,8,4);
        Hand.Pad({1.,I?-3.:3.,1.8},{4.,1.42,1.74},Skin,.67,8,5);
        Shoe.Pad({4.,0,0},{12.1,5.8,5.},Rubber,.4,12,6);
        Shoe.Block({4.,0,-4.},{11.,5.6,1.},Steel);
        A.Hand[I]=Hand.Put(R,A.Base);A.Boot[I]=Shoe.Put(R,A.Base);
    }
}
static void Segment(USceneComponent* Node,FVector A,FVector B){
    Node->SetRelativeTransform(FTransform((B-A).Rotation(),A,FVector(FVector::Dist(A,B),1,1)));
}
static FVector Solve(FVector Start,FVector End,FVector Hint,double L1,double L2){
    const FVector Dir=(End-Start).GetSafeNormal();
    double L=FMath::Clamp((End-Start).Size(),1.,L1+L2);
    double D=FMath::Clamp((L*L+L1*L1-L2*L2)/(2.*L),0.,L1);
    FVector Pole=FVector::VectorPlaneProject(Hint,Dir).GetSafeNormal();
    return Start+Dir*D+Pole*FMath::Sqrt(FMath::Max(0.,L1*L1-D*D));
}
static void Pose(FRig& R,FOccupant& A,bool Guest,double Out=0.,double Stride=0.){
    if(!A.Base)return;
    const FSpec& D=*R.Data;
    const double Side=(Guest||R.LeaveSide==1)?1.:-1.;
    FVector Hip=D.HipPoint();
    if(Guest)Hip=D.PassengerAnchor-Z*D.Rest;
    const double Twist=FMath::SmoothStep(0.,.65,Out);
    const FVector Feet(Guest&&D.Type==Taxi?Hip.X:D.EntryX(),Side*(D.Width*.5+67.),88.-D.Rest);
    FVector Cross=FMath::Lerp(Hip,Feet,Out);
    Cross.Z-=FMath::Sin(Out*UE_PI)*10.;
    A.Base->SetRelativeLocationAndRotation(Cross,FRotator(0.,Side*Twist*79.,0.));
    // Hide only the geometry that intersects the driver's near clip plane.
    const bool ShowBody=Guest||!R.FirstPerson;
    if(A.Torso&&A.Torso->IsVisible()!=ShowBody)A.Torso->SetVisibility(ShowBody);
    if(A.Belt)A.Belt->SetVisibility(ShowBody&&Out<.05);
    A.Head->SetRelativeRotation(FRotator(-3.,Guest?-7.:R.Steer*.61,0.));
    const FTransform Pose=A.Base->GetRelativeTransform();
    for(int I=0;I<2;I++){
        const double S=I?1.:-1.;
        FVector Shoulder(-3.,S*20.,43.);
        FVector Target=Guest?FVector(29.,S*12.,10.):Pose.InverseTransformPosition(
            R.Steering->GetRelativeTransform().TransformPosition(FVector(0.,S*16.5,3.)));
        FVector Relax(12.-S*Stride*13.,S*24.,-10.);
        if(S==Side&&R.OpenDoor>=0&&R.OpenDoor<4&&Guest==R.ServiceStop&&Out>.02&&Out<.89){
            const auto* Door=R.Doors[R.OpenDoor];
            FVector Pull=Door->GetRelativeTransform().TransformPosition(R.DoorHandle[R.OpenDoor]-Door->GetRelativeLocation());
            Relax=Pose.InverseTransformPosition(Pull);
        }
        FVector HandPos=FMath::Lerp(Target,Relax,FMath::SmoothStep(0.,.31,Out));
        const FVector Elbow=Solve(Shoulder,HandPos,{-.45,S*.39,-1},30.,29.);
        Segment(A.Arm[I][0],Shoulder,Elbow);Segment(A.Arm[I][1],Elbow,HandPos);
        A.Hand[I]->SetRelativeLocation(HandPos);
        FVector Root(0.,S*10.,0.);
        FVector Foot=Guest?FVector(42.,S*12.,-16.):Pose.InverseTransformPosition(
            R.Pedals[I]->GetRelativeTransform().TransformPosition(FVector(-11.,0.,-8.)));
        Foot=FMath::Lerp(Foot,FVector(S*Stride*19.,S*11.,-82.+FMath::Max(0.,S*Stride)*8.),FMath::SmoothStep(.18,.94,Out));
        FVector Knee=Solve(Root,Foot,{1.,S*.11,.6},43.,41.);
        Segment(A.Leg[I][0],Root,Knee);Segment(A.Leg[I][1],Knee,Foot);
        A.Boot[I]->SetRelativeLocationAndRotation(Foot,FRotator(25.*(1.-Out),0.,0.));
    }
}
}
