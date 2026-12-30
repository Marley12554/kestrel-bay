// 18-inch Photon-style aero covers in wheel-local space. Each side faces
// outwards and spins on the same axis as the four suspension traces.
static void Photon(FBatch& Batch,double Side){
    FStreetDetail Tire;
    const FVector O{},Axis(0,Side,0);
    const FColor Rubber(5,6,7),Dark(10,12,15,232),Rim(77,82,89,232),Face(51,56,62,232);
    Tire.Turn(O,Axis,{{22.5,-10.5},{26,-11.8},{30,-11.6},{32.5,-11.},{34,-9.3},{34.35,-8.4},
        {34.5,-5.7},{33.7,-5.5},{33.7,-4.9},{34.5,-4.7},{34.5,-.4},{33.7,-.3},{33.7,.35},
        {34.5,.45},{34.5,4.6},{33.7,4.8},{33.7,5.4},{34.5,5.6},{34.3,8.4},{33.6,9.9},
        {32.2,11.1},{29.8,11.7},{27.9,11.8},{27.7,11.98},{27.43,11.82},{24.,11.4},{22.5,10.8}},Rubber,128);
    Tire.Turn(O,Axis,{{.01,-10.7},{22.75,-10.7},{23.18,-10.3},{23.18,10.85},{23.52,11.35},{23.28,11.74},{22.6,11.64},{22.42,11.2},{21.8,9.7},{.1,9.7}},Dark,112);
    Tire.Turn(O,Axis,{{23.26,11.65},{23.17,11.81},{22.87,11.81},{22.65,11.6}},Rim,112);
    Tire.Turn(O,Axis,{{6.8,11.7},{6.4,12.26},{4.4,12.56},{4.1,12.31},{.01,12.31}},Face,84);
    Tire.Turn(O,Axis,{{4.12,12.28},{3.91,12.62},{.01,12.65}},Dark,64);
    auto P=[&](double R,double A,double H){return FVector(R*FMath::Cos(A),H*Side,R*FMath::Sin(A));};
    const double Slice=2.*UE_PI/7.;
    for(int32 I=0;I<7;I++){
        const double Start=Slice*I;
        for(int32 J=0;J<14;J++){
            const double T=J/13.,R=5.9+16.8*T,Radius=12.4-.88*T*T;
            const double Slot=FMath::SmoothStep(.06,.84,T)*.34;
            for(int32 K=0;K<=14;K++){
                const double U=K/14.;
                const double A=Start+T*.17+Slice*(U*(1.-Slot)+.5*Slot);
                const double Bevel=FMath::Min(1.,FMath::Min(U,1.-U)*12.);
                Tire.Add(P(R,A,Radius-(1.-Bevel)*1.85-.45*U),(Axis+P(.12*T,A,0)).GetSafeNormal(),K<2?Rim:K>12?Dark:Face);
                if(J&&K){
                    const int32 V=Tire.Points.Num()-1;
                    Tire.Indices.Append({V-16,V-1,V,V-16,V,V-15});
                }
            }
        }
    }
    // Slim silver centre emblem.
    auto Star=[&](double X,double Z){Tire.Add({X,Side*12.77,Z},Axis,FColor(147,158,168));};
    int32 I=Tire.Points.Num();
    Star(-2.52,1.15);Star(0,1.63);Star(2.52,1.15);Star(2.07,.68);Star(.45,.86);Star(0,-2.65);Star(-.45,.86);Star(-2.07,.68);
    Tire.Indices.Append({I,I+1,I+7,I+7,I+1,I+6,I+6,I+1,I+4,I+6,I+4,I+5,I+4,I+1,I+3,I+1,I+2,I+3});
    Batch=MoveTemp(static_cast<FBatch&>(Tire));
}

// Contoured clothes use the same joint bind planes as the scanned heads.
// Each ring describes height, depth, width and the fore/aft offset.
static void Tailor(FBatch& B,int32 ID){
    const int32 K=ID%5,Person=ID/5;
    const double S=.93+.033*(Person%4),Side=K%2?-1.:1.;
    const FColor Coats[]={FColor(29,41,65),FColor(67,19,15),FColor(23,45,40),FColor(84,56,28),FColor(15,22,31),FColor(83,71,57),FColor(39,28,54),FColor(44,48,49)};
    const FColor Jacket=Coats[(Person*13)%8],Dark(11,13,17),Seam(80,82,87),Denim(15,21,31);
    struct FRing { double X,Y,Z,W; };
    auto Shape=[&](double Offset,FColor C,const TArray<FRing>& Rings,int32 Sides){
        for(int32 J=0;J<Rings.Num();J++){
            const FRing R=Rings[J],Prev=Rings[FMath::Max(0,J-1)],Next=Rings[FMath::Min(Rings.Num()-1,J+1)];
            for(int32 I=0;I<Sides;I++){
                const double A=I*2.*UE_PI/Sides,CS=FMath::Cos(A),SN=FMath::Sin(A);
                const double Fold=1.+.013*FMath::Sin(7.*A+J*.52+Person);
                const FVector Pos(R.W+R.Y*CS*Fold,Offset+R.Z*SN*Fold,R.X);
                FVector T(-R.Y*SN,R.Z*CS,0.),U(Next.W-Prev.W+(Next.Y-Prev.Y)*CS,(Next.Z-Prev.Z)*SN,Next.X-Prev.X);
                B.Add(Pos*S,(T^U).GetSafeNormal(),C);
                if(J){
                    int32 V=B.Points.Num()-1,W=(I+1==Sides?V-Sides+1:V+1);
                    B.Indices.Append({V-Sides,V,W,W,W-Sides,V-Sides});
                }
            }
        }
    };
    if(!K){
        Shape(0,Jacket,{{86,13,21,0},{87,15.5,22,0},{91,15.7,22.5,0},{93,15.1,22,0},{98,16.3,23,0},{100,15.4,22,0},{105,15.8,22.2,0},{115,16.3,22.3,0},{126,16.2,23.3,0},{136,15.7,25,0},{141,14.2,25.7,0},{146,12.3,22.1,0},{149,11,16,0},{151,8,11,0}},40);
        Shape(0,Coats[(Person+3)%8],{{143,13,16,0},{145,15,17,0},{147,14.6,17,0},{149,15.5,17.6,0},{151,15.1,17,0},{154,12.9,15.6,0},{155,9,10,0}},40);
        Shape(0,Person%3?Dark:Jacket,{{168,10.8,10.8,-.7},{169,11.3,11.3,-.7},{170,11.6,11.6,-.7},{172,11.6,11.5,-.8},{172.5,11.1,11,-.8},{173,11.4,11.3,-.8},{176,10.9,10.8,-1.},{179,9.5,9.6,-1.},{181,6.4,7,-1.},{182.5,2.7,3,-1.},{183,.2,.2,-1}},36);
        for(int32 I=0;I<8;I++){
            const double Z=95.+I*6.;
            Shape(0,Seam,{{Z,.56,.56,16.05},{Z+.55,1,1,16.2},{Z+1.56,.66,.66,16.2}},9);
        }
    }else if(K<3){
        Shape(Side*10.3,Denim,{{-74,8.7,8.4,0},{-71,9.5,9.1,0},{-69,8.9,8.5,0},{-63,9.6,9.2,0},{-60,9.,8.9,0},{-48,9.7,9.4,0},{-43,9.1,9.,0},{-41,9.9,9.62,.55},{-38,10.,9.8,.85},{-34,9.8,9.52,.16},{-18,10.1,10.,0},{2,10.3,10.3,0},{9,9,9,0}},26);
        Shape(Side*10.3,Dark,{{-81.7,14.6,8.6,5},{-80.8,16,9,5},{-77.9,16.3,9.4,5},{-77.3,16.2,9.2,5},{-74.9,15,8.9,5},{-72,12.4,8.6,3},{-67,9.6,8.,0}},28);
        Shape(Side*10.3,Seam,{{-80,16.4,9.45,5},{-78.95,16.4,9.5,5}},28);
    }else{
        Shape(Side*23.6,Jacket,{{-49,6.25,6,0},{-47,7.1,6.9,0},{-45,7.6,7.1,0},{-44,7,7,0},{-39,7.8,7.1,0},{-32,7.36,7.5,0},{-29,7.91,7.8,0},{-26,7.51,7.2,0},{-15,8.1,8.2,0},{-4,8.5,8.3,0},{0,7.9,7.5,0},{3,6.8,6.3,0},{5,4.25,4.2,0},{6,.2,.2,0}},24);
        Shape(Side*23.6,Dark,{{-50,6.4,6,0},{-49,6.8,6.8,0},{-47,7.4,7.1,0}},24);
    }
}
