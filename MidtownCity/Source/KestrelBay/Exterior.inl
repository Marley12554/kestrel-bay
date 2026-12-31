namespace Motor {
struct FBodyDesigner {
    FRig& R;
    const FSpec& D;
    const Kind K;
    double L,W,H,Top,Belt,FrontGlass,BackGlass,TopWidth,RearEnd;
    FVector Center,Pin[6];
    FColor Paint;
    FSurface Shell,Detail,Pane,Parts[6],MovingGlass[4],Apron[2],RearGlass;
    bool Lift;
    explicit FBodyDesigner(FRig& Unit):R(Unit),D(*Unit.Data),K(D.Type){
        L=D.Length/2;W=D.Width/2;H=D.Height;Belt=D.Belt;Paint=R.Paint;Center=Z*D.Rest;
        if(K==BoxTruck||K==Medic)W=103.;
        Top=K==Medic?216.:K==BoxTruck?227.:K==Engine?265.:K==Transit?302.:H;
        FrontGlass=D.Dash+(D.CabOver()?5.:13.);
        BackGlass=D.Back-5.;
        RearEnd=K==BoxTruck||K==Crew||K==Medic||K==Engine?D.Back-7.:-L;
        TopWidth=W*(D.CabOver()?.94:K==Cargo?.902:K==Town?.784:K==Luxe?.703:.76);
        for(int I=0;I<4;I++){
            Pin[I]={I<2?D.DoorX():D.Pillar,(I%2?1.:-1.)*(W-5.),Belt-22.};
            R.Doors[I]=Joint(R.Root,Pin[I]-Center);
        }
        Lift=K==Hybrid||K==Grand||K==Patrol||K==Cargo||K==Transit;
        Pin[4]={FrontGlass,0,Belt-5.};
        Pin[5]={K==Crew?-L+6.:Lift?D.RoofR:BackGlass,0,K==Crew?69.:Lift?Top-4.:Belt-2.};
        R.Hood=Joint(R.Root,Pin[4]-Center);
        R.Trunk=Joint(R.Root,Pin[5]-Center);
    }
    // Project short lamp strips onto the actual front and rear skins. Work in
    // ground coordinates before any of the door or hood pivots are applied.
    FVector LensPoints[2][10]{};
    void SampleLens(const FVector& A,const FVector& B,const FVector& C){
        const FVector M=(A+B+C)/3.;
        if(FMath::Abs(M.X)<L-74.||FMath::Abs(M.Y)<31.||M.Z<35.||M.Z>108.)return;
        const int Side=M.Y>0.;
        const double Sign=Side?1.:-1.,Dir=M.X>0.?1.:-1.;
        const FVector U=B-A,V=C-A;
        const double Area=U.Y*V.Z-U.Z*V.Y;
        if(FMath::Abs(Area)<.00001)return;
        const double Height=Dir>0?(K==Electric?65.:63.):(K==Electric?82.:76.);
        for(int I=0;I<5;I++){
            const double DY=Sign*(I==4?55.:59.+I*5.)-A.Y;
            const double DZ=Height+(I==4?-4.:I*1.1)-A.Z;
            const double J=(DY*V.Z-DZ*V.Y)/Area,T=(U.Y*DZ-U.Z*DY)/Area;
            if(J<0.||T<0.||J+T>1.)continue;
            const FVector Hit=A+J*U+T*V;
            auto& Best=LensPoints[Side][I+(Dir>0?0:5)];
            if(Hit.X*Dir>Best.X*Dir)Best=Hit;
        }
    }
    int Partition(FVector V)const{
        const double Ax=FMath::Min(FMath::Abs(V.X-D.Axle(0)),FMath::Abs(V.X-D.Axle(2)));
        const bool Well=FMath::Square(Ax)+FMath::Square(V.Z-D.Radius)<FMath::Square(D.Radius+4.);
        if(FMath::Abs(V.Y)>W*.607&&V.Z>27.&&V.Z<Top-12.&&!Well){
            const double Edge=K==Roadster?-66.:-24.;
            const int Side=V.Y>0?1:0;
            if(V.X>Edge&&V.X<D.DoorX()-FMath::Max(0.,V.Z-Belt)*.74)return Side;
            if(K==Electric&&V.X<=Edge&&V.X>-127.+.26*FMath::Max(0.,V.Z-Belt))return Side+2;
        }
        if(V.X>FrontGlass&&V.Z>Belt-17.-(V.X-FrontGlass)*.18&&FMath::Abs(V.Y)<W*.61)return 4;
        if(V.X<BackGlass-12.&&V.Z>Belt-6.&&FMath::Abs(V.Y)<W*.63)return 5;
        return 6;
    }
    void OriginalSedan(UMaterialInterface* GlassMat){
        // Preserve the imported Tesla's upholstery, roof and panel forms.
        // Partition the actual source indices, keeping seams and normal splits.
        TArray<USceneComponent*> Children;
        R.Root->GetChildrenComponents(false,Children);
        for(auto* Component:Children){
            auto* Mesh=Cast<UProceduralMeshComponent>(Component);if(!Mesh)continue;
            const FProcMeshSection* Src=Mesh->GetProcMeshSection(0);if(!Src)continue;
            bool Window=Mesh->GetMaterial(0)==GlassMat;
            TArray<int> M[7];
            for(auto& Remap:M)Remap.Init(-1,Src->ProcVertexBuffer.Num());
            const auto& V=Src->ProcVertexBuffer;
            const auto& T=Src->ProcIndexBuffer;
            for(int J=0;J<T.Num();J+=3){
                if(!Window)SampleLens(V[T[J]].Position+Z*55.,V[T[J+1]].Position+Z*55.,V[T[J+2]].Position+Z*55.);
                FVector Mid=(V[T[J]].Position+V[T[J+1]].Position+V[T[J+2]].Position)/3.+Z*55.;
                int Id=Partition(Mid);
                if(Window&&Id>=4)Id=6;
                auto& Out=Window?(Id<4?MovingGlass[Id]:Pane):(Id<6?Parts[Id]:Shell);
                for(int N=0;N<3;N++){
                    int SrcIndex=T[J+N];int& Dest=M[Id][SrcIndex];
                    if(Dest<0){
                        auto& A=V[SrcIndex];FColor C=A.Color;
                        if(C.A==10||C.A==19)C.A+=A.Position.Y>0?1:0;
                        else if(C.R<18&&C.G<19&&C.B<22)C.A=64;
                        Dest=Out.Points.Num();Out.Add(A.Position+Z*55.,A.Normal,C);
                    }
                    Out.Indices.Add(Dest);
                }
            }
            Mesh->DestroyComponent();
        }
    }
    void RoadsterSkin(UMaterialInterface* Scanned){
        TArray<uint8> Data;
        if(!FFileHelper::LoadFileToArray(Data,*(FPaths::ProjectContentDir()/TEXT("Bay/CoupeDetail.bin"))))return;
        FMemoryReader Ar(Data);int32 N,M;Ar<<N<<M;
        if(N<3||M<3||M%3||8+48LL*N+4LL*M!=Data.Num())return;
        struct Point{float C[12];FVector P()const{return FVector(C[0],C[1],C[2]);}};
        TArray<Point> V;V.SetNumUninitialized(N);Ar.Serialize(V.GetData(),48LL*N);
        struct Chunk{TArray<int> I,Map;TArray<FVector> P,N;TArray<FVector2D> UV;TArray<FProcMeshTangent> T;};
        TArray<Chunk> Ch;Ch.SetNum(7);
        for(auto& A:Ch)A.Map.Init(-1,N);
        for(int K0=0;K0<M;K0+=3){
            int32 Id[3];Ar.Serialize(Id,12);
            if(!V.IsValidIndex(Id[0])||!V.IsValidIndex(Id[1])||!V.IsValidIndex(Id[2]))return;
            FVector P=(V[Id[0]].P()+V[Id[1]].P()+V[Id[2]].P())/3.;
            double Q=FMath::Abs(P.Y);
            double Near=FMath::Min(FMath::Abs(P.X-135.),FMath::Abs(P.X+137.));
            if(Q>54.&&FMath::Square(Near)+FMath::Square(P.Z-34.)<FMath::Square(36.))continue;
            if(P.X>13.&&P.X<105.-.003*Q*Q&&Q<56.+.22*P.X&&P.Z+.415*P.X+.0012*Q*Q>117.)continue;
            if(Q<63.&&P.X>-58.&&P.X<62.&&P.Z>30.)continue;
            SampleLens(V[Id[0]].P(),V[Id[1]].P(),V[Id[2]].P());
            const int Part=Partition(P);
            auto& A=Ch[Part];
            for(int J:Id){
                if(A.Map[J]<0){
                    const float* F=V[J].C;
                    A.Map[J]=A.P.Num();
                    A.P.Add(V[J].P()-(Part<6?Pin[Part]:Center));
                    A.N.Add(FVector(F[3],F[4],F[5]).GetSafeNormal());
                    A.T.Emplace(FVector(F[6],F[7],F[8]).GetSafeNormal(),F[9]<0.);
                    A.UV.Add({F[10],F[11]});
                }
                A.I.Add(A.Map[J]);
            }
        }
        for(int J=0;J<7;J++){
            auto& A=Ch[J];if(!A.I.Num())continue;
            auto* Mesh=NewObject<UProceduralMeshComponent>(R.Root->GetOwner());
            Mesh->SetupAttachment(J<4?R.Doors[J]:J==4?R.Hood:J==5?R.Trunk:R.Root);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);Mesh->SetMaterial(0,Scanned);
            Mesh->CreateMeshSection(0,A.P,A.I,A.N,A.UV,{},A.T,false);
            Mesh->RegisterComponent();R.Panels.Add(Mesh);
        }
        for(int J=0;J<18;J++){
            auto Edge=[](double T){return FVector(105.-19.*T*T,T*77.,83.-3.*T*T);};
            auto Peak=[](double T){return FVector(14.+4.*T*T,T*59.,123.-7.*T*T);};
            double F=J/9.-1.,T=F+1./9.;
            Pane.Quad(Edge(F),Edge(T),Peak(T),Peak(F),Black);
            Shell.Rod(Peak(T),Peak(F),2.5,Black,8);
        }
    }
    void Mirror(USceneComponent* Parent,FVector P,FVector Across,FVector Up,int Index){
        auto* M=NewObject<UProceduralMeshComponent>(R.Root->GetOwner());
        M->SetupAttachment(Parent);M->SetRelativeLocation(P);M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetCastShadow(false);M->SetVisibleInRayTracing(false);M->SetMaterial(0,R.Finish);
        const double A=Index==0?.72:Index==1?0.:.30,B=Index==0?1.:Index==1?.28:.70;
        TArray<FVector> V={-Across+Up,Across+Up,Across-Up,-Across-Up};
        TArray<FVector> Norm;Norm.Init(-X,4);
        TArray<FColor> C;C.Init(Metal,4);
        TArray<FVector2D> UV={{B,.27},{A,.27},{A,.73},{B,.73}};
        M->CreateMeshSection(0,V,{0,2,1,0,3,2},Norm,UV,C,{},false);M->RegisterComponent();
        if(Index<2)R.SideFaces[Index]=M;else R.MirrorFace=M;
    }
    void Fittings(){
        const double FW=W-17.,HL=K==Electric?66.:63.;
        for(int J=0;J<2;J++){
            const double S=J?1.:-1.;
            FColor Lens(178,215,255,10+J),Tail(206,5,3,19+J),Indicator(248,81,2,113+J);
            const FVector* Samples=LensPoints[J];
            auto Strip=[&](int A,int B,FColor Tint,double Radius){
                if(!Samples[A].IsZero()&&!Samples[B].IsZero())
                    Shell.Rod(Samples[A],Samples[B],Radius,Tint,10);
            };
            for(int I=0;I<2;I++)if(K==Roadster){
                Strip(I,I+1,Lens,1.55);
                Strip(5+I,6+I,Tail,1.35);
            }
            Strip(2,3,Indicator,.94);
            Strip(7,8,Indicator,.91);
            if(!Samples[9].IsZero())Shell.Pad(Samples[9],{1.25,2.35,.95},FColor(180,201,229,118),.45,12,6);
            const FVector Q=Samples[6].IsZero()?FVector(-L+16.,S*64.,76.):Samples[6];
            if(K!=Electric){
                R.Head[J]=Beam(R.Root,{L+6.,S*FW,HL-D.Rest},true);
                R.Head[J]->SetCastShadows(false);R.Head[J]->SetCastVolumetricShadow(false);
                auto* TailLamp=NewObject<UPointLightComponent>(R.Root->GetOwner());
                TailLamp->SetupAttachment(R.Root);TailLamp->SetRelativeLocation(Q-Center-X*5.);
                TailLamp->SetCastShadows(false);TailLamp->SetLightColor(FLinearColor(1,.012f,.002f));
                TailLamp->SetIntensityUnits(ELightUnits::Candelas);TailLamp->SetAttenuationRadius(234.f);
                TailLamp->RegisterComponent();R.Tail[J]=TailLamp;
            }
            FVector M(D.DoorX()-21.,S*(W+10.),Belt+9.);
            if(K==Electric)M={74.,S*99.,96.};
            if(K==Roadster)M={39.,S*100.,93.};
            double Scale=D.Heavy()?1.48:1.;
            FSurface& Outer=Parts[J];
            Outer.Rod(M-Y*S*20.-Z*7.,M,2.45,Black);
            Outer.Pad(M,{6.*Scale,10.5*Scale,6.8*Scale},Paint,.49,20,8);
            Outer.Pad(M-X*5.*Scale,{2.1*Scale,10.6*Scale,6.6*Scale},Black,.38,20,8);
            Outer.Rod(M+Y*S*6.+X*4.,M+Y*S*9.+X*3.,1.,Indicator);
            Mirror(R.Doors[J],M-Pin[J]-X*7.15*Scale,Y*8.6*Scale,Z*5.*Scale,J);
            // Windshield sweep axis is perpendicular to the raked glass.
            FVector Base(FrontGlass-2.,W*(J?.63:-.14),Belt+3.);
            if(K==Electric)Base={120.,W*(J?.63:-.14),91.};
            if(K==Roadster)Base={98.,W*(J?.63:-.14),89.};
            R.Wipers[J]=Joint(R.Root,Base-Center);
            FSurface Blade;
            Blade.Rod({0,0,0},{0,-W*.32,1.5},.82,Steel,8);
            Blade.Rod({0,-W*.065,1.5},{0,-W*.67,1.5},1.04,Black,8);
            Blade.Put(R,R.Wipers[J]);
        }
        FVector Interior(D.RoofF-8.,0,Top-17.);
        if(K==Roadster)Interior={19.,0,111.};
        Detail.Rod(Interior,Interior+Z*11.+(K==Roadster?-X*5.:X*0.),1.1,Black);
        Detail.Pad(Interior,{2.,13.,4.3},Black,.28);
        Mirror(R.Root,Interior-X*2.1-Center,Y*11.77,Z*3.34,2);
        if(K!=Roadster)Detail.Pad(Interior-X*9.+Z*10.,{4.,9.,.8},FColor(235,207,166,127),.4);
        R.Dome=NewObject<UPointLightComponent>(R.Root->GetOwner());
        R.Dome->SetupAttachment(R.Root);R.Dome->SetRelativeLocation(Interior-X*9.-Center);
        R.Dome->SetCastShadows(false);R.Dome->SetAttenuationRadius(154.f);
        R.Dome->SetLightColor(FLinearColor(1.f,.76f,.49f));R.Dome->SetIntensityUnits(ELightUnits::Candelas);
        R.Dome->SetIntensity(0);R.Dome->RegisterComponent();
    }
    void FinishBuild(){
        Shell.Put(R,R.Root,Center,false,true);Detail.Put(R,R.Root,Center,false,false,true);
        Pane.Put(R,R.Root,Center,true);RearGlass.Put(R,R.Trunk,Pin[5],true);
        for(int I=0;I<6;I++){
            auto* Node=I<4?R.Doors[I]:I==4?R.Hood:R.Trunk;
            Parts[I].Put(R,Node,Pin[I],false,true);
            if(I<4)MovingGlass[I].Put(R,Node,Pin[I],true);
        }
        for(int I=0;I<2;I++)R.Bumper[I]=Apron[I].Put(R,R.Root,Center,false,true);
    }
};
}
