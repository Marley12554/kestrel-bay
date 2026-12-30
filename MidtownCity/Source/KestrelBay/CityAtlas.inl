// Runtime data for the five boroughs. The street graph and small map stay in
// memory. Building meshes, vehicles and actors are local to the active view.
namespace NY {
constexpr double Tile=22000.;
static FIntPoint Cell(FVector P){return {int32(FMath::FloorToInt(P.X/Tile)),int32(FMath::FloorToInt(P.Y/Tile))};}
static FVector Centre(FIntPoint I){return FVector((I.X+.5)*Tile,(I.Y+.5)*Tile,0.);}
static FVector Right(FVector D){return FVector(-D.Y,D.X,0.);}
static bool Core(FVector V){
    return FMath::Abs(.488*V.X+.873*V.Y-20810)<104900&&FMath::Abs(.873*V.X-.488*V.Y-57389)<119900;
}
static const FVector Z(0,0,1);
struct FRoad { int32 A,B,Name; float Radius; uint8 Both,Kind; };
struct FNode { FVector P; TArray<int32> Adj; bool Reach=false; };
struct FBlock {int32 Offset=0,Bytes=0;TArray<int32> Roads;};
struct FChunk {TArray<USceneComponent*> Parts;};
struct FCar {USceneComponent* Root=nullptr; int32 Link=0; double Along=0,Speed=0,Lane=0;
    UPrimitiveComponent* Distant=nullptr;
    UStaticMeshComponent* Detailed=nullptr;
    bool Close=false;
};
struct FGeo:FBatch{
    void Face(FVector A,FVector B,FVector C,FVector D,FColor Color){
        const FVector N=((B-A)^(C-A)).GetSafeNormal();
        const int32 I=Points.Num();
        Add(A,N,Color);Add(B,N,Color);Add(C,N,Color);Add(D,N,Color);
        Indices.Append({I,I+2,I+1,I,I+3,I+2});
    }
    void Box(FVector O,FVector U,FVector V,FVector W,FColor Col){
        Face(O+U-V-W,O+U+V-W,O+U+V+W,O+U-V+W,Col);
        Face(O-U+V-W,O-U-V-W,O-U-V+W,O-U+V+W,Col);
        Face(O+U+V-W,O-U+V-W,O-U+V+W,O+U+V+W,Col);
        Face(O-U-V-W,O+U-V-W,O+U-V+W,O-U-V+W,Col);
        Face(O-U-V+W,O+U-V+W,O+U+V+W,O-U+V+W,Col);
        Face(O-U+V-W,O+U+V-W,O+U-V-W,O-U-V-W,Col);
    }
    void Strip(FVector A,FVector B,double Radius,double Height,FColor Col){
        const FVector D=(B-A).GetSafeNormal2D(),Y=Right(D)*Radius;
        A.Z=B.Z=Height;
        Face(A-Y,B-Y,B+Y,A+Y,Col);
    }
    void Copy(const FBatch& Other,FVector At,FVector Front,double Scale,FColor Tint=FColor::White){
        const int32 Base=Points.Num();
        auto Rotate=[&](FVector P){return Front*P.X+Right(Front)*P.Y+Z*P.Z;};
        for(int32 I=0;I<Other.Points.Num();I++){
            FColor C=Other.Colors[I];
            if(C.A==32){C.R=C.R*Tint.R/255;C.G=C.G*Tint.G/255;C.B=C.B*Tint.B/255;}
            Add(At+Rotate(Other.Points[I])*Scale,Rotate(Other.Normals[I]),C);
        }
        for(int32 I:Other.Indices)Indices.Add(Base+I);
    }
};
}
struct FCityAtlas {
    ABayMode* G=nullptr;
    USceneComponent* Root=nullptr;
    TMap<FIntPoint,NY::FBlock> Index;
    TArray<NY::FNode> Nodes;
    TArray<NY::FRoad> Roads;
    TArray<FString> Names;
    TArray<uint8> Blocks;
    TBitArray<> Land;
    TMap<FIntPoint,NY::FChunk> Chunks;
    TArray<NY::FCar> Fleet;
    NY::FGeo Scan;
    TArray<UPrimitiveComponent*> CoreMeshes;
    TArray<int32> Nearby;
    FRandomStream Rng{5301};
    int32 Goal=-1,OriginalPeople=0,LocalLink=0;
    TArray<int32> Path;
    TArray<double> Remaining;
    FVector Focus=FVector::ZeroVector,Pin=FVector::ZeroVector,LastRoute=FVector::ZeroVector;
    double Span=170000.,NextSearch=0,NextStream=0,TrafficDelay=0;
    bool Drag=false,MapWasOpen=false;
    FVector2D MouseDown=FVector2D::ZeroVector,Cursor=FVector2D::ZeroVector;
    FVector DragFocus=FVector::ZeroVector;
    int32 Trips=0,ReactionCount=0;
    int32 Begin(int32 L)const{return L>0?Roads[L-1].A:Roads[-L-1].B;}
    int32 End(int32 L)const{return L>0?Roads[L-1].B:Roads[-L-1].A;}
    FVector A(int32 L)const{return Nodes[Begin(L)].P;}
    FVector B(int32 L)const{return Nodes[End(L)].P;}
    const NY::FRoad& Road(int32 L)const{return Roads[FMath::Abs(L)-1];}
    bool Load(ABayMode* Owner,USceneComponent* Parent){
        G=Owner; Root=Parent; OriginalPeople=G->People.Num();
        TArray<uint8> Data;
        auto Read=[](TArray<uint8>& Out,const TCHAR* Name){return FFileHelper::LoadFileToArray(Out,*(FPaths::ProjectContentDir()/TEXT("Bay")/Name));};
        if(!Read(Data,TEXT("Network.bin"))||!Read(Blocks,TEXT("Blocks.bin")))return false;
        FMemoryReader In(Data),Bin(Blocks);
        int32 Islands,Words,Num,Count,Cells,Buildings;
        In<<Islands<<Words<<Num<<Count;Bin<<Cells<<Buildings;
        if(Num<1||Num>2000000||Count<1||Count>2000000||Cells<0||Cells>60000||Islands>5000||Words>200000)return false;
        for(int32 I=0;I<Cells;I++){
            FIntPoint K;Bin<<K.X<<K.Y;auto& Block=Index.FindOrAdd(K);Bin<<Block.Offset<<Block.Bytes;
            if(Block.Offset<0||Block.Bytes<0||int64(Block.Offset)+Block.Bytes>Blocks.Num())return false;
        }
        auto XY=[&](){float X=0,Y=0;In<<X<<Y;return FVector(X,Y,0);};
        NY::FGeo Ground;
        for(int32 K=0;K<Islands;K++){
            int32 N,M;In<<N<<M;
            if(N<3||N>1000000||M<3||M>3*N)return false;
            int32 First=Ground.Points.Num();
            for(int32 I=0;I<N;I++)Ground.Add(XY()-NY::Z*4,NY::Z,FColor(54,57,54,255));
            for(int32 I=0;I<M;I++){int32 Id;In<<Id;Ground.Indices.Add(First+Id);}
        }
        // The GIS triangulator uses counterclockwise winding. Unreal physics
        // expects the top of a road to be the front face of its triangles.
        for(int32 I=0;I<Ground.Indices.Num();I+=3){
            const FVector A0=Ground.Points[Ground.Indices[I]];
            if(((Ground.Points[Ground.Indices[I+1]]-A0)^(Ground.Points[Ground.Indices[I+2]]-A0)).Z>0)
                Swap(Ground.Indices[I+1],Ground.Indices[I+2]);
        }
        Ground.Install(Root,G->Surface,true,true);
        Ground.Strip({-3900000.,800000.,0.},{2600000.,800000.,0.},2400000.,-130.,FColor(7,25,42,12));
        Ground.Install(Root,G->Surface,false,true);
        for(int32 I=0;I<Words;I++){
            int32 N;In<<N;if(N<0||N>1023)return false;
            char Buf[1024];In.Serialize(Buf,N);Buf[N]=0;
            Names.Add(UTF8_TO_TCHAR(Buf));
        }
        Nodes.SetNum(Num);
        for(auto& N:Nodes)N.P=XY();
        Roads.SetNum(Count);
        for(int32 I=0;I<Count;I++){
            auto& R=Roads[I];In<<R.A<<R.B<<R.Name<<R.Radius<<R.Both<<R.Kind;
            if(!Nodes.IsValidIndex(R.A)||!Nodes.IsValidIndex(R.B)||!Names.IsValidIndex(R.Name))return false;
            Nodes[R.A].Adj.Add(I+1);Nodes[R.B].Adj.Add(-I-1);
            Index.FindOrAdd(NY::Cell((Nodes[R.A].P+Nodes[R.B].P)*.5)).Roads.Add(I+1);
        }
        // Only snap destinations to the component that can be reached and
        // left from Fifth Avenue, respecting the surveyed one-way directions.
        int32 Origin=0;double Best=DBL_MAX;
        for(int32 I=0;I<Num;I++){double D=FVector::DistSquared2D(Nodes[I].P,FifthSpawn);if(D<Best){Best=D;Origin=I;}}
        TBitArray<> Forward(false,Num);
        int32 Reach=0;
        for(int32 Dir:{1,-1}){
            TBitArray<> Seen(false,Num);TArray<int32> Stack={Origin};Seen[Origin]=true;
            while(Stack.Num()){
                int32 K=Stack.Pop(EAllowShrinking::No);
                if(Dir==1)Forward[K]=true;
                else if(Forward[K]){Nodes[K].Reach=true;Reach++;}
                for(int32 L:Nodes[K].Adj)if((L*Dir>0||Road(L).Both)&&!Seen[End(L)]){Seen[End(L)]=true;Stack.Add(End(L));}
            }
        }
        constexpr int32 W=2560,H=3840;
        if(In.TotalSize()-In.Tell()!=W*H||Bin.IsError()||Reach<1000)return false;
        G->Chart=UTexture2D::CreateTransient(W,H,PF_B8G8R8A8);
        G->Chart->SRGB=true;G->Chart->NeverStream=true;G->Chart->Filter=TF_Bilinear;
        G->Chart->AddressX=G->Chart->AddressY=TA_Clamp;
        auto& Mip=G->Chart->GetPlatformData()->Mips[0];
        FColor* Dest=static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
        const FColor Palette[]={FColor(11,30,47),FColor(54,78,86),FColor(48,76,81),FColor(51,72,90),FColor(47,70,85),FColor(47,77,79),FColor(87,113,127),FColor(160,181,178)};
        Land.Init(false,W*H);
        for(int32 I=0;I<W*H;I++){
            const uint8 Value=Data[In.Tell()+I]&7;
            Dest[I]=Palette[Value];Land[I]=Value!=0;
        }
        Mip.BulkData.Unlock();G->Chart->UpdateResource();
        UE_LOG(LogTemp,Display,TEXT("NYC loaded %d buildings / %d tiles, %d links / %d routable nodes"),Buildings,Cells,Count,Reach);
        return LoadScan();
    }
    bool LoadScan(){
        TArray<uint8> Bytes;
        if(!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Bay/Coupe.bin"))))return false;
        FMemoryReader In(Bytes);
        int32 N,M;In<<N<<M;if(N<=0||M<3||8+27LL*N+4LL*M!=Bytes.Num())return false;
        for(int32 I=0;I<N;I++){
            float X,Y,H,U,V,W;In<<X<<Y<<H<<U<<V<<W;
            Scan.Add({X,Y,H},{U,V,W},FColor(0,0,0,32));
        }
        for(int32 I=0;I<N;I++){
            auto& C=Scan.Colors[I];In<<C.R<<C.G<<C.B;
            const FVector V=Scan.Points[I];
            if(C.R>C.G*2&&V.X< -150)C=FColor(218,6,2,0);
            if(V.X>160&&FMath::Abs(V.Y)>51&&C.R>88&&V.Z>42&&V.Z<81)C=FColor(134,170,215,0);
        }
        Scan.Indices.SetNum(M);In.Serialize(Scan.Indices.GetData(),M*4LL);
        return !In.IsError();
    }
    void Buildings(FIntPoint Key,const NY::FBlock& Cell,NY::FGeo& Geo){
        if(!Cell.Bytes)return;
        FMemoryReader In(Blocks);In.Seek(Cell.Offset);
        const FVector O=NY::Centre(Key);
        const FColor Paint[]={FColor(84,49,35,128),FColor(142,115,91,128),FColor(61,89,106,128),
            FColor(92,63,52,128),FColor(135,126,108,128),FColor(83,62,39,128),FColor(64,85,95,128),FColor(101,90,88,128)};
        while(In.Tell()<Cell.Offset+Cell.Bytes&&!In.IsError()){
            uint16 N=0,M=0,H=0;uint8 Hue=0;In<<N<<M<<H<<Hue;
            if(N<3||M>3*N||M%3||In.Tell()+4LL*N+2LL*M>Cell.Offset+Cell.Bytes)break;
            const int32 Start=Geo.Points.Num();
            double Area=0.;
            for(int32 I=0;I<N;I++){
                int16 X,Y;In<<X<<Y;
                Geo.Add(O+FVector(X*10.,Y*10.,H*10.),NY::Z,FColor(64,65,65,255));
            }
            for(int32 I=0;I<M;I+=3){
                uint16 A0,B0,C0;In<<A0<<B0<<C0;
                Geo.Indices.Append({Start+A0,Start+C0,Start+B0});
            }
            for(int32 I=0;I<N;I++)Area+=((Geo.Points[Start+I]-O)^(Geo.Points[Start+(I+1)%N]-O)).Z;
            for(int32 I=0;I<N;I++){
                FVector A0=Geo.Points[Start+I],B0=Geo.Points[Start+(I+1)%N];
                if(A0.Equals(B0,1.))continue;
                if(Area<0)Swap(A0,B0);
                FVector Drop=NY::Z*(A0.Z+6.);
                Geo.Face(A0-Drop,B0-Drop,B0,A0,Paint[Hue%8]);
            }
        }
    }
    int32 BillboardCount=0;
    void Board(NY::FChunk& Tile,FVector Foot,FVector Normal,bool Warm){
        // A real scanned coupe mounted in relief on an illuminated sign.
        NY::FGeo Frame;
        const FVector Along=NY::Right(Normal),Up=NY::Z,O=Foot+Up*782;
        const FColor Neon=Warm?FColor(255,77,16,0):FColor(14,183,248,0);
        const FColor Trim(30,43,53,233);
        Frame.Box(Foot+Up*300,Normal*16,Along*16,Up*304,Trim);
        Frame.Box(Foot+Up*39,Normal*34,Along*34,Up*42,Trim);
        Frame.Box(O,Normal*19,Along*536,Up*207,Trim);
        Frame.Box(O+Normal*21,Normal*3,Along*519,Up*191,Warm?FColor(18,5,14,0):FColor(2,9,21,0));
        Frame.Box(O+Normal*25+Up*168,Normal*2,Along*492,Up*5,Neon);
        Frame.Box(O+Normal*25-Up*116,Normal*3,Along*492,Up*5,Neon);
        Frame.Box(O+Normal*25-Up*146,Normal*2,Along*492,Up*2,Neon);
        for(int32 J=0;J<3;J++){
            FVector P=O+Normal*26+Along*(372+42*J);
            Frame.Face(P-Along*30-Up*66,P+Along*9-Up*66,P+Along*75+Up*116,P+Along*36+Up*116,Neon);
        }
        // Five-column dot lettering, one continuous housing and a projecting 3D exhibit.
        auto Word=[&](const TCHAR* Label,FVector Origin,double S,FColor Ink){
            for(;*Label;++Label){
                int32 Bits=0;
                switch(*Label){
                    case 'N':Bits=0b1000111001101011001110001;break;
                    case 'Y':Bits=0b1000101010001000010000100;break;
                    case 'C':Bits=0b0111110000100001000001111;break;
                    case '5':Bits=0b1111110000111100000111110;break;
                    case 'A':Bits=0b0111010001111111000110001;break;
                    case 'V':Bits=0b1000110001010100101000100;break;
                }
                for(int32 Y=0;Y<5;Y++)for(int32 X=0;X<5;X++)if(Bits&(1<<(24-Y*5-X))){
                    FVector P=Origin-Along*(X*S)-Up*(Y*S);
                    Frame.Face(P+Along*S*.46-Up*S*.46,P-Along*S*.46-Up*S*.46,P-Along*S*.46+Up*S*.46,P+Along*S*.46+Up*S*.46,Ink);
                }
                Origin-=Along*(S*6.);
            }
        };
        Word(Warm?TEXT("5AV"):TEXT("NYC"),O+Normal*28-Along*114+Up*94,20.,FColor(216,229,247,0));
        Frame.Copy(Scan,O+Normal*111+Along*145-Up*92,-Along,1.04,Warm?FColor(255,125,85):FColor(90,195,255));
        auto* Mesh=Frame.Install(Root,G->Facade,false);
        Tile.Parts.Add(Mesh);
        auto* Pole=NewObject<UBoxComponent>(Root->GetOwner());
        Pole->SetMobility(EComponentMobility::Static);
        Pole->InitBoxExtent(FVector(32,32,300));Pole->SetWorldLocation(Foot+Up*300);
        Pole->SetCollisionProfileName(TEXT("BlockAll"));
        Pole->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Pole->RegisterComponent();Tile.Parts.Add(Pole);BillboardCount++;
    }
    void SpawnTile(FIntPoint Key){
        const auto* Block=Index.Find(Key);if(!Block)return;
        auto& Tile=Chunks.Add(Key);
        NY::FGeo BuildingsMesh,Asphalt,Trim,Posts,Support;
        // The survey, coastline and streamed roads can meet several cm apart.
        // Back them with short, overlapping strips from the land mask. Keep
        // open water uncovered, with dedicated support under bridge decks.
        const FVector TileCorner=NY::Centre(Key)-FVector(11000,11000,0);
        constexpr double Step=22000./14.;
        for(int32 X=0;X<14;X++){
            int32 Start=-1;
            for(int32 Y=0;Y<=14;Y++){
                const FVector Sample=TileCorner+FVector((X+.5)*Step,(Y+.5)*Step,0);
                const int32 U=FMath::FloorToInt((Sample.Y+1126400.)/1600.);
                const int32 V=FMath::FloorToInt((2457600.-Sample.X)/1600.);
                const bool Solid=Y<14&&U>=0&&U<2560&&V>=0&&V<3840&&Land[V*2560+U];
                if(Solid&&Start<0)Start=Y;
                if(!Solid&&Start>=0){
                    Support.Strip(TileCorner+FVector((X+.5)*Step,Start*Step-15.,0),TileCorner+FVector((X+.5)*Step,Y*Step+15.,0),Step*.5+15.,-7.,FColor(20,23,27));
                    Start=-1;
                }
            }
        }
        Buildings(Key,*Block,BuildingsMesh);
        int32 Choice=0;double Rank=0;
        for(int32 Link:Block->Roads){
            const auto& R=Road(Link);
            const FVector U=A(Link),V=B(Link),Mid=(U+V)*.5,Dir=(V-U).GetSafeNormal2D(),Side=NY::Right(Dir);
            const double Len=(V-U).Size(),W=R.Radius;
            const bool Survey=NY::Core(Mid),Local=R.Kind==1||R.Kind==10;
            Support.Strip(U-Dir*465,V+Dir*465,W+215.,-6.,FColor(24,27,31));
            if(!Survey){
                const double Pad=FMath::Min(W*.80,500.);
                Asphalt.Strip(U-Dir*Pad,V+Dir*Pad,W,0.,FColor(22,26,31));
                if(R.Both&&Len>1700)Trim.Strip(U+Dir*510,V-Dir*510,6,2.3,FColor(170,115,28));
                for(double S:{-1.,1.}){
                    const FVector Edge=Side*S*W;
                    if(Local&&Len>2100){
                        Asphalt.Strip(U+Dir*860+Edge+Side*S*109,V-Dir*860+Edge+Side*S*109,110.,8.,FColor(97,103,108));
                        Trim.Strip(U+Dir*845+Edge,V-Dir*845+Edge,9.,9.,FColor(154,162,161));
                    }
                    if(W>510&&Len>1800)for(double D=700;D<Len-950;D+=570){
                        const FVector P=U+Dir*D+Edge*.52;Trim.Strip(P,P+Dir*238,6.,2.7,FColor(154,162,161));
                    }
                }
                if(Local&&Len>2900){
                    const FVector Base=Mid+Side*(W+48.)*(Link%2?1.:-1.);
                    Posts.Box(Base+NY::Z*285,Dir*8,Side*8,NY::Z*285,FColor(36,43,54,234));
                    Trim.Box(Base+NY::Z*569,Dir*17,Side*38,NY::Z*7,G->Night?FColor(255,195,96,0):FColor(167,178,182));
                }
            }
            const double Score=W+Len*.012;
            if(Local&&Len>3400&&W>=420&&Score>Rank){Rank=Score;Choice=Link;}
        }
        if(Choice&&(Key.X*13+Key.Y*7)%3==0){
            const FVector Dir=(B(Choice)-A(Choice)).GetSafeNormal2D();
            FVector P=FMath::Lerp(A(Choice),B(Choice),.31)+NY::Right(Dir)*(Road(Choice).Radius+112.);
            if(!NY::Core(P)||P.Size2D()>39000.)Board(Tile,P,-Dir,(Choice%2)==0);
        }
        if(Key==FIntPoint(0,0))Board(Tile,{8490,9135,10},FVector(-.705,-.709,0),false);
        if(Key==FIntPoint(-1,0))Board(Tile,{-3120,7000,10},FVector(0,1,0),true);
        auto Put=[&](NY::FGeo& Geo,bool Ground,bool Solid){
            if(auto* Mesh=Geo.Install(Root,Ground?G->Surface.Get():G->Facade.Get(),Solid,Ground)){
                Tile.Parts.Add(Mesh);
                if(Solid&&!Ground)Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
            }
        };
        Put(Support,true,true);
        Put(BuildingsMesh,false,true);Put(Asphalt,true,true);Put(Trim,false,false);Put(Posts,false,true);
    }
    void Stream(FVector P,FVector Facing,float Dt,bool Force=false){
        NextStream-=Dt;
        if(!Force&&NextStream>0)return;
        NextStream=.14;
        // Hysteresis and a collision safety ring keep a sudden reverse safe.
        Facing=Facing.GetSafeNormal2D();
        auto InView=[&](FVector D,double Add){
            const double Ahead=D|Facing;
            const double Radius=Add+(Ahead> -7000?61000.:31000.);
            return D.SizeSquared2D()<Radius*Radius;
        };
        for(auto It=Chunks.CreateIterator();It;++It){
            if(!InView(NY::Centre(It.Key())-P,8400.)){
                for(auto* Part:It.Value().Parts)Part->DestroyComponent();
                It.RemoveCurrent();
            }
        }
        for(auto* Mesh:CoreMeshes){
            const FVector D=Mesh->Bounds.Origin-P;
            const bool Show=InView(D,Mesh->Bounds.SphereRadius+18800.);
            if(Show!=Mesh->IsVisible())Mesh->SetVisibility(Show);
        }
        const FIntPoint Key=NY::Cell(P);
        TArray<FIntPoint> Need;
        Nearby.Reset();
        for(int32 X=-4;X<=4;X++)for(int32 Y=-4;Y<=4;Y++){
            const FIntPoint K=Key+FIntPoint(X,Y);auto* Tile=Index.Find(K);if(!Tile)continue;
            const FVector Delta=NY::Centre(K)-P;
            if(!InView(Delta,0))continue;
            if(!Chunks.Contains(K))Need.Add(K);
            if(Delta.Size2D()<38200.)for(int32 L:Tile->Roads){
                FVector Mid=(A(L)+B(L))*.5;
                if(FVector::DistSquared2D(P,Mid)<21500.*21500.&&Road(L).Kind==1&&Nodes[Begin(L)].Reach)Nearby.Add(L);
            }
        }
        Need.Sort([&](auto I,auto J){return FVector::DistSquared2D(P,NY::Centre(I))<FVector::DistSquared2D(P,NY::Centre(J));});
        for(int32 I=0;I<Need.Num();I++){
            if(!Force&&I>=3&&FVector::Dist2D(P,NY::Centre(Need[I]))>31300.)break;
            SpawnTile(Need[I]);
        }
        double Nearest=DBL_MAX; LocalLink=0;
        for(int32 L:Nearby){
            const double D=FMath::PointDistToSegmentSquared(P,A(L),B(L));
            if(D<Nearest){Nearest=D;LocalLink=L;}
        }
        for(int32 I=0;I<G->People.Num();I++){
            auto& Ped=G->People[I];
            if(Ped.Reaction>0)continue;
            const bool Home=FVector::Dist2D(P,Ped.HomeA)<19500.;
            if(Home&&Ped.Roaming){
                Ped.From=Ped.HomeA;Ped.To=Ped.HomeB;Ped.Crossing=Ped.HomeGroup;Ped.Position=Ped.From;
                Ped.SideStep=FVector::ZeroVector;Ped.Moving=Ped.Crossing==2;Ped.Roaming=false;
            }else if(!Home&&I<55&&Nearby.Num()&&FVector::Dist2D(P,Ped.Position)>16800.){
                for(int32 J=0;J<12;J++){
                    const int32 L=Nearby[Rng.RandRange(0,Nearby.Num()-1)];
                    FVector D=B(L)-A(L);
                    if(D.Size2D()<2750||FVector::Dist2D(P,(A(L)+B(L))*.5)>13100.)continue;
                    if(NY::Core(A(L))&&A(L).Size2D()<17300.)continue;
                    D.Normalize();
                    FVector C=NY::Right(D)*(I%2?1.:-1.)*(Road(L).Radius+Rng.FRandRange(76.f,169.f));
                    Ped.From=A(L)+D*820+C;Ped.To=B(L)-D*820+C;
                    if(I%4>=2)Swap(Ped.From,Ped.To);
                    Ped.Position=FMath::Lerp(Ped.From,Ped.To,Rng.FRandRange(.05f,.95f));
                    Ped.Crossing=2;Ped.Moving=true;Ped.SideStep=FVector::ZeroVector;Ped.Roaming=true;
                    break;
                }
            }
        }
    }
    // One indexed mesh shared by all the near cars. A position can have
    // multiple normals/UVs where the scanner atlas has a seam.
    UStaticMesh* BuildTrafficMesh(UMaterialInterface* Material){
        TArray<uint8> Bytes;
        if(!Material||!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Bay/CoupeDetail.bin"))))return nullptr;
        FMemoryReader In(Bytes);
        int32 N=0,M=0;In<<N<<M;
        if(N<3||M<3||M%3||8+48LL*N+4LL*M!=Bytes.Num())return nullptr;
        FMeshDescription Source;
        FStaticMeshAttributes Attr(Source);
        Attr.Register();
        Source.ReserveNewVertices(N);
        Source.ReserveNewVertexInstances(N);
        Source.ReserveNewTriangles(M/3);
        Source.ReserveNewEdges(M/2);
        const FPolygonGroupID Group=Source.CreatePolygonGroup();
        Attr.GetPolygonGroupMaterialSlotNames()[Group]=TEXT("Coupe");
        auto Pos=Source.GetVertexPositions();
        auto UV=Attr.GetVertexInstanceUVs();UV.SetNumChannels(1);
        auto Normal=Attr.GetVertexInstanceNormals();
        auto Tangent=Attr.GetVertexInstanceTangents();
        auto Sign=Attr.GetVertexInstanceBinormalSigns();
        for(int32 I=0;I<N;I++){
            float V[12];In.Serialize(V,sizeof(V));
            const FVertexID ID=Source.CreateVertex();
            Pos[ID]=FVector3f(V[0],V[1],V[2]);
            const FVertexInstanceID Corner=Source.CreateVertexInstance(ID);
            FVector3f Axis(V[3],V[4],V[5]),T(V[6],V[7],V[8]);
            if(!Axis.Normalize())Axis=FVector3f(0,0,1);
            if(!T.Normalize())T=FMath::Abs(Axis.Z)>.98f?FVector3f(1,0,0):(Axis^FVector3f(0,0,1)).GetSafeNormal();
            Normal[Corner]=Axis;Tangent[Corner]=T;Sign[Corner]=V[9];
            UV.Set(Corner,0,FVector2f(V[10],V[11]));
        }
        for(int32 I=0;I<M;I+=3){
            int32 IA,IB,IC;In<<IA<<IB<<IC;
            if(uint32(IA)>=uint32(N)||uint32(IB)>=uint32(N)||uint32(IC)>=uint32(N))return nullptr;
            FVertexInstanceID Tri[]={FVertexInstanceID(IA),FVertexInstanceID(IB),FVertexInstanceID(IC)};
            Source.CreateTriangle(Group,MakeArrayView(Tri));
        }
        auto* Mesh=NewObject<UStaticMesh>(G,NAME_None,RF_Transient);
        Mesh->GetStaticMaterials().Add(FStaticMaterial(Material,TEXT("Coupe")));
        UStaticMesh::FBuildMeshDescriptionsParams Params;
        Mesh->bAllowCPUAccess=true;Params.bAllowCpuAccess=true;Params.bFastBuild=true;Params.bBuildSimpleCollision=false;
        Params.bMarkPackageDirty=false;Params.bCommitMeshDescription=false;
        if(!Mesh->BuildFromMeshDescriptions({&Source},Params))return nullptr;
        UE_LOG(LogTemp,Display,TEXT("NYC traffic detail ready: %d triangles, %d UV vertices, %s"),M/3,N,*Material->GetName());
        return Mesh;
    }
    #include "CrashPhysics.inl"
    #include "StreetEffects.inl"
    void CreateFleet(){
        PrepareTaxi();
        static const FColor Tints[]={FColor(236,236,226),FColor(155,25,18),FColor(30,93,164),FColor(64,68,76),FColor(255,174,28),FColor(41,125,114)};
        auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_ScanCoupe.M_ScanCoupe"));
        auto* Model=BuildTrafficMesh(Material);
        if(Model)for(const auto& Colour:Tints){
            auto* Instance=UMaterialInstanceDynamic::Create(Material,G);
            Instance->SetVectorParameterValue(TEXT("Paint"),FLinearColor::FromSRGBColor(Colour));
            G->CoupePaint.Add(Instance);
        }
        for(int32 I=0;I<20;I++){
            NY::FGeo Paint;Paint.Copy(Scan,FVector::ZeroVector,FVector(1,0,0),1.,Tints[I%6]);
            const FVector Offset(0,0,-54);
            auto* Vehicle=G->GetWorld()->SpawnActor<AActor>();
            auto* Chassis=NewObject<UBoxComponent>(Vehicle);Vehicle->SetRootComponent(Chassis);
            Chassis->SetMobility(EComponentMobility::Movable);
            Chassis->InitBoxExtent({208,91,53});
            Chassis->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Chassis->SetCollisionObjectType(ECC_Vehicle);
            Chassis->SetCollisionResponseToAllChannels(ECR_Ignore);
            Chassis->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
            Chassis->SetCollisionResponseToChannel(ECC_Vehicle,ECR_Block);
            Chassis->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            Chassis->SetGenerateOverlapEvents(false);
            Chassis->RegisterComponent();RegisterHull(Chassis,1490.);
            auto* Body=Paint.Install(Chassis,G->Facade,false);
            Body->SetRelativeLocation(Offset);
            // The light clusters stay visible across both detail levels.
            for(double S:{-1.,1.}){
                Paint.Box({193,64*S,64},{7,0,0},{0,13,0},{0,0,4},FColor(150,202,250,0));
                Paint.Box({-208,64*S,69},{6,0,0},{0,18,0},{0,0,4},FColor(238,12,3,0));
            }
            auto* Lamps=Paint.Install(Chassis,G->Facade,false);
            Lamps->SetRelativeLocation(Offset);
            NY::FCar& Entry=Fleet.AddDefaulted_GetRef();
            Entry.Root=Chassis;Entry.Distant=Body;
            if(Model){
                auto* High=NewObject<UStaticMeshComponent>(Root->GetOwner());
                High->SetupAttachment(Chassis);
                High->SetMobility(EComponentMobility::Movable);
                High->SetRelativeLocation(Offset);
                High->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                High->SetCanEverAffectNavigation(false);
                High->SetStaticMesh(Model);
                High->SetMaterial(0,G->CoupePaint[I%6]);
                High->RegisterComponent();
                Entry.Detailed=High;
            }
            Chassis->SetVisibility(false,true);
        }
    }
    void Cars(FVector Player,FVector Forward,float Dt){
        for(auto& Car:Fleet){
            auto* Hull=CastChecked<UBoxComponent>(Car.Root);
            const FVector Offset=Car.Root->GetComponentLocation()-Player;
            if(Car.Link&&(Offset.Size2D()>20900||((Offset|Forward)<-8500&&Offset.Size2D()>11400))){
                Car.Link=0;Recycle(Hull);
            }
            if(!Car.Link){
                if(Nearby.IsEmpty())continue;
                for(int32 K=0;K<8;K++){
                    int32 L=Nearby[Rng.RandRange(0,Nearby.Num()-1)];
                    if(Road(L).Both&&Rng.FRand()<.5f)L=-L;
                    const double Len=FVector::Dist2D(A(L),B(L));if(Len<1700.)continue;
                    const double T=Rng.FRandRange(.18f,.82f);
                    const FVector P=FMath::Lerp(A(L),B(L),T);
                    const double Dist=FVector::Dist2D(P,Player);
                    if(Dist<1950.||Dist>16900.||((P-Player)|Forward)<-6800.||FVector::Dist2D(P,G->Car->GetActorLocation())<950.)continue;
                    bool Free=true;
                    for(const auto& Other:Fleet)if(Other.Link&&FVector::Dist2D(P,Other.Root->GetComponentLocation())<1020.){Free=false;break;}
                    if(!Free)continue;
                    Car.Link=L;Car.Along=T*Len;Car.Speed=Rng.FRandRange(530.f,890.f);
                    Car.Lane=Road(L).Both?FMath::Min(177.,Road(L).Radius*.45):0.;
                    FVector D=(B(L)-A(L)).GetSafeNormal2D();
                    Deploy(Hull,P+NY::Right(D)*Car.Lane+NY::Z*61,D.Rotation(),Car.Speed);
                    break;
                }
                if(!Car.Link)continue;
            }
            if(Car.Detailed){
                // Hysteresis prevents repeated switching at the range limit.
                Car.Close=FVector::DistSquared2D(Player,Hull->GetComponentLocation())<FMath::Square(Car.Close?5800.:4800.);
                auto* Skin=ChassisStates.FindChecked(Hull).Skin;
                const bool High=Car.Close&&!Skin;
                if(Car.Detailed->IsVisible()!=High)Car.Detailed->SetVisibility(High);
                if(Skin&&Skin->IsVisible()!=Car.Close)Skin->SetVisibility(Car.Close);
                if(Car.Distant->IsVisible()==Car.Close)Car.Distant->SetVisibility(!Car.Close);
            }
            if(Hull->GetComponentLocation().Z< -80.){Recycle(Hull);Car.Link=0;continue;}
            if(Sliding(Hull,Dt)){Car.Speed=0;continue;}
            const FVector At=Hull->GetComponentLocation(),D=(B(Car.Link)-A(Car.Link)).GetSafeNormal2D();
            double Desired=Road(Car.Link).Kind==1?845.:1350.;
            auto Follow=[&](FVector P){
                const FVector V=P-At;
                const double Ahead=V|D;
                if(Ahead>0&&Ahead<1500&&FMath::Abs(V|NY::Right(D))<221.)Desired=FMath::Min(Desired,FMath::Max(0.,(Ahead-555.)*1.9));
            };
            Follow(G->Car->GetActorLocation()); Follow(G->StreetActors[0]->GetComponentLocation());
            for(auto& Other:Fleet)if(Other.Link && &Other!=&Car)Follow(Other.Root->GetComponentLocation());
            for(const auto& Person:G->People)if(Person.Moving&&Person.Crossing!=2)Follow(Person.Position);
            const double Length=FVector::Dist2D(A(Car.Link),B(Car.Link));
            const int32 Junction=End(Car.Link);
            const auto& JunctionLinks=Nodes[Junction].Adj;
            const bool Avenue=FMath::Abs(D.X)>FMath::Abs(D.Y);
            if(JunctionLinks.Num()>2&&(Avenue?G->Cycle>=17.:G->Cycle<23.||G->Cycle>=40.)){
                if(Length-Car.Along>460.)Desired=FMath::Min(Desired,FMath::Sqrt(FMath::Max(0.,(Length-Car.Along-680.)*820.)));
            }
            Car.Speed=FMath::FInterpConstantTo(Car.Speed,Desired,double(Dt),Car.Speed<Desired?274.:890.);
            Car.Along+=Car.Speed*Dt;
            if(Car.Along>=Length){
                int32 Next=0;double Best=-3.;
                for(int32 L:JunctionLinks){
                    if(L==-Car.Link||(L<0&&!Road(L).Both)||!Nodes[End(L)].Reach)continue;
                    const double Score=((B(L)-A(L)).GetSafeNormal2D()|D)+Rng.FRandRange(0.,1.42);
                    if(Score>Best){Best=Score; Next=L;}
                }
                if(!Next){
                    Recycle(Hull);Car.Link=0;continue;
                }
                Car.Along-=Length;Car.Link=Next;Trips++;
            }
            const FVector Face=(B(Car.Link)-A(Car.Link)).GetSafeNormal2D();
            Car.Lane=FMath::FInterpTo(Car.Lane,Road(Car.Link).Both?FMath::Min(177.,Road(Car.Link).Radius*.45):0.,double(Dt),4.);
            FVector Want=A(Car.Link)+Face*Car.Along+NY::Right(Face)*Car.Lane+NY::Z*55;
            FollowRoute(Hull,Want,Face,Car.Speed,Dt);
        }
    }
    int32 NearestNode(FVector P)const{
        int32 Best=-1;double Min=DBL_MAX;
        for(int32 K=0;K<Nodes.Num();K++)if(Nodes[K].Reach){
            const double D=FVector::DistSquared2D(P,Nodes[K].P);
            if(D<Min){Best=K;Min=D;}
        }
        return Best;
    }
    bool Navigate(FVector Player,int32 Target){
        if(!Nodes.IsValidIndex(Target))return false;
        int32 Start=NearestNode(Player);
        if(Start<0)return false;
        TArray<int32> Previous;Previous.Init(0,Nodes.Num());
        TArray<double> Cost;Cost.Init(DBL_MAX,Nodes.Num());
        struct FStep{double Estimate,Distance;int32 Id;};
        auto Less=[](const FStep& A0,const FStep& B0){return A0.Estimate<B0.Estimate;};
        TArray<FStep> Heap;
        Cost[Start]=0;Heap.HeapPush(FStep{0.,0.,Start},Less);
        while(!Heap.IsEmpty()){
            FStep Top;Heap.HeapPop(Top,Less,EAllowShrinking::No);
            if(Top.Id==Target)break;
            if(Cost[Top.Id]<Top.Distance)continue;
            for(int32 L:Nodes[Top.Id].Adj){
                const int32 N=End(L);
                if((L<0&&!Road(L).Both)||!Nodes[N].Reach)continue;
                double Len=Top.Distance+FVector::Dist2D(A(L),B(L));
                if(Cost[N]<=Len)continue;
                Cost[N]=Len;Previous[N]=L;
                Heap.HeapPush(FStep{Len+FVector::Dist2D(B(L),Nodes[Target].P),Len,N},Less);
            }
        }
        if(Cost[Target]==DBL_MAX)return false;
        Goal=Target;Pin=Nodes[Target].P;LastRoute=Player;
        Path.Reset();Remaining.Reset();
        for(int32 I=Target;I!=Start;I=Begin(Previous[I])){
            Path.Add(Previous[I]);Remaining.Add(Cost[Target]-Cost[I]);
        }
        UE_LOG(LogTemp,Display,TEXT("NYC route %d edges %.1f m, destination %s"),Path.Num(),Cost[Target]*.01,*Pin.ToString());
        return true;
    }
    void Clear(){Goal=-1;Path.Reset();Remaining.Reset();}
    void Guide(FVector Player,float Dt){
        if(Goal<0)return;
        if(FVector::Dist2D(Player,Pin)<980.){Clear();return;}
        NextSearch-=Dt;if(NextSearch>0.)return;
        NextSearch=.45;
        int32 Best=-1;double Nearest=DBL_MAX;
        for(int32 I=Path.Num()-1;I>=0;I--){
            double D=FMath::PointDistToSegmentSquared(Player,A(Path[I]),B(Path[I]));
            if(D<Nearest){Best=I;Nearest=D;}
        }
        if(Nearest>2700.*2700.&&FVector::Dist2D(LastRoute,Player)>2200.)Navigate(Player,Goal);
        else if(Best>=0&&Best+1<Path.Num()){
            Remaining.SetNum(Best+1,EAllowShrinking::No);Path.SetNum(Best+1,EAllowShrinking::No);
        }
    }
    static FVector2D Screen(FVector P){return FVector2D(P.Y,-P.X);}
    static FVector World(FVector2D P){return FVector(-P.Y,P.X,0);}
    void Fit(){Span=6990000.;Focus={-720000,872000,0};}
    void MapInput(ABayWalker* Walker,APlayerController* PC,float Dt){
        auto Press=[PC](FKey K){return PC->WasInputKeyJustPressed(K);};
        if(Press(EKeys::M)|| (Walker->MapOpen&&Press(EKeys::Escape)))Walker->MapOpen=!Walker->MapOpen;
        if(Walker->MapOpen!=MapWasOpen){
            MapWasOpen=Walker->MapOpen;Drag=false;
            if(MapWasOpen)Walker->Help=false;
            PC->bShowMouseCursor=MapWasOpen;
            if(MapWasOpen){
                Focus=Walker->GetActorLocation();Span=192000.;
                PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::LockOnCapture));
            }else PC->SetInputMode(FInputModeGameOnly());
        }
        if(!Walker->MapOpen)return;
        int32 W,H;PC->GetViewportSize(W,H);if(H<100)return;
        float MX=0,MY=0;
        PC->GetMousePosition(MX,MY);Cursor=FVector2D(MX,MY);
        FVector2D Centre(W*.5,H*.5);
        FVector Offset=World(Cursor-Centre)/H;
        auto Held=[PC](FKey K){return PC->IsInputKeyDown(K);};
        const double Zoom=(Press(EKeys::MouseScrollDown)?1.:0.)-(Press(EKeys::MouseScrollUp)?1.:0.)+
            (Held(EKeys::Hyphen)-Held(EKeys::Equals))*Dt*3.;
        if(Zoom!=0.){
            const double Old=Span;Span=FMath::Clamp(Span*FMath::Pow(1.55,Zoom),17000.,6990000.);
            Focus+=Offset*(Old-Span);
        }
        if(Press(EKeys::LeftMouseButton)){Drag=true;MouseDown=Cursor;DragFocus=Focus;}
        if(Drag){
            Focus=DragFocus-World(Cursor-MouseDown)*(Span/H);
            if(!Held(EKeys::LeftMouseButton)){
                if((MouseDown-Cursor).Size()<6.)Navigate(Walker->GetActorLocation(),NearestNode(Focus+Offset*Span));
                Drag=false;
            }
        }
        Focus+=FVector(Held(EKeys::W)-Held(EKeys::S),Held(EKeys::D)-Held(EKeys::A),0)*Span*Dt*.7;
        if(Press(EKeys::RightMouseButton))Clear();
        if(Press(EKeys::Home)||Press(EKeys::Z)||(Zoom>0.&&Span>=6990000.))Fit();
        if(Press(EKeys::X)){Focus=Walker->GetActorLocation();Span=108000.;}
        Focus.X=FMath::Clamp(Focus.X,-3530000.,2200000.);
        Focus.Y=FMath::Clamp(Focus.Y,-1040000.,2700000.);
        if(Press(EKeys::Enter)&&Goal>=0){Travel(Walker);MapWasOpen=false; PC->bShowMouseCursor=false;PC->SetInputMode(FInputModeGameOnly());}
    }
    void Travel(ABayWalker* Walker){
        const FVector Here=Pin;
        FVector Dir=Path.Num()?(B(Path[0])-A(Path[0])).GetSafeNormal2D():FVector::ForwardVector;
        Walker->ResetAt(false);Clear();
        Stream(Here,Dir,0,true);
        G->Car->SetActorLocationAndRotation(Here+NY::Z*58,Dir.Rotation(),false,nullptr,ETeleportType::TeleportPhysics);
        Walker->SetActorLocation(Here+NY::Z*149,false,nullptr,ETeleportType::TeleportPhysics);
        Walker->EnterCar();
        Walker->GetController()->SetControlRotation(Dir.Rotation());
    }
    void Draw(ABayHUD* Hud,ABayWalker* Pawn,float W,float H){
        const bool Full=Pawn->MapOpen;
        if(!Full&&Pawn->Room)return;
        const FVector P=Pawn->GetActorLocation();
        const FVector At=Full?Focus:P;
        const double Size=Full?H:FMath::Clamp(H*.226f,112.f,205.f),Width=Full?W:Size*1.29;
        const FVector2D Origin=Full?FVector2D::ZeroVector:FVector2D(22,H-Size-88);
        const FVector2D Dims(Width,Size),C=Origin+Dims*.5;
        const double Scale=Size/(Full?Span:Pawn->Driving?35100.:24600.);
        auto XY=[&](FVector V){return C+Screen(V-At)*Scale;};
        auto Col=[](uint32 Hex){return FLinearColor::FromSRGBColor(FColor(Hex>>16,(Hex>>8)&255,Hex&255));};
        const auto Paper=Col(0xedf4f6),Mint=Col(0x52efe0),Orange=Col(0xffb45b),Dim=Col(0x93b8c7),Deep=Col(0x091b2a);
        auto Text=[&](const FString& T,double X,double Y,FLinearColor Color,double S=1.){Hud->DrawText(T,Color,X,Y,nullptr,S);};
        auto Line=[&](FVector2D A0,FVector2D B0,FLinearColor Color,float Thick){
            const FVector2D D=B0-A0;double Low=0.,High=1.;
            for(int32 I=0;I<2;I++){
                double Lo=Origin[I]-A0[I],Hi=Lo+Dims[I];
                if(FMath::Abs(D[I])<.00001){if(Lo>0||Hi<0)return false;continue;}
                Lo/=D[I];Hi/=D[I];if(Hi<Lo)Swap(Lo,Hi);
                Low=FMath::Max(Lo,Low);High=FMath::Min(Hi,High);if(High<Low)return false;
            }
            B0=A0+D*High;A0+=D*Low;
            Hud->DrawLine(A0.X,A0.Y,B0.X,B0.Y,Color,Thick);return true;
        };
        auto Inside=[&](FVector2D V,double Radius){return FMath::Abs(V.X-C.X)<Width*.5-Radius&&FMath::Abs(V.Y-C.Y)<Size*.5-Radius;};
        Hud->DrawRect(Deep,Origin.X-3,Origin.Y-3,Width+6,Size+30);
        Hud->DrawRect(Col(0x0b1e2f),Origin.X,Origin.Y,Width,Size);
        auto TL=XY({2457600,-1126400,0}),BR=XY({-3686400,2969600,0});
        auto L=FVector2D(FMath::Max(Origin.X,TL.X),FMath::Max(Origin.Y,TL.Y));
        auto R=FVector2D(FMath::Min(Origin.X+Width,BR.X),FMath::Min(Origin.Y+Size,BR.Y));
        auto UV=(L-TL)/(BR-TL),DUV=(R-L)/(BR-TL);
        if(L.X<R.X&&L.Y<R.Y)Hud->DrawTexture(G->Chart,L.X,L.Y,R.X-L.X,R.Y-L.Y,UV.X,UV.Y,DUV.X,DUV.Y,FLinearColor::White,BLEND_Opaque);
        const bool Local=!Full||Span<720000;
        if(Local){
            const FIntPoint Lo=NY::Cell(At+World(-Dims*.5)/Scale),Hi=NY::Cell(At+World(Dims*.5)/Scale);
            int32 Labels=0;TArray<FVector2D> LabelPos;TSet<int32> Named;
            for(int32 X=Hi.X-1;X<=Lo.X+1;X++)for(int32 Y=Lo.Y-1;Y<=Hi.Y+1;Y++){
                const auto* Area=Index.Find(FIntPoint(X,Y));if(!Area)continue;
                for(int32 Id:Area->Roads){
                    auto Start=XY(A(Id)),EndPoint=XY(B(Id));
                    const auto& Rd=Road(Id);
                    const double Px=FMath::Clamp(Scale*Rd.Radius*1.45,1.15,19.);
                    const bool Main=Rd.Radius>700||Rd.Kind==2;
                    if(!Line(Start,EndPoint,Main?Col(0x97adb4):Col(0x708a96),Px))continue;
                    FVector2D Pos=(Start+EndPoint)*.5;
                    if(Full&&Span<235000&&Labels<55&&Inside(Pos,65)&&!Named.Contains(Rd.Name)){
                        bool Allow=true;
                        for(auto Last:LabelPos)if(FMath::Abs(Last.X-Pos.X)<128&&FMath::Abs(Last.Y-Pos.Y)<49)Allow=false;
                        if(Allow){LabelPos.Add(Pos);Named.Add(Rd.Name);Labels++;}
                    }
                }
            }
            if(Full){
                // Choose labels again by insertion order of the compact set.
                int32 I=0;
                for(int32 Key:Named){
                    const auto& S=Names[Key];auto Q=LabelPos[I++];
                    Text(S,Q.X-S.Len()*3.04+1,Q.Y+1,Deep,.86);Text(S,Q.X-S.Len()*3.04,Q.Y,Paper,.86);
                }
            }
        }
        if(Full){
            auto Name=[&](const TCHAR* T,FVector V,double S){
                FVector2D Q=XY(V);
                if(Inside(Q,59)){double Left=Q.X-FCString::Strlen(T)*3.95*S;Text(T,Left+1,Q.Y+2,Deep,S);Text(T,Left,Q.Y,Paper,S);}
            };
            if(Span>320000.){
                Name(TEXT("MANHATTAN"),{410000,0,0},1.22);Name(TEXT("BRONX"),{1350000,372000,0},1.24);
                Name(TEXT("BROOKLYN"),{-949000,700000,0},1.22);Name(TEXT("QUEENS"),{40000,1530000,0},1.24);
                Name(TEXT("STATEN ISLAND"),{-2370000,-302000,0},1.13);
            }else Name(TEXT("FIFTH AVENUE"),FifthSpawn+FVector(12100,0,0),1.13);
        }
        if(Goal>=0){
            for(int32 Pass=0;Pass<2;Pass++){
                double Stroke=Full?5.:3.;
                auto Segment=[&](FVector U,FVector V){Line(XY(U),XY(V),Pass?Mint:Deep,Stroke+(Pass?0.:3.));};
                for(int32 Link:Path)Segment(A(Link),B(Link));
                Segment(P,Path.Num()?A(Path.Last()):Pin);
            }
            auto V=XY(Pin);
            if(Inside(V,9)){
                Hud->DrawRect(Deep,V.X-8,V.Y-8,16,16);Hud->DrawRect(Orange,V.X-5,V.Y-5,10,10);
            }
        }
        if(Inside(XY(G->Car->GetActorLocation()),5)&&!Pawn->Driving){
            auto V=XY(G->Car->GetActorLocation());Hud->DrawRect(Orange,V.X-3,V.Y-3,6,6);
        }
        FVector2D Here=XY(P);
        if(Inside(Here,13)){
            FVector2D Nose=Screen(Pawn->GetControlRotation().Vector()).GetSafeNormal(),Side(-Nose.Y,Nose.X);
            for(auto Color:{Deep,Paper}){
                Line(Here+Nose*9,Here-Nose*6+Side*6,Color,Color==Deep?7:3);
                Line(Here+Nose*9,Here-Nose*6-Side*6,Color,Color==Deep?7:3);
                Line(Here+Nose*7,Here-Nose*2,Color,Color==Deep?7:4);
            }
        }
        FString Info=LocalLink?Names[Road(LocalLink).Name]:TEXT("NEW YORK CITY");
        if(Goal>=0){
            double Dist=Path.Num()?Remaining.Last()+FVector::Dist2D(P,B(Path.Last())):FVector::Dist2D(P,Pin);
            Info=FString::Printf(TEXT("%.2f km   %s"),Dist*.00001,Path.Num()?*Names[Road(Path.Last()).Name]:TEXT("DESTINATION"));
        }
        if(!Full){
            Hud->DrawRect(Mint,Origin.X,Origin.Y+Size+2,3,23);
            Text(Info.Left(29),Origin.X+9,Origin.Y+Size+6,Goal>=0?Mint:Paper,.91);
            return;
        }
        Hud->DrawRect(Deep,0,0,W,58);Hud->DrawRect(Mint,22,17,3,25);
        Text(TEXT("NEW YORK CITY"),36,16,Paper,1.43);Text(Info,238,20,Mint,1.08);
        Text(Goal>=0?TEXT("ENTER    Travel to pin"):TEXT("CLICK    Set GPS destination"),W-232,20,Orange,1.04);
        Hud->DrawRect(Deep,0,H-46,W,46);
        Text(TEXT("M  Back       Wheel  Zoom       Drag  Pan       Z  Five boroughs       X  Recenter       Right click  Clear"),22,H-31,Paper,1.);
        double Meters=FMath::Pow(10.,FMath::FloorToDouble(FMath::LogX(10.,135./(Scale*100.))));
        if(Meters*100*Scale<34)Meters*=2.;
        double X=W-166;
        Hud->DrawRect(Dim,X,H-17,Meters*100*Scale,2);
        Text(Meters>=1000?FString::Printf(TEXT("%.0f km"),Meters/1000.):FString::Printf(TEXT("%.0f m"),Meters),X,H-36,Dim,.9);
    }
};
