#include "Ashfall.h"
#include "Foundry.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"

namespace RangeOptics
{
enum EFinish { Carbon, Steel, Silver, Enamel, Bronze, Emitter, Count };
constexpr int PartsPerLens=4;
const FVector Centers[]={{116.9,-9,8},{112.74,13,11},{111.16,24,5}};
const double Sizes[]={1.,.60,.40};

struct FSection
{
    TArray<FVector> Vertices, Normals;
    TArray<int32> Indices;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> Tangents;

    void Face(FVector A,FVector B,FVector C,const FVector* D=nullptr)
    {
        const FVector N=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
        const FVector U=(B-A).GetSafeNormal();
        const FVector V=FVector::CrossProduct(N,U);
        const int32 Start=Vertices.Num();
        auto Corner=[&](FVector P)
        {
            Vertices.Add(P);
            Normals.Add(N);
            UV.Emplace((U|P)*.01,(V|P)*.01);
            Tangents.Emplace(U,false);
        };
        Corner(A);
        Corner(B);
        Corner(C);
        // UE renders the clockwise side.
        Indices.Add(Start); Indices.Add(Start+2); Indices.Add(Start+1);
        if (D)
        {
            Corner(*D);
            Indices.Add(Start); Indices.Add(Start+3); Indices.Add(Start+2);
        }
    }
};

struct FShop
{
    ADrifter& Rig;
    UMaterialInstanceDynamic* Materials[Count]={};
    FSection Sections[Count];


    explicit FShop(ADrifter& Owner):Rig(Owner)
    {
        const TCHAR* Hex[]={TEXT("24252A"),TEXT("5B6067"),TEXT("ADB0AD"),TEXT("747778"),TEXT("9F6244")};
        for (int I=0;I<Emitter;++I)
        {
            auto* M=Foundry::Surface(&Rig,FLinearColor::FromSRGBColor(FColor::FromHex(Hex[I])),
                    I==Enamel?.49f:.84f,I==Silver?.22f:I==Enamel?.5f:.36f,0.f);
            M->SetScalarParameterValue(TEXT("Rig"),1);
            M->SetScalarParameterValue(TEXT("Snow"),0);
            Materials[I]=M;
        }
        Materials[Emitter]=Rig.Optic;
    }

    void Finish(USceneComponent* Parent,FVector At=FVector::ZeroVector)
    {
        auto* Part=NewObject<UProceduralMeshComponent>(&Rig);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Parent);
        Part->SetRelativeLocation(At);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetGenerateOverlapEvents(false);
        for (int I=0;I<Count;++I)
        {
            auto& S=Sections[I];
            if (S.Vertices.IsEmpty()) continue;
            Part->CreateMeshSection_LinearColor(I,S.Vertices,S.Indices,S.Normals,S.UV,{},S.Tangents,false);
            Part->SetMaterial(I,Materials[I]);
            S=FSection{};
        }
        Part->RegisterComponent();
        Rig.Optics.Add(Part);
    }

    // A chamfered cross-section, optionally tapering and with rolled ends.
    // For pipes, use a circular section of N sides and no end bevel.
    void Beam(EFinish FinishType,FVector A,FVector B,double Width,double Height,
              double Taper=1.,double Bevel=3.,int N=0)
    {
        auto& S=Sections[FinishType];
        const FVector Axis=(B-A).GetSafeNormal();
        const FQuat Basis=FMath::Abs(Axis.Z)>.985 ?
            FRotationMatrix::MakeFromXY(Axis,FVector::RightVector).ToQuat():
            FRotationMatrix::MakeFromXZ(Axis,FVector::UpVector).ToQuat();
        const FVector Y=Basis.GetAxisY(),Z=Basis.GetAxisZ();
        const double Lip=FMath::Min3(Bevel,(B-A).Size()*.16,FMath::Min(Width,Height)*Taper*.21);
        const bool Round=N>0;
        if (!Round) N=8;
        check(N<=40);
        FVector Ring[2][40];
        const int Layers=Lip>0?4:2;
        for (int L=0;L<Layers;++L)
        {
            const bool End=L>=Layers/2;
            const bool Cap=L==0 || L==Layers-1;
            const FVector Center=End ? B-Axis*(Cap?0.:Lip) : A+Axis*(Cap?0.:Lip);
            const double W=Width*(End?Taper:1.)*.5-(Cap?Lip:0.);
            const double H=Height*(End?Taper:1.)*.5-(Cap?Lip:0.);
            const double K=FMath::Min(W,H)*.43;
            const FVector2D Profile[]={{-W+K,-H},{W-K,-H},{W,-H+K},{W,H-K},
                                       {W-K,H},{-W+K,H},{-W,H-K},{-W,-H+K}};
            FVector* R=Ring[L%2];
            for (int J=0;J<N;++J)
            {
                const double T=UE_TWO_PI*J/N;
                R[J]=Round ? Center+Y*(W*FMath::Cos(T))+Z*(H*FMath::Sin(T)):
                    Center+Y*Profile[J].X+Z*Profile[J].Y;
            }
            if (L)
            {
                const FVector* P=Ring[(L-1)%2];
                for (int J=0;J<N;++J)
                {
                    const int K1=(J+1)%N;
                    S.Face(P[J],P[K1],R[K1],&R[J]);
                }
            }
            if (Cap)
            {
                for (int J=1;J<N-1;++J)
                {
                    if (End) S.Face(R[0],R[J],R[J+1]);
                    else S.Face(R[0],R[J+1],R[J]);
                }
            }
        }
    }
    void Pipe(EFinish Mat,FVector A,FVector B,double Diam,double End=1.,int N=10)
    {
        Beam(Mat,A,B,Diam,Diam,End,0.,N);
    }

    // Lathe profile in (depth, radius), from the rear of the housing to
    // its inner bore. Adjacent rings leave a glint along every cut edge.
    void Turn(EFinish Mat,double A,double R,double B,double Q,int N=80)
    {
        for (int I=0;I<N;++I)
        {
            const double T=UE_TWO_PI*I/N,U=UE_TWO_PI*(I+1)/N;
            const FVector V(0,FMath::Cos(T),FMath::Sin(T)),W(0,FMath::Cos(U),FMath::Sin(U));
            const FVector X(A,0,0),Y(B,0,0),D=Y+V*Q;
            Sections[Mat].Face(X+V*R,X+W*R,Y+W*Q,&D);
        }
    }

    void Lens(int Index)
    {
        const double Circ=Sizes[Index];
        auto* Base=Rig.Bones["Head"].Get();
        const FVector Center=Centers[Index];
        if (Index)
            Materials[Emitter]=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/M_Rangefinder.M_Rangefinder")),&Rig);
        Turn(Carbon,-17,14.7,-7.9,14.7);
        Turn(Silver,-7.9,14.7,-7.42,14.3);
        Turn(Steel,-7.42,14.3,-7.42,12.1);
        Turn(Carbon,-7.42,12.1,-3.54,12.1);
        Turn(Silver,-3.54,12.1,-3.12,11.74);
        Turn(Steel,-3.12,11.74,-3.12,10.5);
        Turn(Carbon,-3.12,10.5,-.7,10.5);
        Turn(Silver,-.7,10.5,-.42,10.21);
        Turn(Steel,-.42,10.21,-.42,8.97);
        Turn(Carbon,-.42,8.97,.84,8.97);
        Turn(Steel,.84,8.97,1.04,8.77);
        Turn(Carbon,1.04,8.77,1.04,5.73);
        Turn(Emitter,.31,5.68,.43,3.47);
        Turn(Emitter,.43,3.47,.52,.01);
        for (int J=0;J<12;++J)
        {
            const double T=UE_TWO_PI*J/12.;
            const FVector P(-7.4,13.17*FMath::Cos(T),13.17*FMath::Sin(T));
            Pipe(Carbon,P,P+FVector(.26,0,0),1.72,1,16);
            Pipe(Silver,P+FVector(.26,0,0),P+FVector(.49,0,0),1.29,1,6);
            Pipe(Carbon,P+FVector(.49,0,0),P+FVector(.52,0,0),.64,1,6);
        }
        Finish(Base,Center);
        auto* Gimbal=Rig.Optics.Last().Get();
        Gimbal->SetRelativeScale3D(FVector(Circ));

        // Knurled focusing sleeve. A second interleaved set of witness
        // marks indexes the motor against the moving aperture.
        Turn(Steel,-6.72,12.44,-4.38,12.44);
        Turn(Silver,-4.38,12.44,-4.32,12.08);
        Turn(Carbon,.84,9.21,1.68,9.21);
        Turn(Silver,1.68,9.21,1.99,8.97);
        Turn(Steel,1.99,8.97,1.99,6.16);
        Turn(Silver,1.99,6.16,1.84,6.);
        Turn(Bronze,1.84,6.,1.27,6.);
        Turn(Carbon,1.27,6.,1.19,5.46);
        Turn(Silver,1.19,5.46,.98,5.39);
        for (int J=0;J<104;++J)
        {
            const double T=UE_TWO_PI*J/104.;
            const FVector V(0,FMath::Cos(T),FMath::Sin(T));
            Pipe(Steel,V*12.48-FVector(6.98,0,0),V*12.48-FVector(4.26,0,0),.53,1,6);
            Pipe(J%13==0?Silver:Carbon,V*8.69+FVector(2,0,0),
                 V*(J%13==0?7.61:8.28)+FVector(2,0,0),.14,1,5);
            if (J%13==0)
            {
                const FVector P=V*6.97+FVector(1.96,0,0);
                Pipe(Carbon,P,P+FVector(.14,0,0),.93,1,16);
                Pipe(Silver,P+FVector(.14,0,0),P+FVector(.22,0,0),.72,1,12);
                Pipe(Carbon,P+FVector(.22,0,0),P+FVector(.24,0,0),.39,1,6);
            }
        }
        Finish(Gimbal);
        // Opposed, stepped shutter leaves slide into the gap between glass
        // and retaining ring. Their chevron seam closes through the centre.
        for (double S:{-1.,1.})
        {
            for (double Y:{-1.,1.})
            {
                const FVector A(.71,0,3.38*S-.51);
                const FVector B(.71,6.1*Y,3.38*S+.57);
                Beam(Carbon,A,B,.21,7.14,1,.035);
                Beam(Silver,{.84,0,.16*S-.51},{.84,6.1*Y,.16*S+.57},.06,.11,1,0);
                for (int J=0;J<3;++J)
                    Beam(Steel,{.84,0,S*(2.79+J*.41)-.51},{.84,6.*Y,S*(2.79+J*.41)+.57},.03,.17,1,0);
            }
            Finish(Gimbal);
        }
    }

    void Visor()
    {
        auto* HeadMesh=Rig.Bones["Head"].Get();
        HeadMesh->SetMaterialByName("Eye",Materials[Carbon]);
        Beam(Steel,{39,0,84},{98,0,45},81,11,.93,2);
        Beam(Carbon,{95,0,46},{114,0,31},72,12,.88,2);
        Beam(Silver,{109,0,28},{114,0,24},64,2,.93,.38);
        Beam(Carbon,{32,0,94},{93,0,53},31,8,1,1);
        for (double S:{-1.,1.})
        {
            Beam(Enamel,{-55,19*S,93},{31,19*S,97},35,10,.94,2);
            Beam(Enamel,{26,25*S,95},{100,23*S,46},31,11,.72,1.75);
            Beam(Steel,{95,24*S,49},{117,18*S,28},24,8,.88,1);
            Beam(Silver,{115,8*S,25},{115,33*S,26},1.1,.92,.84,.2);
            Beam(Steel,{22,63*S,53},{83,57*S,25},29,32,.73,3);
            Beam(Enamel,{67,58*S,31},{109,49*S,2},25,18,.46,3);
            Beam(Silver,{98,48*S,5},{114,39*S,-19},5,7,.61,1);
            Beam(Carbon,{39,49*S,46},{97,40*S,18},18,14,.81,1);
            for (int J=0;J<8;++J)
            {
                const FVector A(51.+5*J,48*S,49.-2.7*J);
                Beam(Silver,A,A+FVector(0,7*S,0),.94,3.,1,.12);
            }
            for (int J=0;J<5;++J)
            {
                const FVector A(57.+11*J,31*S,80.-7.2*J);
                Pipe(Carbon,A,A+FVector(2,0,2),3.8);
                Pipe(Silver,A+FVector(2,0,2),A+FVector(2.3,0,2.3),2.55,1,6);
            }
            Pipe(Carbon,{86,34*S,8},{109,34*S,5},8.,.94,18);
            Pipe(Silver,{109,34*S,5},{111,34*S,5},6.8,1,20);
            Pipe(Carbon,{111,34*S,5},{112,34*S,5},5.56,1,18);
            Pipe(Steel,{112,34*S,5},{112.61,34*S,5},3.88,1,6);
        }
        for (int J=0;J<14;++J)
        {
            const FVector Bridge(40.+3.69*J,0,97.-2.51*J);
            Beam(Steel,Bridge-FVector(0,14,0),Bridge+FVector(0,14,0),2,1.55,1.,.3);
        }
        for (int J=-5;J<=5;++J)
            Pipe(Silver,{38,2.6*J,99},{91,2.6*J,63},.58,1,6);
        Finish(HeadMesh);
    }
};
}

void ADrifter::BuildOptics()
{
    if (!Optics.IsEmpty()) return;
    RangeOptics::FShop Shop(*this);
    for (int I=0;I<3;++I) Shop.Lens(I);
    Shop.Visor();
    PoseOptics(0,1);
}

void ADrifter::PoseOptics(float Dt,float Power)
{
    if (Optics.Num()<12) return;
    const bool Portrait=Field->Automated && Field->DemoTime>98;
    const double T=Portrait ? Field->DemoTime : Field->Clock;
    const double Sleep=Portrait ? FMath::SmoothStep(103.70,104.03,T)*(1.-FMath::SmoothStep(104.33,104.65,T)):0.;
    const double Span=T*1.83;
    const double Cycle=FMath::FloorToDouble(Span);
    const double Phase=FMath::SmoothStep(.03,.27,Span-Cycle);
    // Independent small, rapid changes of gaze followed by a longer hold.
    const double Scan=FMath::Lerp(FMath::Sin(Cycle*9.21),FMath::Sin((Cycle+1.)*9.21),Phase);
    const double Tilt=FMath::Lerp(FMath::Cos(Cycle*4.73),FMath::Cos((Cycle+1.)*4.73),Phase);
    for (int I=0;I<3;++I)
    {
        const int Start=I*RangeOptics::PartsPerLens;
        auto* Gimbal=Optics[Start].Get();
        const double S=RangeOptics::Sizes[I];
        const double Gain=(Portrait?.34:1.)*(1.-Sleep);
        Gimbal->SetRelativeLocationAndRotation(RangeOptics::Centers[I]+FVector((.62+.28*Scan-.17*Sleep)*S,0,0),
                    FRotator(2.3*Tilt*Gain,3.1*Scan*Gain,0));
        Optics[Start+1]->SetRelativeRotation(FRotator(0,0,(I==1?-1.:1.)*(11*Scan+73*Sleep+6*Kick)));
        const double Gap=(1.-Sleep)*(5.37+.23*Tilt-.51*Kick);
        Optics[Start+2]->SetRelativeLocation({0,0,-Gap});
        Optics[Start+3]->SetRelativeLocation({0,0,Gap});
        const FVector Fold(1.,1.,1.-Gap*.154);
        Optics[Start+2]->SetRelativeScale3D(Fold);
        Optics[Start+3]->SetRelativeScale3D(Fold);
        if (auto* Glass=Cast<UMaterialInstanceDynamic>(Gimbal->GetMaterial(RangeOptics::Emitter)))
        {
            const FVector Focus=Gimbal->GetComponentTransform().TransformPosition({.49,0,0});
            Glass->SetVectorParameterValue(TEXT("Lens"),FLinearColor(Focus.X,Focus.Y,Focus.Z,1));
            Glass->SetScalarParameterValue(TEXT("Glow"),Power*(I==0 ? 1.f : I==1 ? .062f : .037f));
        }
    }
}
