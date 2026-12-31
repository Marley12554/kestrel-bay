// Geometry uses a +X forward, +Y right frame with z=0 at the contact patch.
// Panels and the rolling assemblies pivot in that same frame.
namespace Motor {
const FVector X(1,0,0),Y(0,1,0),Z(0,0,1);
const FColor Rubber(8,10,12,70),Seal(5,7,9,70),Metal(91,100,109,48),Bright(189,196,205,48),
    Steel(44,50,57,92),Cloth(20,23,26,80),Hide(25,28,33,64),Tile(149,158,163,92),Black(6,8,11,92),
    Snow(245,248,244,32),Red(210,12,8,32),Stripe(16,71,164,32),LED(126,211,251,105),Ink(2,5,8,80);
static FColor Finish(FColor C,uint8 Tag=32){C.A=Tag;return C;}
static USceneComponent* Joint(USceneComponent* Parent,FVector At){
    auto* C=NewObject<USceneComponent>(Parent->GetOwner());
    C->SetupAttachment(Parent); C->SetMobility(EComponentMobility::Movable);
    C->SetRelativeLocation(At); C->RegisterComponent();return C;
}
struct FSurface:FBatch {
    void Copy(const FSurface& Other,FVector At,FVector Front,double Scale=1.){
        const int32 Base=Points.Num();
        auto Align=[&](FVector V){return Front*V.X+FVector(-Front.Y,Front.X,0)*V.Y+Z*V.Z;};
        for(int I=0;I<Other.Points.Num();I++)Add(At+Align(Other.Points[I])*Scale,Align(Other.Normals[I]),Other.Colors[I]);
        for(int I:Other.Indices)Indices.Add(Base+I);
    }
    void Tri(int32 A,int32 B,int32 C){
        const FVector N=(Points[C]-Points[A])^(Points[B]-Points[A]);
        if(N.SizeSquared()<1.e-10)return;
        if((N|(Normals[A]+Normals[B]+Normals[C]))<0)Swap(B,C);
        Indices.Append({A,B,C});
    }
    void Join(int I,int J){
        Tri(I,I+1,J);Tri(J,I+1,J+1);
    }
    void Quad(FVector A,FVector B,FVector C,FVector D,FColor T){
        FVector N=((B-A)^(C-A)).GetSafeNormal();
        int I=Points.Num();
        Add(A,N,T);Add(B,N,T);Add(C,N,T);Add(D,N,T);
        Tri(I,I+1,I+2);Tri(I,I+2,I+3);
    }
    void Box(FVector P,FVector U,FVector V,FVector W,FColor T){
        for(double K:{-1.,1.}){
            FVector A=U*K;
            Quad(P+A-V*K-W,P+A+V*K-W,P+A+V*K+W,P+A-V*K+W,T);
            Quad(P+V*K-U*K-W,P+V*K-U*K+W,P+V*K+U*K+W,P+V*K+U*K-W,T);
            Quad(P+W*K-U-V*K,P+W*K+U-V*K,P+W*K+U+V*K,P+W*K-U+V*K,T);
        }
    }
    void Block(FVector P,FVector E,FColor T){Box(P,X*E.X,Y*E.Y,Z*E.Z,T);}
    void Rod(FVector A,FVector B,double R,FColor C,int S=9,double End=-1.){
        const FVector D=(B-A).GetSafeNormal();if(D.IsZero())return;
        FVector U,V;D.FindBestAxisVectors(U,V);
        if(End<0.)End=R;
        const int Start=Points.Num();
        Add(A,-D,C);Add(B,D,C);
        for(int J=0;J<=S;J++){
            const double W=2.*UE_PI*J/S;
            FVector N=U*FMath::Cos(W)+V*FMath::Sin(W);
            int I=Points.Num();Add(A+N*R,N,C);Add(B+N*End,N,C);
            if(J){Join(I-2,I);Tri(Start,I-2,I);Tri(Start+1,I-1,I+1);}
        }
    }
    void Ring(FVector P,FVector Axis,double Radius,double R,FColor T,int N=32,int K=6){
        FVector U,V;Axis=Axis.GetSafeNormal();Axis.FindBestAxisVectors(U,V);
        for(int I=0;I<=N;I++){
            double A=2.*UE_PI*I/N;
            FVector L=U*FMath::Cos(A)+V*FMath::Sin(A);
            for(int J=0;J<=K;J++){
                double B=2.*UE_PI*J/K;
                FVector D=L*FMath::Cos(B)+Axis*FMath::Sin(B);
                int H=Points.Num();Add(P+L*Radius+D*R,D,T);
                if(I&&J)Join(H-2-K,H-1);
            }
        }
    }
    // Superellipsoids give continuous highlights along headrests, console
    // bolsters, mirrors, light lenses and the radiused commercial panels.
    void Pad(FVector P,FVector E,FColor T,double Ex=.36,int S=16,int R=8,FQuat Q=FQuat::Identity){
        auto Pow=[](double V,double W){return FMath::Abs(V)<1.e-8?0.:FMath::Sign(V)*FMath::Pow(FMath::Abs(V),W);};
        for(int J=0;J<=R;J++){
            double B=UE_PI*(double(J)/R-.5);
            for(int I=0;I<=S;I++){
                double A=2.*UE_PI*I/S;
                const FVector U=FVector(FMath::Cos(A)*FMath::Cos(B),FMath::Sin(A)*FMath::Cos(B),FMath::Sin(B));
                auto Dir=[&](double W){return FVector(Pow(U.X,W),Pow(U.Y,W),Pow(U.Z,W));};
                const int H=Points.Num();
                Add(P+Q.RotateVector(E*Dir(Ex)),Q.RotateVector((Dir(2.-Ex)/E).GetSafeNormal()),T);
                if(J&&I)Join(H-2-S,H-1);
            }
        }
    }
    void Strip(FVector A,FVector B,FVector C,FVector D,FColor T,int N,double Bow){
        for(int I=0;I<=N;I++){
            const double F=double(I)/N;
            FVector H=Z*(F*(1.-F)*4.*Bow);
            const FVector P=FMath::Lerp(A,B,F)+H,Q=FMath::Lerp(D,C,F)+H;
            const FVector Norm=(((B-A)+Z*(4.*Bow*(1.-2.*F)))^(Q-P)).GetSafeNormal();
            int K=Points.Num();Add(P,Norm,T);Add(Q,Norm,T);
            if(I)Join(K-2,K);
        }
    }
    UProceduralMeshComponent* Put(FRig& R,USceneComponent* Parent,FVector Local=FVector::ZeroVector,
                                  bool Glass=false,bool Body=false,bool Close=false){
        if(!Indices.Num())return nullptr;
        for(auto& Point:Points)Point-=Local;
        auto* C=Install(Parent,Glass?R.Glass:R.Finish,false);
        if(Glass){C->SetCastShadow(false);C->SetTranslucentSortPriority(1);R.Windows.Add(C);}
        if(Body)R.Panels.Add(C);
        if(Close){R.Detail.Add(C);C->SetVisibleInRayTracing(false);}
        return C;
    }
};
static void AssembleWheel(FRig& R,int I,bool Factory){
    const FSpec& D=*R.Data;
    auto& W=R.Tires[I];
    const double S=I%2?1.:-1.,Radius=D.Radius,Width=D.Heavy()?14.:D.Type==Roadster?13.5:11.5;
    const double Lip=Radius*(D.Heavy()?.56:D.Type==Grand?.70:D.Type==Roadster?.755:D.Type==Town?.60:.675);
    FSurface Tire,Brake,Bits;
    const FVector Out=Y*S;
    if(!Factory){
        W.Pivot=Joint(R.Root,D.Mount(I)+Z*(Radius-D.Rest));
        W.Rotor=Joint(W.Pivot,{0,0,0});
        // Crown, shoulder roll-off, sidewalls, flanges and continuous grooves.
        TArray<FVector2D> Profile={{Lip-1.,-Width+.75},{Lip+2.,-Width-.3},{Radius-5.,-Width-.55},
            {Radius-1.,-Width+.8},{Radius,-Width+2.6}};
        for(double T:{-.54,-.19,.19,.54}){
            Profile.Append({{Radius,Width*T-.45},{Radius-.95,Width*T-.34},{Radius-.95,Width*T+.34},{Radius,Width*T+.45}});
        }
        Profile.Append({{Radius,Width-2.6},{Radius-1.,Width-.8},{Radius-5.,Width+.55},{Lip+2.,Width+.3},{Lip-1.,Width-.75}});
        for(int A=0;A<=48;A++){
            double T=2.*UE_PI*A/48.;FVector N=X*FMath::Cos(T)+Z*FMath::Sin(T);
            for(int J=0;J<Profile.Num();J++){
                auto P=Profile[J],Delta=Profile[FMath::Min(Profile.Num()-1,J+1)]-Profile[FMath::Max(0,J-1)];
                int H=Tire.Points.Num();
                Tire.Add(N*P.X+Out*P.Y,(N*Delta.Y-Out*Delta.X).GetSafeNormal(),Rubber);
                if(A&&J)Tire.Join(H-1-Profile.Num(),H-1);
            }
        }
        const bool Dark=D.Type==Patrol||D.Type==Hybrid||D.Type==Roadster;
        const FColor Alloy=Dark?Steel:Bright;
        Tire.Ring(Out*(Width-.6),Out,Lip,1.05,Alloy,48);
        Tire.Ring(Out*(Width+.45),Out,Lip+2.6,.31,Seal,48,4);
        Tire.Rod(-Out*Width,Out*(Width-6.),Lip-1.,Black,36);
        const int Spokes=D.Heavy()?10:D.Type==Crew?6:D.Type==Luxe?15:D.Type==Grand?12:D.Type==Town?9:D.Type==Patrol?12:5;
        for(int K=0;K<Spokes;K++){
            const double A=2.*UE_PI*K/Spokes;FVector L=X*FMath::Cos(A)+Z*FMath::Sin(A),M=L^Out;
            const FVector P=Out*(Width-.65);
            Tire.Box(P+L*(Lip*.58),L*(Lip*.425),M*(Spokes<9?2.35:1.05),Out*1.15,Alloy);
            if(Spokes<9||D.Type==Luxe)Tire.Rod(P+L*6,P+L*(Lip-1)+M*3.1,1.12,Alloy,6);
            if(K<6){
                double B=UE_PI*K/3.;
                Bits.Rod(P+(X*FMath::Cos(B)+Z*FMath::Sin(B))*4.6,P+Out*1.87+(X*FMath::Cos(B)+Z*FMath::Sin(B))*4.6,.81,Metal,6);
            }
        }
        Tire.Rod(Out*(Width-4.),Out*(Width+1.),6.2,Alloy,24);
        Tire.Rod(Out*(Width+1.),Out*(Width+1.34),3.3,Black,24);
        Tire.Put(R,W.Rotor);
        Bits.Put(R,W.Rotor,{},false,false,true);
    }
    FSurface Disc;
    Disc.Rod(Out*(Width-5.),Out*(Width-3.5),Lip*.82,Metal,32);
    for(int K=0;K<14;K++){
        const double A=2.*UE_PI*K/14.;
        const FVector V=(X*FMath::Cos(A)+Z*FMath::Sin(A))*(Lip*.68);
        Disc.Rod(V+Out*(Width-3.5),V+Out*(Width-3.26),.45,Seal,6);
    }
    Disc.Put(R,W.Rotor,{},false,false,true);
    Brake.Pad(X*(-Lip*.66)+Out*(Width-3.6),{3.6,2.45,7.2},D.Type==Roadster?Red:Steel,.42,12,6);
    Brake.Put(R,W.Pivot,{},false,false,true);
    FSurface Damper;
    Damper.Rod({0,0,-12},{0,0,10},2.4,Steel);
    Damper.Rod({0,0,8},{0,0,28},1.6,Bright);
    for(int K=0;K<6;K++)Damper.Ring(Z*(K*3.2+3),Z,4.9,.78,Metal,12,4);
    W.Strut=Damper.Put(R,W.Pivot,{},false,false,true);
    W.Strut->SetRelativeLocation(-Out*(Width+1.));
}
static void Chassis(FRig& R){
    const FSpec& D=*R.Data;
    FSurface Under,Mechanical;
    const double L=D.Length*.5,W=D.Width*.5;
    const double H=D.Rest-D.Radius-2.;
    Under.Block({0,0,H+4.},{L-30.,W-27.,3.6},Rubber);
    for(double Side:{-1.,1.}){
        Under.Block({0,Side*(W-36.),H+1.},{L-38.,5.,3.6},Steel);
        for(int K:{0,2}){
            FVector P={D.Axle(K),Side*D.Track*.45,D.Radius-8.};
            Mechanical.Rod(P,{P.X+15.,Side*34.,H},2.6,Steel);
            Mechanical.Rod(P,{P.X-15.,Side*34.,H},2.6,Steel);
            if(D.Heavy())Mechanical.Rod(P-X*46.,P+X*46.,3.4,Black);
        }
    }
    for(int K:{0,2}){
        FVector C={D.Axle(K),0,D.Radius};
        Under.Rod(C-Y*(D.Track*.5),C+Y*(D.Track*.5),3.,Steel);
        if(D.Drive==Both||(K==2)==(D.Drive==Rear))Mechanical.Pad(C,{15,15,9},Steel,.64);
    }
    if(D.Plant!=EV){
        Mechanical.Rod({D.Axle(2),0,H+4.},{D.Axle(0),0,H+4.},4.,Metal);
        for(double K:{-1.,1.}){
            double V=K*(W-37.);
            if(K>0&&D.Type!=Luxe&&D.Type!=Roadster&&D.Type!=Grand&&D.Type!=Town)continue;
            Mechanical.Rod({D.Axle(0),V*.4,H},{-L+71.,V,H},3.6,Metal,14);
            Mechanical.Pad({-L+58.,V,H+2.},{24,12,7},Steel,.47);
            const double Tip=-L+(D.Type==Roadster?17.:-.3);
            Mechanical.Rod({-L+54.,V,H+5.},{Tip,V,H+5.},4.1,Bright,18);
            Mechanical.Rod({Tip,V,H+5.},{Tip-.45,V,H+5.},3.36,Black,20);
        }
    }
    if(D.Plant==EV||D.Plant==Mixed){
        Mechanical.Block({0,0,H-.25},{D.Base*.32,W*.59,2.4},Metal);
        for(int K=-4;K<=4;K++)Mechanical.Block({D.Base*K*.063,0,H-2.8},{.8,W*.55,.5},Steel);
    }
    Under.Put(R,R.Root,Z*D.Rest);
    Mechanical.Put(R,R.Root,Z*D.Rest,false,false,true);
}
}
