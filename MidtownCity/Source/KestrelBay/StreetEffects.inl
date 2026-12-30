    // Bounded, disposable street and lens effects. Pool geometry remains in
    // absolute coordinates so that its reflected buildings stay registered.
    struct FSpot {
        UProceduralMeshComponent* Mesh=nullptr;
        FVector Centre{};
        TArray<FVector> Basis;
        float Age=0;
    };
    TArray<FSpot> Pools;
    float LensTime=0,LensWind=0;
    int32 SplashID=0;
    void Lens(){
        LensTime=2.7f;LensWind=0;++SplashID;
        if(G->DropMask)return;
        constexpr int32 Size=64;
        G->DropMask=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8);
        G->DropMask->NeverStream=true;
        G->DropMask->Filter=TF_Bilinear;
        auto& M=G->DropMask->GetPlatformData()->Mips[0];
        auto* RGBA=static_cast<FColor*>(M.BulkData.Lock(LOCK_READ_WRITE));
        for(int32 Y=0;Y<Size;Y++)for(int32 X=0;X<Size;X++){
            const double U=(X-31.5)/31.5,V=(Y-31.5)/31.5;
            const double Angle=FMath::Atan2(V,U);
            const double R=FMath::Sqrt(U*U+V*V)+.035*FMath::Sin(Angle*5.)+.026*FMath::Cos(Angle*9.);
            const double Rim=FMath::SmoothStep(.48,.78,R);
            const double Edge=1.-FMath::SmoothStep(.78,.93,R);
            RGBA[Y*Size+X]=FColor(152-57*Rim,9,18,uint8(Edge*(142+78*Rim)));
        }
        M.BulkData.Unlock();G->DropMask->UpdateResource();
    }
    void StreetSpot(FVector Position){
        if(Pools.Num()>=10){Pools[0].Mesh->DestroyComponent();Pools.RemoveAt(0);}
        FHitResult Ground;
        FVector Eye=Position+NY::Z*59;
        if(!G->GetWorld()->LineTraceSingleByChannel(Ground,Eye,Position-NY::Z*33,ECC_Visibility)||Ground.Normal.Z<.75)return;
        const FVector ImpactPoint=Ground.ImpactPoint+NY::Z*1.1;
        NY::FGeo Surface;
        FRandomStream R(1857+ReactionCount);
        for(int32 Drop=0;Drop<10;Drop++){
            const double Angle=R.FRand()*UE_PI*2.;
            const FVector Axis(FMath::Cos(Angle),FMath::Sin(Angle),0);
            FVector O=Drop==0?ImpactPoint:ImpactPoint+Axis*R.FRandRange(27,48);
            const double Radius=Drop==0?32.:R.FRandRange(1.2f,4.2f);
            const int32 Centre=Surface.Points.Num(),N=Drop?12:72;
            Surface.Add(O,NY::Z,FColor(33,1,2,6));
            for(int32 I=0;I<N;I++){
                double A=I*UE_PI*2./N;
                const double RR=Radius*(1.+.096*FMath::Cos(5*A)+.047*FMath::Sin(9*A));
                const FVector V=O+RR*(Axis*FMath::Cos(A)+NY::Right(Axis)*FMath::Sin(A)*.77);
                Surface.Add(V,NY::Z,FColor(49,1,3,15));
                Surface.Indices.Append({Centre,Centre+1+(I+1)%N,Centre+1+I});
            }
        }
        FSpot Spot;
        Spot.Centre=ImpactPoint;Spot.Basis=Surface.Points;
        for(auto& V:Surface.Points)V=ImpactPoint+(V-ImpactPoint)*.09;
        Spot.Mesh=Surface.Install(Root,G->PoolFinish,false,true);
        Spot.Mesh->SetCastShadow(false);
        Pools.Add(MoveTemp(Spot));
        G->ActivePools=Pools.Num();
    }
    void UpdateEffects(FVector Eye,float Dt){
        LensTime=FMath::Max(0.f,LensTime-Dt);
        LensWind+=Dt*(.135f+G->Body->GetPhysicsLinearVelocity().Size2D()/5100.);
        for(int32 I=Pools.Num()-1;I>=0;I--){
            auto& P=Pools[I];P.Age+=Dt;
            if(P.Age>28||FVector::Dist2D(Eye,P.Centre)>10200){
                P.Mesh->DestroyComponent();Pools.RemoveAtSwap(I);continue;
            }
            if(P.Age<3.2||P.Age>24){
                double Radius=(.09+.91*FMath::SmoothStep(0.f,3.f,P.Age))*(1.-FMath::SmoothStep(24.f,28.f,P.Age));
                TArray<FVector> V;
                for(FVector Q:P.Basis)V.Add(P.Centre+(Q-P.Centre)*Radius);
                P.Mesh->UpdateMeshSection(0,V,{},{},{},{});
            }
        }
        G->ActivePools=Pools.Num();
    }
    void DrawLens(ABayHUD* Hud,float W,float H){
        if(LensTime<=0||!G->DropMask)return;
        FRandomStream R(7307+SplashID);
        for(int32 I=0;I<31;I++){
            const double X=R.FRandRange(-.39,.39),Y=R.FRandRange(-.31,.34);
            const double Air=LensWind*R.FRandRange(.67,1.46);
            const double Size=H*(I<6?R.FRandRange(.017,.038):R.FRandRange(.004,.013));
            FVector2D D(X,Y-.14);D.Normalize();
            const double Angle=FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X));
            const double PX=W*(.5+X+.37*D.X*Air),PY=H*(.5+Y+.42*D.Y*Air+.02*(2.7-LensTime));
            const double Width=Size*(1.+Air*3.2);
            const float Alpha=.86f*FMath::SmoothStep(0.f,.75f,LensTime)*float(1.-FMath::SmoothStep(.45,1.32,Air));
            if(Alpha>0.)Hud->DrawTexture(G->DropMask,PX-Width*.5,PY-Size*.5,Width,Size,0,0,1,1,FLinearColor(1,1,1,Alpha),BLEND_Translucent,1,false,Angle,FVector2D(.5,.5));
        }
    }
