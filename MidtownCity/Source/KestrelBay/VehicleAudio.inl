// Generate short mono buffers on the game thread for the nearest emitters.
// Lifetime and spatialization are owned by the vehicle's audio component.
namespace Motor {
static void Silence(FRig& R){
    auto& A=R.Audio;
    if(A.Source&&R.Audible){
        A.Source->Stop();A.Wave->ResetAudio();
        R.Audible=false;A.PreviousVolume=0.;
    }
}
static void Synthesize(FRig& R,FVector Listener,FVector ListenerV,bool Interior,bool Wet,double Gain){
    static constexpr int Rate=24000;
    auto& A=R.Audio;
    const auto& D=*R.Data;
    if(!A.Source){
        A.Source=NewObject<UAudioComponent>(R.Root->GetOwner());
        A.Source->SetupAttachment(R.Root);
        A.Source->SetRelativeLocation({D.Axle(0)*.46,0.,15.});
        A.Source->bAutoActivate=false;
        A.Source->bAllowSpatialization=true;
        A.Source->bOverrideAttenuation=true;
        auto& Att=A.Source->AttenuationOverrides;
        Att.bAttenuate=true;Att.bSpatialize=true;Att.AttenuationShapeExtents={320.,0.,0.};
        Att.FalloffDistance=D.Heavy()?6100.f:4800.f;
        Att.bEnableOcclusion=true;Att.OcclusionTraceChannel=ECC_Visibility;
        Att.OcclusionVolumeAttenuation=.39f;
        Att.OcclusionLowPassFilterFrequency=1450.f;Att.OcclusionInterpolationTime=.19f;
        Att.bEnableReverbSend=true;
        A.Wave=NewObject<USoundWaveProcedural>(A.Source);
        A.Wave->SetSampleRate(Rate);A.Wave->NumChannels=1;A.Wave->Duration=INDEFINITELY_LOOPING_DURATION;
        A.Wave->bLooping=false;
        A.Source->SetSound(A.Wave);A.Source->RegisterComponent();
        A.Seed^=R.Serial*77497;
    }
    const int Frames=FMath::Clamp(2600-A.Wave->GetAvailableAudioByteCount()/2,0,2600);
    // Stop() can leave a partially consumed buffer queued until the audio
    // thread catches up. Always restart a newly audible voice in that case.
    if(Frames<272){
        if(!R.Audible||!A.Source->IsPlaying()){A.Source->Play();R.Audible=true;}
        return;
    }
    const double V=FMath::Abs(R.Speed);
    const double Pitch=Interior?1.:FMath::Clamp(1.+((R.Root->GetPhysicsLinearVelocity()-ListenerV)|(Listener-R.At()).GetSafeNormal())/34200.,.83,1.19);
    const double Rev=FMath::Max(0.,R.RPM),Load=FMath::Abs(R.Throttle),Fast=FMath::Clamp(V/4810.,0.,1.);
    const double Mix=D.Plant==EV?1.:D.Plant==Mixed?FMath::Clamp(1.2-Rev/2100.,0.,1.):0.;
    const double Fire=D.Type==Grand||D.Type==Town||D.Type==Crew?4.:D.Plant==Diesel||D.Type==Luxe?3.:2.;
    const double HornHz=(D.Heavy()?218.:D.Plant==EV?435.:366.)+double(R.Serial%6)*6.;
    double Level=Gain*(Interior?.81:1.);
    TArray<int16,TInlineAllocator<2600>> Samples;Samples.SetNumUninitialized(Frames);
    for(int J=0;J<Frames;J++){
        double F=double(J+1)/Frames;
        double RPM=FMath::Lerp(A.PreviousRPM,Rev,F);
        const double Hz=FMath::Max(22.,RPM*Fire/60.);
        A.Phase+=Hz*Pitch/Rate;A.Phase-=FMath::FloorToDouble(A.Phase);
        A.Sub+=(217.+V*.38)*Pitch/Rate;A.Sub-=FMath::FloorToDouble(A.Sub);
        A.HornPhase+=Pitch/Rate;
        A.Seed=A.Seed*1664525u+1013904223u;
        double Noise=(double(A.Seed>>9)/4194304.-1.);
        A.Filter+=(Noise-A.Filter)*.04;
        const double Wave=A.Phase*2.*UE_PI;
        double Body=FMath::Sin(Wave)+.43*FMath::Sin(2.*Wave+.33)+.24*FMath::Sin(3.*Wave)+.11*FMath::Sin(6.*Wave);
        double MotorTone=FMath::Sin(A.Sub*2.*UE_PI)+.27*FMath::Sin(A.Sub*4.*UE_PI);
        double Out=(1.-Mix)*(Body*(.061+.086*Load)+(D.Plant==Diesel?.083:.032)*A.Filter*(1.+Load))*FMath::Min(1.,RPM/600.);
        if(R.Motor)Out+=Mix*MotorTone*(.007+.035*Load+.012*Fast)*FMath::Min(1.,(V+100.)/480.);
        Out+=A.Filter*(Wet?.47:.27)*FMath::Sqrt(Fast)+Noise*(Wet?.035:.012)*Fast;
        Out+=R.Slip*.024*(Noise+FMath::Sin(Wave*4.));
        if(Interior)Out+=A.Filter*.39*Fast*Fast;
        if(R.Horn||R.HornTimer>0.)Out+=.151*(FMath::Sin(A.HornPhase*2.*UE_PI*HornHz)+.76*FMath::Sin(A.HornPhase*2.*UE_PI*HornHz*1.212));
        if(D.Service()&&R.Beacons&&R.Motor){
            double Sweep=FMath::Sin(A.HornPhase*4.);
            Out+=.128*FMath::Sin(2.*UE_PI*902.*A.HornPhase+440.*Sweep);
        }
        Out+=A.Thump*(A.Filter*.89+.145*FMath::Sin(A.HornPhase*403.));
        Out+=A.Start*(.095*FMath::Sin(A.HornPhase*(Mix>.5?3900.:731.))+A.Filter*.19);
        Out+=A.Tick*Noise*(Interior?.16:.036)+A.Clunk*(.136*Noise+.61*A.Filter);
        Out+=A.Impact*(.56*Noise+.96*A.Filter+.15*FMath::Sin(A.HornPhase*365.));
        Out+=A.Hiss*Noise*.062;
        A.Thump*=.99865;A.Start*=.99963;A.Tick*=.986;A.Clunk*=.9973;A.Impact*=.99916;A.Hiss*=.99976;
        // Interior damping plus two short city-wall returns.
        A.LP+=(Out-A.LP)*(Interior?.24:.72);
        if(A.Echo.Num()==0)A.Echo.SetNumZeroed(4096);
        const double Echo=A.Echo[(A.Cursor+4096-1351)&4095]*.14+A.Echo[(A.Cursor+4096-2971)&4095]*.072;
        A.Echo[A.Cursor]=float(A.LP+Echo);A.Cursor=(A.Cursor+1)&4095;
        Samples[J]=int16(FMath::Clamp((A.LP+Echo)*FMath::Lerp(A.PreviousVolume,Level,F),-.94,.94)*32767.);
    }
    A.PreviousVolume=Level;A.PreviousRPM=Rev;
    A.Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),Frames*sizeof(int16));
    if(!R.Audible||!A.Source->IsPlaying()){A.Source->Play();R.Audible=true;}
}
}
