// Units: cm, s, kg. Each entry describes a real chassis layout, including
// front and rear overhang, seat hardpoints, driven axles and usable gearbox.
namespace Motor {
enum Kind : uint8 { Electric, Roadster, Town, Taxi, Patrol, Grand, Crew, Cargo, BoxTruck, Transit, Medic, Engine, Hybrid, Luxe, Count };
enum Power : uint8 { EV, Gas, Diesel, Mixed };
enum Axles : uint8 { Front, Rear, Both };

struct FSpec {
    Kind Type;
    const TCHAR* Name;
    // Dimensions at the outer body (mirrors excluded). Nose is front overhang.
    double Length,Width,Height,Base,Nose,Radius,Track,Rest,Kg;
    Power Plant; Axles Drive;
    double Torque,FinalDrive,SpeedMph,Lock,Spring,Damping,FrontWeight;
    // Station of firewall, B-pillar, back of passenger cabin, roof start/end,
    // belt line and driver's hip above road, all in the vehicle frame.
    double Dash,Pillar,Back,RoofF,RoofR,Belt,Hip;
    int Rows;
    FColor Trim;
    FVector SeatAnchor{},PassengerAnchor{},CameraOffset{},MassShift{};
    double Gain=1.,HingeAngle=64.;
    bool Heavy()const{return Type==BoxTruck||Type==Transit||Type==Medic||Type==Engine;}
    bool Service()const{return Type==Patrol||Type==Medic||Type==Engine;}
    bool CabOver()const{return Type==BoxTruck||Type==Engine||Type==Transit;}
    double Axle(int I)const{return Length*.5-Nose-(I>=2?Base:0.);}
    double Top()const{return SpeedMph*44.704;}
    double SeatX()const{return !SeatAnchor.IsZero()?SeatAnchor.X:Type==Transit?Length*.5-108.:Dash-(CabOver()?57.:78.);}
    double SeatY()const{return !SeatAnchor.IsZero()?SeatAnchor.Y:Type==Transit? -74.:-Width*.214;}
    FVector Mount(int I)const{return {Axle(I),(I%2?.5:-.5)*Track,0.};}
    FVector HipPoint()const{return {SeatX(),SeatY(),Hip-Rest};}
    FVector Helm()const{return HipPoint()+FVector(CabOver()?37.:43.,0,CabOver()?34.:32.);}
    FVector Eye()const{return HipPoint()+FVector(Type==Electric?4.:CabOver()?7.:-4.,0,FMath::Min(70.,Height-Hip-16.))+CameraOffset;}
    double Roller()const{return Radius*.72;}
    double DoorX()const{return Type==Transit?Length*.5-58.:Dash+8.;}
    double EntryX()const{return Type==Transit?Length*.5-99.:SeatX()+6.;}
    double Cruise()const{return Type==Transit?970.:(Heavy()?1090.:1470.);}
};
inline const FSpec& Spec(Kind ID){
    // These are tuning values for the original game designs. They are not
    // manufacturer-certified data or brands for the unbadged fleet.
    static const FSpec Models[]={
        {Electric,TEXT("Model 3"),472,185,144,287.2,87.9,34.5,159.6,56,1650,EV,Rear,445,9.,130,34,205,23,.48,99,-18,-138,22,-85,88,43,2,{42,49,58}},
        {Roadster,TEXT("Arc Roadster"),469,194,129,280,94,34,165,52,1630,Mixed,Both,465,3.28,155,32,259,27,.49,92,-49,-87,12,-64,81,35,1,{161,64,26}},
        {Town,TEXT("Borough V8"),538,199,145,291,101,34,162,58,1860,Gas,Rear,380,3.27,117,35,156,20,.54,104,-20,-156,42,-97,86,47,2,{65,56,41}},
        {Taxi,TEXT("Metro Hybrid Taxi"),488,184,145,282,99,33,159,55,1620,Mixed,Front,287,3.52,112,36,192,22,.57,101,-13,-165,30,-95,89,44,2,{25,32,35}},
        {Patrol,TEXT("Interceptor Utility"),505,201,179,302.5,87,39,170,64,2210,Gas,Both,539,3.47,142,34,194,24,.53,112,-9,-217,50,-182,107,62,3,{29,32,37}},
        {Grand,TEXT("Vantage XL"),538,206,194,307,96,41,174,70,2630,Gas,Rear,623,3.23,120,34,151,21,.52,121,-1,-234,74,-207,113,68,3,{133,82,46}},
        {Crew,TEXT("Hauler 150"),589,203,196,369,95,41,172,72,2350,Gas,Both,542,3.55,109,35,164,22,.56,136,10,-107,86,-86,121,71,2,{64,61,53}},
        {Cargo,TEXT("Courier 350"),604,206,279,375,103,37,174,72,3060,Diesel,Rear,500,3.73,98,36,142,21,.54,199,57,-276,121,-263,119,81,1,{44,49,56}},
        {BoxTruck,TEXT("City Freight"),711,236,321,380,108,41,184,78,5150,Diesel,Rear,710,4.88,78,42,120,20,.43,322,164,155,299,167,148,112,1,{64,68,72}},
        {Transit,TEXT("Crosstown 40"),1230,259,336,720,270,50,211,84,12800,Diesel,Rear,1400,5.38,66,43,116,21,.39,564,443,-585,587,-589,122,91,11,{33,65,106}},
        {Medic,TEXT("Rescue 450"),755,247,293,438,99,40,180,76,5140,Diesel,Both,910,4.30,95,36,146,22,.48,214,86,75,165,90,128,82,1,{52,66,73}},
        {Engine,TEXT("Ladder Support"),945,251,302,500,210,51,207,90,15400,Diesel,Rear,1980,5.25,70,42,111,20,.43,437,305,190,392,198,159,118,2,{30,34,36}},
        {Hybrid,TEXT("Cross Hybrid"),460,186,170,269,91,36,161,61,1695,Mixed,Both,320,3.61,111,36,184,22,.55,98,-15,-202,37,-163,100,59,2,{41,49,46}},
        {Luxe,TEXT("Regent 350"),497,187,145,287,99,34,160,56,1710,Gas,Front,361,3.33,131,33,174,23,.56,100,-23,-162,27,-108,91,43,2,{157,123,84}}
    };
    static_assert(UE_ARRAY_COUNT(Models)==Count);
    return Models[ID];
}
struct FVoice {
    UAudioComponent* Source=nullptr;
    USoundWaveProcedural* Wave=nullptr;
    double Phase=0,HornPhase=0,Sub=0,LP=0,Thump=0,Tick=0,Clunk=0,Start=0,Hiss=0,Travel=0,Impact=0;
    uint32 Seed=154987;
    TArray<float> Echo;
    int32 Cursor=0;
    double Filter=0,PreviousRPM=0,PreviousVolume=0;
};
struct FOccupant {
    USceneComponent* Base=nullptr;
    USceneComponent* Head=nullptr;
    USceneComponent* Arm[2][2]{};
    USceneComponent* Leg[2][2]{};
    USceneComponent* Hand[2]{};
    USceneComponent* Boot[2]{};
    USceneComponent* Torso=nullptr;
    USceneComponent* Belt=nullptr;
};
struct FWheel {
    USceneComponent* Pivot=nullptr;
    USceneComponent* Rotor=nullptr;
    USceneComponent* Strut=nullptr;
    double Angle=0,Omega=0,Extension=0,Slip=0,Damage=0,Load=0;
    bool Ground=false;
};
struct FRig {
    UBoxComponent* Root=nullptr;
    FSpec Configuration{};
    const FSpec* Data=nullptr;
    bool Imported=false;
    TArray<USceneComponent*> FullMesh,DistanceMesh;
    USceneComponent* ExtraLeaves[6]{};
    FVector Socket[36]{};
    double ColumnTilt=0.;
    UMaterialInstanceDynamic* Finish=nullptr;
    UMaterialInstanceDynamic* Glass=nullptr;
    TArray<UProceduralMeshComponent*> Panels,Windows,Scars;
    TSet<UProceduralMeshComponent*> Shattered;
    TArray<UBoxComponent*> Debris;
    TArray<USceneComponent*> Detail;
    USceneComponent* Doors[4]{};
    USceneComponent* Hood=nullptr;
    USceneComponent* Trunk=nullptr;
    USceneComponent* Steering=nullptr;
    USceneComponent* Pedals[2]{};
    USceneComponent* Wipers[2]{};
    USceneComponent* Needle[2]{};
    USceneComponent* Shifter=nullptr;
    UProceduralMeshComponent* Display=nullptr;
    int DisplayCode=-1;
    double DisplayDelay=0.,WheelAngle=0.,Sweep=0.;
    bool FirstPerson=false;
    FQuat WiperBasis=FQuat::Identity;
    USceneComponent* MirrorFace=nullptr;
    USceneComponent* SideFaces[2]{};
    UPointLightComponent* Dome=nullptr;
    USpotLightComponent* Head[2]{};
    UPointLightComponent* Tail[2]{};
    USceneComponent* Bumper[2]{};
    FOccupant Pilot,Passenger;
    FVector DoorHandle[4]{};
    double Boarding=0.,DoorAction=0.;
    bool BoardingOut=false;
    FWheel Tires[4];
    FVoice Audio;
    FColor Paint{};
    bool Live=false,Owned=false,Parked=false,Occupied=false,Loaded=false,Near=true;
    bool Lights=true,HighBeam=false,Brake=false,Motor=false,Hazard=false,Beacons=false,AutoWipe=true;
    bool Horn=false,HoodOpen=false,BootOpen=false,AllDoors=false,HasPassenger=false;
    bool Broken[4]{},BrokenGlass=false,Loose[2]{};
    bool Audible=false,InView=false,IsTaxi=false,ServiceStop=false;
    double Steer=0,Speed=0,Throttle=0,BrakeForce=0,RPM=0,Clutch=0,Slip=0,Ride=0;
    double Grime=0,Rain=0,HoodT=0,BootT=0,DoorT[4]{},Wipe=0;
    double HornTimer=0,Time=0,Flash=0,Rattling=0,Slow=0,LastZ=0,NextLOD=0;
    double SignalTime=0,LastEngine=0,Request=0,Retreat=0;
    double StopTime=0,ServiceDelay=0,Stall=0,Passing=0,Yield=0,Decision=0;
    FVector Waiting{},ExitPoint{},Escape{},SafeSpot{};
    int32 Gear=1,Signal=0,Height=0,OpenDoor=-1,Serial=0,LeaveSide=0;
    int32 Reserved=0,Planned=0,StoppedAt=-1,ServiceCount=0;
    int32 Platform=0,LastPlatform=0;
    float PlatformAt=0;
    FString Line;
    TArray<int32> RouteQueue;
    double Waited=0,Choice=0,TurnAge=0,DistanceDriven=0,Seen=0;
    UProceduralMeshComponent* Destination=nullptr;
    int32 LampCode=-1;
    double AnimationDebt=0.,MistClock=0.,Acoustic=1.,NextEcho=0.;
    FString DisplayedLine;
    double Personality=1.,Sight=0.,Obstacle=99999.;
    FRandomStream Random;
    FVector ToWorld(FVector Local)const{return Root->GetComponentTransform().TransformPosition(Local);}
    FVector At()const{return Root->GetComponentLocation();}
    FVector Fwd()const{return Root->GetForwardVector();}
    FVector Side()const{return Root->GetRightVector();}
    FVector Access(int SideIndex)const{return ToWorld({Data->EntryX(),(SideIndex?1.:-1.)*(Data->Width*.5+85.),0.});}
};
}
