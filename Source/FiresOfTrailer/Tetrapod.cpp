#include "Ashfall.h"
#include "Barrage.h"
#include "Foundry.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

// Four-point heavy frame. All geometry is in joint-local centimetres. Mesh
// sections are built when equipping the frame, never during animation.
namespace Walker
{
constexpr double UpperLength=307.;
constexpr double LowerLength=342.;
enum EJoint : int32 { Carriage, Yoke, Boom, Launcher, Shoulder, Gun, Grapple, LegBase };
constexpr int32 RamBase=LegBase+12;
constexpr int32 JointCount=RamBase+4;
enum EFinish { Carbon, Iron, Nickel, Paint, Ochre, Optic, Thrust, Barrel, Count };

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
        const bool Hostile=Rig.Field && Rig.Field->Pilot!=&Rig;
        const TCHAR* Tint[]={TEXT("12161A"),TEXT("393D44"),TEXT("80868A"),
             Hostile?TEXT("8F3824"):TEXT("95958B"),TEXT("CD8332"),TEXT("FF0C04"),
             Hostile?TEXT("FF6614"):TEXT("A1D9FF"),TEXT("BD3412")};
        for (int32 I=0;I<Count;++I)
        {
            const float Metal=I==Nickel?.91f:I==Paint?.29f:.65f;
            const float Rough=I==Nickel?.3f:I==Paint?.54f:.42f;
            auto* M=Foundry::Surface(&Rig,FLinearColor::FromSRGBColor(FColor::FromHex(Tint[I])),
                                      Metal,Rough,I==Optic?21.f:I==Thrust?2.f:0.f);
            M->SetScalarParameterValue(TEXT("Rig"),1);
            M->SetScalarParameterValue(TEXT("Snow"),0);
            Materials[I]=M;
        }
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
        Rig.Struts.Add(Part);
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
        check(N<=20);
        FVector Ring[2][20];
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
    void Hose(FVector A,FVector Control,FVector B,double D)
    {
        FVector P=A;
        for (int I=1;I<=8;++I)
        {
            const double T=I/8.;
            const FVector Q=A*FMath::Square(1.-T)+Control*(2.*T*(1.-T))+B*T*T;
            Pipe(I==1 || I==8 ? Nickel : Carbon,P,Q,D,1.,7);
            P=Q;
        }
    }
    void Bearing(FVector P,double Diameter,double Width)
    {
        const FVector Axis(0.,Width*.5,0.);
        Pipe(Carbon,P-Axis,P+Axis,Diameter,1.,16);
        for (const double S : {-1.,1.})
        {
            const FVector End=P+Axis*S,N(0,S,0);
            Pipe(Nickel,End,End+N*5.,Diameter*.86,.91,16);
            Pipe(Iron,End+N*5.,End+N*9.,Diameter*.7,1.,16);
            Pipe(Carbon,End+N*9.,End+N*14.,Diameter*.42,1.,8);
            Pipe(Nickel,End+N*14.,End+N*16.,Diameter*.24,1.,6);
            for (int J=0;J<6;++J)
            {
                const double T=UE_TWO_PI*J/6.;
                const FVector Bolt=End+N*8.+FVector(FMath::Cos(T),0,FMath::Sin(T))*Diameter*.283;
                Pipe(Nickel,Bolt,Bolt+N*3.,7.,1.,6);
            }
        }
    }
    void Damper(FVector A,FVector B,double D)
    {
        auto Along=[&](double T){ return FMath::Lerp(A,B,T); };
        Pipe(Nickel,A,B,D*.6);
        Pipe(Carbon,A,Along(.65),D);
        for (double T:{.05,.17,.56,.62,.93})
            Pipe(T==.56 ? Ochre : Iron,Along(T),Along(T+.042),D*1.2);
    }
    void Nozzle(FVector P,FVector Axis,double Size)
    {
        const FVector D=Axis.GetSafeNormal()*Size;
        Pipe(Iron,P-D*.81,P,Size*.82,1.18,16);
        Pipe(Nickel,P-D*.18,P+D*.04,Size,1.,16);
        Pipe(Carbon,P+D*.04,P+D*.08,Size*.95,1.,16);
        Pipe(Thrust,P+D*.08,P+D*.12,Size*.78,1.,16);
        Pipe(Iron,P+D*.12,P+D*.15,Size*.61,1.,16);
        Pipe(Thrust,P+D*.15,P+D*.18,Size*.38,1.,12);
        const FQuat Basis=FRotationMatrix::MakeFromX(D).ToQuat();
        for (int I=0;I<10;++I)
        {
            const double T=UE_TWO_PI*I/10.;
            const FVector R=Basis.RotateVector(FVector(0,FMath::Cos(T),FMath::Sin(T)))*Size;
            Beam(Iron,P+R*.43-D*.41,P+R*.52+D*.24,Size*.13,Size*.13,.72,0);
        }
    }

    void Hull()
    {
        // Wide slew ring with a central lift fan and four shock-mounted
        // bearing housings. The hull rotates independently of the gun yoke.
        Pipe(Iron,{0,0,-111},{0,0,31},368,.93,16);
        Pipe(Carbon,{0,0,27},{0,0,52},295,1.,18);
        Pipe(Nickel,{0,0,51},{0,0,61},301,1.,18);
        Pipe(Iron,{0,0,59},{0,0,93},250,.73,16);
        Nozzle({0,0,-128},{0,0,-1},198);
        for (double S : {-1.,1.})
        {
            Beam(Iron,{-194,111*S,-46},{194,111*S,-46},157,99,1,11);
            Beam(Paint,{-135,123*S,4},{173,123*S,4},147,41,.95,5);
            Beam(Carbon,{-95,186*S,-34},{89,186*S,-34},32,72);
            for (int J=0;J<6;++J)
                Beam(Nickel,{-77.+28*J,196*S,-55},{-66.+28*J,196*S,-8},14,7,1.,0);
            for (double F : {-1.,1.})
            {
                Beam(Iron,{72*F,83*S,-29},{161*F,147*S,-41},163,131,.91,9);
                Beam(Paint,{51*F,75*S,41},{189*F,165*S,18},107,28,.62,4);
                Hose({108*F,75*S,-83},{260*F,77*S,-159},{177*F,173*S,-36},14);
            }
            Pipe(Iron,{-182,63*S,-33},{-215,63*S,-33},85);
            Nozzle({-218,63*S,-33},{-1,0,-.26},85);
        }
        Beam(Carbon,{109,0,-46},{232,0,-46},132,68,.86);
        for (double S : {-1.,1.})
        {
            Pipe(Optic,{231,28*S,-46},{237,28*S,-46},13);
            Hose({-106,136*S,-66},{-248,217*S,-226},{63,138*S,-78},11);
        }
        Finish(Rig.Bones["Hip"]);
    }

    void Body()
    {
        // Angular pilot cell flanked by a paired turbine bank. The original
        // rangefinder head and close-combat claw remain mounted on this cell.
        Beam(Carbon,{0,0,0},{0,0,258},192,201,.93,9);
        Beam(Iron,{-123,0,164},{129,0,176},273,195,.87,14);
        Beam(Paint,{7,0,244},{198,0,152},149,83,.55,7);
        Beam(Carbon,{108,0,159},{224,0,114},131,79,.58,9);
        Pipe(Nickel,{214,0,119},{228,0,119},39);
        Pipe(Carbon,{228,0,119},{236,0,119},31);
        Pipe(Optic,{236,0,119},{240,0,119},17);
        for (double S:{-1.,1.})
        {
            Beam(Paint,{-75,106*S,204},{157,112*S,151},111,134,.75,9);
            Beam(Iron,{54,86*S,220},{199,78*S,106},76,68,.63,7);
            Beam(Iron,{-63,140*S,198},{-202,112*S,124},144,147,1.,9);
            Beam(Paint,{-66,117*S,253},{-205,119*S,216},126,64,.84,5);
            Nozzle({-256,102*S,128},{-1,0,-.21},117);
            for (int I=0;I<6;++I)
                Beam(Iron,{-207,76*S,191.+10*I},{-207,159*S,191.+10*I},9,5,1.,0);
            Pipe(Iron,{-165,59*S,125},{-152,69*S,281},47);
            Pipe(Nickel,{-152,69*S,264},{-151,69*S,277},53);
            Hose({-145,162*S,207},{-232,214*S,283},{-161,113*S,271},12);
            Hose({-203,127*S,97},{-184,205*S,-32},{-83,106*S,75},11);
            Damper({-45,123*S,33},{109,130*S,156},22);
            Beam(Iron,{51,40*S,253},{127,43*S,221},23,23,1,2);
            for (int I=0;I<4;++I)
                Beam(Nickel,{128.+11*I,127*S,171.-9*I},{131.+11*I,90*S,176.-9*I},7,7,1.,0);
        }
        Beam(Iron,{-79,0,185},{-192,0,229},79,161,.64,8);
        for (int I=0;I<7;++I)
            Beam(Nickel,{-195,-27,189.+12*I},{-195,27,189.+12*I},9,6,1,0);
        Beam(Optic,{-206,-18,171},{-206,18,171},8,8,1.,0);
        Finish(Rig.Bones["Torso"]);
    }

    void Ordnance()
    {
        // Bell crank and cantilever launcher reaching above the left shoulder.
        Bearing({0,0,0},97,100);
        Beam(Carbon,{0,0,0},{-141,-177,162},83,76);
        Beam(Iron,{-20,-12,19},{-150,-164,159},87,48,.7,6);
        Beam(Paint,{-72,-72,88},{-134,-154,168},85,46,.72,4);
        Damper({18,-53,-10},{-113,-202,145},23);
        Hose({-27,21,-16},{-233,-104,-24},{-139,-188,182},15);
        Hose({-33,15,-27},{-226,-109,-47},{-162,-198,164},9);
        Bearing({-147,-184,172},79,104);
        Beam(Iron,{-147,-184,166},{-121,-205,239},68,62);
        Finish(Rig.Bones["Torso"],{-48,-122,208});

        Bearing({0,0,0},86,158);
        Beam(Carbon,{-107,0,59},{298,0,59},175,124,.97,13);
        Beam(Iron,{-91,0,113},{248,0,134},164,55,.95,7);
        for (double S:{-1.,1.})
        {
            Beam(Paint,{-98,68*S,114},{231,78*S,137},51,47,.65,5);
            Beam(Iron,{-63,84*S,55},{284,81*S,64},18,85,1,2);
            Beam(Nickel,{19,96*S,40},{213,96*S,46},9,12,1.,0);
            Beam(Ochre,{29,96*S,89},{97,96*S,91},8,9,1.,0);
            for (int J=0;J<5;++J)
                Beam(Carbon,{170.+19*J,99*S,25},{178.+19*J,99*S,85},10,9,1.,0);
            for (double H:{29.,88.})
            {
                Pipe(Nickel,{280,43*S,H},{310,43*S,H},56);
                Pipe(Carbon,{310,43*S,H},{315,43*S,H},49);
                Pipe(Ochre,{315,43*S,H},{327,43*S,H},35,.37);
                Pipe(Iron,{-87,42*S,H},{-128,42*S,H},52);
                Pipe(Carbon,{-128,42*S,H},{-133,42*S,H},41);
            }
        }
        Beam(Optic,{-122,-22,119},{-122,22,119},13,7,1.,0);
        Finish(Rig.Struts[Boom],{-121,-205,238});

        Bearing({0,0,0},121,177);
        Beam(Iron,{0,0,27},{46,52,-131},111,118,.77,9);
        Beam(Paint,{-84,26,98},{125,57,54},154,97,.81,12);
        Beam(Carbon,{0,98,67},{123,106,15},33,81,.84);
        for (int J=0;J<3;++J)
            Beam(Nickel,{61.+17*J,125,27},{65.+17*J,125,64},9,9,1.,0);
        Pipe(Nickel,{42,8,-119},{42,114,-119},49);
        Damper({-62,54,16},{43,67,-138},24);
        Hose({-74,14,23},{-140,88,-106},{45,45,-122},15);
        Finish(Rig.Bones["ArmR"]);

        // A long asymmetric accelerator with a vented muzzle brake.
        Bearing({0,0,0},103,166);
        Beam(Carbon,{-164,64,0},{263,64,-31},162,171,.87,13);
        Beam(Paint,{-121,75,69},{207,75,40},164,86,.82,8);
        Beam(Iron,{-132,63,-54},{284,63,-85},151,77,.72,7);
        Beam(Carbon,{-194,72,1},{-94,72,1},130,142,1.,10);
        for (int J=0;J<7;++J)
            Beam(Nickel,{-198,23,-41.+14*J},{-198,121,-41.+14*J},10,5,1.,0);
        for (double S:{-1.,1.})
        {
            const double Y=65+74*S;
            Beam(Iron,{-71,Y,8},{259,Y,-22},32,114,.91,7);
            for (int J=0;J<7;++J)
            {
                Beam(Nickel,{44.+23*J,Y+15*S,-48},{68.+23*J,Y+15*S,25},11,8,1.,1);
                Beam(Barrel,{49.+23*J,Y+17*S,-37},{67.+23*J,Y+17*S,14},5,5,1.,0);
            }
            Pipe(Iron,{212,Y,-42},{303,Y-18*S,-42},47);
            Pipe(Nickel,{300,Y-18*S,-42},{534,Y-18*S,-42},19);
            Hose({-128,Y,-34},{-71,Y+42*S,-203},{125,Y,-83},14);
        }
        auto Sleeve=[&](EFinish Mat,double A,double B,double D)
        {
            Pipe(Mat,{A,64,-43},{B,64,-43},D,1.,16);
        };
        Sleeve(Iron,198,332,128);
        Sleeve(Carbon,331,589,78);
        for (int J=0;J<5;++J)
        {
            Sleeve(Nickel,326+23*J,334+23*J,94);
            Sleeve(Barrel,334+23*J,340+23*J,86);
        }
        Sleeve(Paint,451,523,93);
        Sleeve(Ochre,521,533,94);
        Beam(Iron,{554,64,-43},{693,64,-43},138,113,.74,7);
        for (double S:{-1.,1.})
            for (int I=0;I<4;++I)
                Beam(Carbon,{569.+27*I,64+63*S,-13},{558.+27*I,64+63*S,-71},15,14,1,1);
        Sleeve(Nickel,689,707,76);
        Sleeve(Barrel,707,711,64);
        Sleeve(Carbon,711,713,51);
        Finish(Rig.Bones["ForeR"]);

        Bearing({0,0,0},100,136);
        Beam(Iron,{-3,-10,0},{35,-24,-136},77,78);
        Damper({-54,-49,12},{13,-61,-119},22);
        Beam(Paint,{19,-46,6},{67,-74,-89},79,74,.86);
        Hose({-29,-37,15},{-110,-134,-81},{42,-68,-119},9);
        Finish(Rig.Bones["ArmL"]);
    }

    void Leg(int32 Index)
    {
        const double F=Index<2 ? 1. : -1.;
        const double S=Index%2 ? 1. : -1.;
        // The upper truss and ankle link both run down local X. Local Y is
        // the hinge axis. This also lets us route the hoses inside each link.
        Bearing({0,0,0},118,124);
        Beam(Carbon,{0,0,1},{307,0,0},114,73,.62,7);
        Beam(Iron,{15,0,25},{136,0,36},115,57,.85,6);
        Beam(Paint,{30,0,49},{194,0,37},113,23,.59,4);
        for (double T:{-1.,1.})
        {
            Damper({34,51*T,-18},{279,38*T,-4},23);
            Hose({69,48*T,33},{221,87*T,57},{270,37*T,14},11);
            Beam(Iron,{122,25*T,23},{290,27*T,17},16,37,.91,2);
        }
        Beam(Nickel,{155,0,19},{256,0,15},17,15,1.,0.);
        Beam(Iron,{201,0,-22},{275,0,-8},108,47,1.2,6);
        Beam(Paint,{200,0,31},{365,0,72},120,48,1.22,8);
        Beam(Iron,{277,0,65},{381,0,87},77,42,.76,6);
        Beam(Ochre,{297,0,86},{319,0,90},79,11,.95,1);
        Finish(Rig.Struts[Carriage],{150*F,139*S,-39});

        Bearing({0,0,0},118,164);
        Beam(Carbon,{-14,0,0},{341,0,0},85,74,.62,7);
        for (double T:{-1.,1.})
        {
            Beam(Iron,{3,59*T,4},{165,43*T,4},34,89,.68,4);
            Damper({109,38*T,-8},{318,29*T,0},25);
            Hose({19,51*T,-23},{109,79*T,-69},{231,33*T,-14},12);
            Beam(Paint,{-45,56*T,38},{101,72*T,64},48,79,.86,7);
            Beam(Carbon,{17,84*T,47},{81,94*T,62},8,37,1.,2);
            for (int J=0;J<4;++J)
                Beam(Nickel,{22.+14*J,90*T,40.+4*J},{29.+14*J,96*T,68.+4*J},7,6,1,0);
        }
        Beam(Iron,{-72,0,40},{126,0,58},136,111,.8,10);
        Beam(Paint,{-96,0,78},{61,0,97},133,43,.82,6);
        Beam(Paint,{61,0,90},{195,0,33},105,51,.65,7);
        Beam(Carbon,{-36,0,104},{31,0,113},60,11,1,1);
        Beam(Optic,{-17,0,111},{-8,0,112},47,4,1,0);
        Beam(Ochre,{74,0,111},{87,0,106},93,6,1,1);
        Beam(Carbon,{-4,0,-34},{96,0,-82},101,77,.88,5);
        Nozzle({126,0,-104},{1,0,-.23},92);
        Beam(Iron,{221,0,15},{315,0,20},89,68,1.03,6);
        Beam(Paint,{224,0,47},{329,0,49},94,27,.77,4);
        Beam(Ochre,{247,0,60},{263,0,61},91,6,1,1);
        Finish(Rig.Struts[LegBase+3*Index],{UpperLength,0,0});

        Bearing({0,0,0},75,107);
        Beam(Iron,{-69,0,-20},{64,0,-29},113,53,.87,6);
        Pipe(Carbon,{0,0,-55},{0,0,-35},108);
        Beam(Carbon,{-91,0,-48},{51,0,-48},103,20,1.,3);
        Beam(Paint,{-59,0,14},{37,0,2},86,39,.82,5);
        Damper({-78,0,-31},{-26,0,19},24);
        for (double T:{-1.,1.})
        {
            Beam(Carbon,{24,24*T,-38},{138,56*T,-47},51,21,.77,3);
            Beam(Iron,{30,27*T,-8},{129,57*T,-41},53,49,.49,3);
            Beam(Nickel,{106,51*T,-31},{149,59*T,-49},35,19,.52,2);
            Beam(Paint,{-15,47*T,8},{67,49*T,-18},22,25,.91,2);
        }
        Finish(Rig.Struts[LegBase+3*Index+1],{LowerLength,0,0});
    }
};

void Stock(ADrifter& Rig,bool Visible)
{
    for (const FName Key: {FName("Hip"),FName("Torso"),FName("ArmL"),FName("ArmR"),FName("ForeR")})
        Rig.Bones[Key]->SetVisibility(Visible,false);
    Rig.Bones["ThighL"]->SetVisibility(Visible,true);
    Rig.Bones["ThighR"]->SetVisibility(Visible,true);
}

void Remove(ADrifter& Rig)
{
    for (int32 I=Rig.Struts.Num()-1;I>=0;--I) Rig.Struts[I]->DestroyComponent();
    Rig.Struts.Reset();
    Stock(Rig,true);
    Rig.Motion.Initialized=false;
    for (auto& Contact:Rig.Motion.Feet) Contact=FDrifterFoot{};
}

void Assemble(ADrifter& Rig)
{
    Stock(Rig,false);
    Rig.Crawl=Rig.FloatMode=0;
    FShop Shop(Rig);
    Shop.Hull();
    Shop.Body();
    Shop.Ordnance();
    for (int32 I=0;I<4;++I)
    {
        Rig.Pads[I]=FDrifterFoot{};
        Shop.Leg(I);
    }
    for (int32 I=0;I<4;++I)
    {
        Shop.Damper({0,0,0},{100,0,0},18);
        Shop.Finish(Rig.GetRootComponent());
    }
    Rig.PoseStruts(0);
}
}

void ADrifter::PoseStruts(float Dt)
{
    if (Struts.Num()!=Walker::JointCount) return;
    const bool Alive=HP>0;
    const float Fallen=Alive ? 0.f : FMath::SmoothStep(.09f,.86f,Collapse);
    const float Haste=FMath::SmoothStep(1720.f,2370.f,float(Motion.Momentum.Size2D()));
    const float FloatTarget=Alive ? (Boost || !Ground ? 1.f : Haste) : 0.f;
    FloatMode=FMath::FInterpTo(FloatMode,FloatTarget,Dt,FloatTarget>FloatMode ? 13.f : 17.f);
    const float Speed=Alive ? float(Motion.Momentum.Size2D()) : 0.f;
    const float TurnSpeed=Alive ? FMath::Abs(Pivot)*1560.f : 0.f;
    const float Pace=FMath::Clamp((Speed+TurnSpeed)/650.f,0.f,1.f);
    const float Frequency=FMath::Clamp((Speed+TurnSpeed)/700.f+.54f,1.09f,3.38f);
    const float Earlier=Crawl;
    Crawl=FMath::Fmod(Crawl+Dt*Frequency,1.f);
    const FVector Origin=GetActorLocation();
    const FQuat Facing=GetActorQuat();
    const FVector Up=FVector::UpVector;
    const FVector Direction=Motion.Momentum.GetSafeNormal2D();
    const FVector Backwash=-Direction;
    const float StrikeAge=.8f-Knee;
    const float Cock=FMath::SmoothStep(.02f,.14f,StrikeAge)*(1.f-FMath::SmoothStep(.16f,.26f,StrikeAge));
    const float Strike=FMath::SmoothStep(.145f,.284f,StrikeAge)*(1.f-FMath::SmoothStep(.32f,.59f,StrikeAge));
    const float Crush=Alive ? FMath::Square(Kick) : 0;
    const float Lift=FMath::Max(FloatMode,FMath::SmoothStep(.055f,.135f,.46f-Evade)*
                                            (1.f-FMath::SmoothStep(.20f,.35f,.46f-Evade)));
    const float Spread=39*Brace+33*Landing+58*Capacitor;
    const float Steps[]={.0f,.5f,.596f,.096f};
    for (int32 I=0;I<4;++I)
    {
        const int32 Index=Walker::LegBase+I*3;
        auto* Upper=Struts[Index].Get();
        auto* Lower=Struts[Index+1].Get();
        auto* Shoe=Struts[Index+2].Get();
        auto& Contact=Pads[I];
        const double F=I<2 ? 1. : -1.;
        const double S=I%2 ? 1. : -1.;
        const FVector Radial=Facing.RotateVector(FVector(.75*F,.69*S,0).GetSafeNormal());
        const FVector Tangent=FVector::CrossProduct(Up,Radial);
        const float Heading=float(Radial.Rotation().Yaw);
        const FVector Rest=Origin+Facing.RotateVector({F*426.,S*409.,-397.})+Radial*Spread;
        const bool Flying=FloatTarget>.6f || Lift>.62f || !Alive;
        const bool Snap=!Motion.Initialized || Contact.Duration==0 || Flying ||
                         FVector::DistSquared(Contact.Plant,Rest)>FMath::Square(860.);
        const double Error=FVector::Dist2D(Rest,Contact.Plant);
        const float Phase=FMath::Fmod(Crawl+Steps[I],1.f);
        const float Prior=FMath::Fmod(Earlier+Steps[I],1.f);
        const bool Due=Phase<Prior && (Pace>.12f || Error>45.);
        Contact.Age+=Dt;
        if (!Snap && Contact.Planted && Contact.Age>.05f && (Due || Error>275. ||
            FMath::Abs(FMath::FindDeltaAngleDegrees(Contact.Yaw,Heading))>28.f))
        {
            Contact.Takeoff=Contact.Plant;
            Contact.TakeoffYaw=Contact.Yaw;
            Contact.Swing=0;
            Contact.Planted=false;
            Contact.Duration=FMath::Min(.266f,.49f/Frequency);
        }
        double Arch=0.,Rock=0.;
        if (Snap || !Contact.Planted)
        {
            Contact.Swing=Snap ? 1.f : FMath::Min(1.f,Contact.Swing+Dt/Contact.Duration);
            const float T=Contact.Swing;
            const float Alpha=FMath::SmoothStep(0.f,1.f,T);
            const double Lead=Contact.Duration*(1.49-T);
            const FVector Ahead=(Motion.Momentum+Tangent*Pivot*1900.).GetClampedToMaxSize(2060.);
            FVector Dest=Rest;
            if (!Snap) Dest+=(Ahead*Lead).GetClampedToMaxSize(264.);
            FVector Normal=Up;
            FHitResult Surface;
            if (!Flying && GetWorld()->LineTraceSingleByObjectType(Surface,Dest+Up*239.,
                Dest-Up*253.,FCollisionObjectQueryParams(ECC_WorldStatic)) && Surface.ImpactNormal.Z>.58)
            {
                Normal=Surface.ImpactNormal;
                Dest.Z=Surface.ImpactPoint.Z+58.;
            }
            Contact.Normal=FMath::Lerp(Contact.Normal,Normal,Alpha).GetSafeNormal();
            Contact.Plant=Snap ? Dest : FMath::Lerp(Contact.Takeoff,Dest,Alpha);
            Contact.Yaw=Snap ? Heading : Contact.TakeoffYaw+
                            FMath::FindDeltaAngleDegrees(Contact.TakeoffYaw,Heading)*Alpha;
            if (T>=1)
            {
                Contact.Planted=true;
                Contact.Age=0;
                Contact.Duration=.22f;
                if (!Snap && Ground && Lift<.22f && Pace>.15f)
                {
                    Field->FX->Step(Dest-Up*57.);
                    Motion.RaiseRate-=32+47*Pace;
                    Shake=FMath::Max(Shake,.05f+.105f*Pace);
                }
            }
            else
            {
                Arch=FMath::Sin(PI*T)*(48.+45*Pace);
                Rock=-FMath::Sin(UE_TWO_PI*T)*(7.+16*Pace);
            }
        }
        FVector Goal=Contact.Plant+Up*Arch;
        FVector SurfaceNormal=FMath::Lerp(Contact.Normal,Up,double(Lift)).GetSafeNormal();
        double FootYaw=Contact.Yaw;
        if (Alive)
        {
            // Transition to swept skids as the pressure jets take the load.
            const FVector Glide=Origin+Facing.RotateVector({F*462.-57.,S*452.,-235.+F*43.})+
                Backwash*83.+Tangent*Pivot*59.+Up*(FMath::Sin(Field->Clock*7+I)*7.);
            Goal=FMath::Lerp(Goal,Glide,Lift);
            FootYaw+=FMath::FindDeltaAngleDegrees(FootYaw,double(Heading)+S*F*25.)*Lift;
            Rock+=Lift*(F*12.-22.);
            if (I==1)
            {
                Goal+=Facing.RotateVector({-125.*Cock+237.*Strike,-195.*Strike,211.*Cock+236.*Strike});
                Rock+=31.*Cock-36.*Strike;
                FootYaw-=39.*Strike;
            }
        }
        else
        {
            Goal+=Radial*((92.+I*15.)*Fallen)+Tangent*(S*71.*Fallen);
            Rock-=Fallen*(13.+8.*I);
        }

        const FVector Socket=Upper->GetComponentLocation();
        const FVector Delta=Goal-Socket;
        const double Reach=FMath::Clamp(Delta.Size(),120.,Walker::UpperLength+Walker::LowerLength-1.);
        const FVector Axis=Delta.GetSafeNormal();
        const double Along=(FMath::Square(Walker::UpperLength)-FMath::Square(Walker::LowerLength)
                            +Reach*Reach)/(2.*Reach);
        // The outboard hock always bends away from the central lift fan.
        const FVector Pole=FVector::VectorPlaneProject(Up+Radial*.43+Tangent*(Pivot*.39),Axis).GetSafeNormal();
        const double Rise=FMath::Sqrt(FMath::Square(Walker::UpperLength)-Along*Along);
        const FVector Hinge=Axis*Along+Pole*Rise;
        const FVector HingeAxis=FVector::CrossProduct(Pole,Axis).GetSafeNormal();
        Upper->SetWorldRotation(FRotationMatrix::MakeFromXY(Hinge,HingeAxis).ToQuat());
        Lower->SetWorldRotation(FRotationMatrix::MakeFromXY(Axis*Reach-Hinge,HingeAxis).ToQuat());
        Shoe->SetWorldRotation(FRotationMatrix::MakeFromZX(SurfaceNormal,FRotator(0,FootYaw,0).Vector()).ToQuat()
                               *FRotator(Rock,0,0).Quaternion());

        const FVector A=Upper->GetComponentTransform().TransformPosition({136.,-28.,-27.});
        const FVector B=Lower->GetComponentTransform().TransformPosition({123.,-28.,-12.});
        Struts[Walker::RamBase+I]->SetWorldTransform(FTransform(
            FRotationMatrix::MakeFromX(B-A).ToQuat(),A,FVector((B-A).Size()/100.,1.,1.)));
        if (Alive && Boost && Dt>0)
        {
            const FVector Vent=Lower->GetComponentTransform().TransformPosition({141,0,-108});
            Field->FX->Jet(Vent,(Backwash*.35-Up+Radial*.12).GetSafeNormal(),.87f);
        }
    }
    Motion.Initialized=true;
    // Crank the missile bank up on its separate traverse, stabilising it
    // against torso sway. The charge circuit and exhausts share materials
    // across the entire frame and need just one update per finish.
    const float SinceShot=(Field->Pilot==this ? 1.06f : 4.1f)-Discharge;
    const float FollowThrough=1.f-FMath::SmoothStep(.38f,.83f,SinceShot);
    const float Engage=FMath::Max(FollowThrough,FMath::SmoothStep(0.f,.34f,Capacitor));
    const float Unfold=FMath::Max(Engage,FMath::SmoothStep(3.98f,4.91f,Launch));
    const FRotator BoomTarget(23*FloatMode-16*Unfold+8*Crush+54*Fallen,
        -17*Pivot+23*Fallen+27*Unfold,-13*FloatMode+18*Unfold+15*Fallen);
    auto* Crank=Struts[Walker::Boom].Get();
    Crank->SetRelativeRotation(FMath::RInterpTo(Crank->GetRelativeRotation(),BoomTarget,Dt,9.f));
    Struts[Walker::Launcher]->SetWorldRotation(FRotator(
        FMath::Clamp(Motion.AimPitch*.57f+9+7*Crush,-14.f,48.f)-57*Fallen,
        GetActorRotation().Yaw+Motion.AimYaw-4*Pivot-37*Fallen,Roll*.21+45*Fallen));
    // The gun rides muzzle-down between shots. Clear the road as the
    // suspension compresses, then level it while the lance spins up.
    auto* Accelerator=Struts[Walker::Gun].Get();
    if (Alive)
    {
        const double Clearance=Accelerator->GetComponentLocation().Z-Origin.Z+340.;
        const double Limit=-FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Clearance/713.,0.,.86)));
        const double Pitch=Bones["ForeR"]->GetComponentRotation().Pitch;
        const double Drop=FMath::Clamp(Limit-Pitch,-27.,0.);
        const double Carry=Drop*(1.-Engage)*(1.-FMath::Min(1.f,Crush))*(1.-Brace);
        Accelerator->SetRelativeRotation(FRotator(FMath::FInterpTo(Accelerator->GetRelativeRotation().Pitch,
            Carry,Dt,Capacitor>0 ? 24. : 6.),0.,0.));
    }
    auto Light=[&](int32 Section,int32 Material,float Power)
    {
        if (auto* M=Cast<UMaterialInstanceDynamic>(Struts[Section]->GetMaterial(Material)))
            M->SetScalarParameterValue(TEXT("Glow"),Alive ? Power : 0.f);
    };
    Light(Walker::Carriage,Walker::Thrust,1.7f+FloatMode*37.f);
    Light(Walker::Carriage,Walker::Optic,19.f+8.f*Capacitor);
    Light(Walker::Gun,Walker::Barrel,.12f+FMath::Square(Heat*.01f)*4+Capacitor*35+Crush*31);
}
