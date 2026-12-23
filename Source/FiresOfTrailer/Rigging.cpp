#include "Ashfall.h"
#include "Foundry.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace Walker
{
void Remove(ADrifter& Rig);
void Assemble(ADrifter& Rig);
}

namespace KestrelKit
{
enum EFinish { Rubber, Iron, Alloy, Enamel, Oxide, Safety, Lamp, Flame, Finishes };

void Clear(ADrifter& Rig)
{
    for (auto& Part : Rig.Kit)
        if (IsValid(Part.Get())) Part->DestroyComponent();
    Rig.Kit.Reset();
}

// The fittings on each moving joint share mesh and material batches. Parts
// use the joint's own centimetre coordinates, including the shoulder pivots.
struct FBench
{
    ADrifter& Rig;
    UStaticMesh* Forms[2];
    UMaterialInstanceDynamic* Surface[Finishes]={};
    TArray<FTransform> Pieces[2][Finishes];

    explicit FBench(ADrifter& Owner) : Rig(Owner)
    {
        Forms[0]=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        Forms[1]=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    }

    UMaterialInstanceDynamic* Paint(int32 Finish)
    {
        if (!Surface[Finish])
        {
            const bool Enemy=Rig.Field && Rig.Field->Pilot!=&Rig && Rig.Site!=-2;
            const TCHAR* Tints[Finishes]={TEXT("11161E"),TEXT("343C45"),TEXT("7D8790"),
                Enemy?TEXT("943C2D"):TEXT("A2A199"),TEXT("734533"),TEXT("C8842D"),
                Enemy?TEXT("FF1809"):TEXT("FF8D27"),Enemy?TEXT("FF4A17"):TEXT("93DEFF")};
            auto* Mat=Foundry::Surface(&Rig,FLinearColor::FromSRGBColor(FColor::FromHex(Tints[Finish])),
                Finish==Alloy?.88f:.51f,Finish==Alloy?.32f:.57f,Finish>=Lamp?10.f:0.f);
            Mat->SetScalarParameterValue(TEXT("Rig"),1);
            Mat->SetScalarParameterValue(TEXT("Snow"),0);
            Surface[Finish]=Mat;
        }
        return Surface[Finish];
    }

    void Mount(FName Pivot)
    {
        for (int32 Form=0;Form<2;++Form)
        for (int32 Finish=0;Finish<Finishes;++Finish)
        {
            auto& Group=Pieces[Form][Finish];
            if (Group.IsEmpty()) continue;
            auto* Batch=NewObject<UInstancedStaticMeshComponent>(&Rig);
            Batch->SetupAttachment(Rig.Bones.FindChecked(Pivot).Get());
            Batch->SetMobility(EComponentMobility::Movable);
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetCanEverAffectNavigation(false);
            Batch->SetStaticMesh(Forms[Form]);
            Batch->SetMaterial(0,Paint(Finish));
            Batch->AddInstances(Group,false,false,false);
            Batch->RegisterComponent();
            Rig.Kit.Add(Batch);
            Group.Reset();
        }
    }

    void Block(EFinish Mat,FVector P,FVector Dimensions,FRotator R=FRotator::ZeroRotator)
    {
        Pieces[0][Mat].Emplace(R.Quaternion(),P,Dimensions*.01);
    }
    void Rail(EFinish Mat,FVector A,FVector B,double Width,double Height)
    {
        Block(Mat,(A+B)*.5,{(B-A).Size()+1.,Width,Height},(B-A).Rotation());
    }
    void Tube(EFinish Mat,FVector A,FVector B,double D)
    {
        Pieces[1][Mat].Emplace(FRotationMatrix::MakeFromZ(B-A).ToQuat(),(A+B)*.5,
                               FVector(D,D,(B-A).Size())*.01);
    }
    void Hose(FVector A,FVector B,FVector Control,double D)
    {
        FVector Prior=A;
        for (int32 I=1;I<=7;++I)
        {
            const double T=I/7.;
            const FVector P=A*FMath::Square(1.-T)+Control*(2*T*(1-T))+B*T*T;
            Tube(I==1 || I==7 ? Alloy : Rubber,Prior,P,D);
            Prior=P;
        }
    }

    // Interleaving louvres form an asymmetric swept wing. Each vane has a
    // nickel leading edge, a stepped trailing spar and a folding root.
    void Blade(FVector A,FVector B,double Chord,EFinish Shell)
    {
        const FVector Span=B-A;
        const FQuat Q=FRotationMatrix::MakeFromXY(Span,FVector::ForwardVector).ToQuat();
        const FVector Edge=Q.GetAxisY();
        for (int32 I=0;I<12;++I)
        {
            const double T=(I+.5)/12.;
            const double W=Chord*(1.-T*.87);
            const FVector C=A+Span*T+Edge*((W-Chord)*.18);
            Pieces[0][I==2 ? Oxide : Shell].Emplace(Q,C,FVector(Span.Size()/12.+2.,W,7.+W*.12)*.01);
            Pieces[0][Alloy].Emplace(Q,C+Edge*(W*.5),FVector(Span.Size()/12.+3.,7.,6.+W*.05)*.01);
            Pieces[0][Rubber].Emplace(Q,C-Edge*(W*.4),FVector(Span.Size()/12.+3.,W*.15,11.+W*.15)*.01);
        }
        Tube(Iron,A,A+Span*.28,38);
        Tube(Safety,A+Span*.27,A+Span*.31,39);
        Tube(Lamp,B-Edge*Chord*.158-Span*.03,B-Edge*Chord*.158,10);
    }

    void Shrike()
    {
        for (double S : {-1.,1.})
        {
            const FVector Root(-152,S*175,235);
            const FVector Hinge(-222,S*316,321);
            Rail(Iron,Root,Hinge,114,82);
            Rail(Enamel,Root+FVector(2,0,25),Hinge+FVector(0,0,29),85,36);
            Tube(Rubber,Hinge-FVector(48,0,0),Hinge+FVector(48,0,0),121);
            Tube(Alloy,Hinge-FVector(58,0,0),Hinge-FVector(46,0,0),91);
            Tube(Iron,Hinge-FVector(66,0,0),Hinge-FVector(58,0,0),72);
            Tube(Lamp,Hinge-FVector(69,0,0),Hinge-FVector(66,0,0),18);
            Blade(Hinge,{-441,S*619,S<0?630.:583.},139,Enamel);
            Blade(Hinge+FVector(0,0,-37),{-519,S*557,396},98,Iron);
            Blade(Hinge+FVector(13,0,-42),{-398,S*498,61},61,Alloy);
            Rail(Rubber,{-202,S*167,167},{-189,S*325,239},77,83);
            Hose({-169,S*145,215},{-174,S*325,287},{-312,S*251,481},14);
            Hose({-183,S*163,220},{-222,S*311,221},{-370,S*223,171},11);

            const FVector Nozzle(-379,S*324,166);
            const FVector Axis=FVector(1.,-.045*S,.24).GetSafeNormal();
            auto Disc=[&](EFinish Paint,double From,double To,double Diameter)
            {
                Tube(Paint,Nozzle+Axis*From,Nozzle+Axis*To,Diameter);
            };
            Disc(Iron,7,228,108);
            Disc(Enamel,112,187,124);
            Disc(Rubber,101,115,127);
            Disc(Alloy,52,62,119);
            Disc(Alloy,1,17,134);
            Disc(Rubber,-4,1,120);
            Disc(Flame,-7,-4,98);
            Disc(Iron,-11,-7,73);
            Disc(Flame,-13,-11,45);
            const FQuat Ring=FRotationMatrix::MakeFromX(Axis).ToQuat();
            for (int J=0;J<12;++J)
            {
                const double T=UE_TWO_PI*J/12.;
                const FVector R=Ring.RotateVector(FVector(0.,FMath::Cos(T),FMath::Sin(T)));
                Rail(Iron,Nozzle+R*54.+Axis*57.,Nozzle+R*67.-Axis*31.,14,17);
            }
        }
        Mount("Torso");
    }

    void Siege()
    {
        for (double S : {-1.,1.})
        {
            // Twin long-stroke recoil sleeves. Keep the existing under-slung
            // missile openings and pilot's forward view clear.
            const double Y=S*259;
            const FVector Base(-116,Y,480);
            Rail(Iron,{-101,148*S,217},Base,92,89);
            Rail(Enamel,{-161,217*S,261},{-205,Y,461},63,59);
            Tube(Alloy,{-194,178*S,275},{-39,Y,447},26);
            Block(Rubber,Base,{324,129,122});
            Block(Iron,{-114,Y,519},{287,145,74});
            Block(Enamel,{-108,Y,556},{271,119,17});
            Block(Oxide,{-230,Y,492},{21,154,141});
            Tube(Iron,Base-FVector(0,91,0),Base+FVector(0,91,0),126);
            Tube(Alloy,Base+FVector(0,91*S,0),Base+FVector(0,102*S,0),89);
            Tube(Rubber,Base+FVector(0,102*S,0),Base+FVector(0,106*S,0),67);
            for (int I=0;I<6;++I)
                Block(Alloy,{-282,Y,451.+16*I},{13,97,6});
            Block(Lamp,{-287,Y,438},{7,49,6});
            Hose({-207,S*163,233},{-250,Y,456},{-434,Y,333},18);
            Hose({-159,S*124,265},{-246,Y,478},{-374,Y-78*S,396},13);
            auto Barrel=[&](EFinish Mat,double A,double B,double Diameter)
            {
                Tube(Mat,{A,Y,488},{B,Y,488},Diameter);
            };
            Barrel(Alloy,11,98,118);
            Barrel(Rubber,76,433,79);
            Barrel(Iron,112,258,101);
            for (int J=0;J<5;++J) Barrel(Alloy,124+23*J,132+23*J,104);
            Barrel(Enamel,247,309,96);
            Barrel(Oxide,309,332,97);
            for (double H : {-1.,1.})
            {
                Tube(Alloy,{61,Y+45*H,464},{429,Y+45*H,464},13);
                Tube(Iron,{18,Y+45*H,464},{209,Y+45*H,464},25);
                Block(Iron,{446,Y+48*H,488},{119,27,113});
                for (int J=0;J<4;++J)
                    Block(Rubber,{409.+24*J,Y+63*H,488},{11,9,78},{-18,0,0});
            }
            Barrel(Alloy,391,485,109);
            Barrel(Rubber,485,513,98);
            Barrel(Oxide,513,516,83);
            Barrel(Rubber,516,518,71);

            Block(Iron,{180,109*S,143},{113,134,131},{-26,0,S*12});
            Rail(Enamel,{143,125*S,237},{255,94*S,113},96,40);
            Rail(Rubber,{201,97*S,91},{249,84*S,43},82,32);
            for (int J=0;J<4;++J)
                Block(Alloy,{252.+8*J,89*S,145.-13*J},{14,66,6});
        }
        Mount("Torso");
        for (double S : {-1.,1.})
        {
            Block(Iron,{1,S*153,17},{322,132,157},{-14,0,0});
            Rail(Enamel,{-137,S*170,114},{159,S*174,45},126,42);
            for (int J=0;J<3;++J)
            {
                const FVector P(19.,S*(205.+19*J),49.-59*J);
                Block(J==1?Enamel:Iron,P,{288,47,83},{-13,0,-21*S});
                Block(Rubber,P+FVector(0,25*S,-27),{273,9,12},{-13,0,0});
                for (double X : {-94.,94.})
                {
                    const FVector A=P+FVector(X,22*S,-.225*X);
                    Tube(Alloy,A,A+FVector(0,8*S,0),13);
                }
            }
            Tube(Rubber,{-139,180*S,24},{-182,180*S,24},111);
            Tube(Alloy,{-182,180*S,24},{-191,180*S,24},87);
            Tube(Iron,{-191,180*S,24},{-198,180*S,24},69);
            Block(Lamp,{-199,S*180,24},{7,33,7});
            Mount(S<0?"ArmL":"ArmR");
        }
    }

    void Rack(int32 Layers)
    {
        // Above the exhaust plane. The outside stays take the load into the
        // upper backpack mounts instead of running across the nozzle bells.
        const double Z=220, Top=Z+89*Layers;
        Block(Iron,{-335,0,Z-10},{228,326,17});
        for (double S : {-1.,1.})
        {
            Rail(Alloy,{-163,171*S,142},{-388,163*S,218},17,21);
            Rail(Rubber,{-215,S*141,274},{-400,153*S,215},15,21);
            Block(Iron,{-240,156*S,(Top+Z)*.5},{23,19,Top-Z+27});
            Block(Alloy,{-433,156*S,(Top+Z)*.5},{15,15,Top-Z+17});
            Block(Lamp,{-445,140*S,Z-10},{13,17,9});
        }
        for (int J=0;J<Layers;++J)
        {
            const double H=Z+89*J;
            const double Length=J%2?186:202;
            Block(J%2?Oxide:Iron,{-337,0,H+40},{Length,289,79});
            Block(Rubber,{-337,0,H+83},{192,294,9});
            for (double S : {-1.,1.})
            {
                Block(Alloy,{-337,0,H+40+S*32},{Length+8,295,8});
                Block(Rubber,{-337,S*146,H+40},{133,7,41});
                for (int I=0;I<7;++I)
                    Block(Alloy,{-391.+18*I,S*151,H+40},{8,6,34},{-15,0,0});
                const double End=-340-Length*.5;
                Block(Rubber,{End,68*S,H+42},{9,98,52});
                Block(J%2?Iron:Oxide,{End-5,68*S,H+42},{7,82,42});
                Block(Safety,{End-11,67*S,H+46},{5,42,6});
            }
        }
        for (int J=0;J<3;++J)
        {
            const double X=-410.+58*J;
            Tube(J==1?Oxide:Iron,{X,-168,Top+22},{X,176,Top+22},47);
            for (double Y : {-159.,-87.,93.,163.})
                Tube(Alloy,{X,Y-4,Top+22},{X,Y+4,Top+22},51);
        }
        for (double S : {-1.,1.})
        {
            const double Y=95*S;
            Block(Rubber,{-453,Y,(Top+Z+39)*.5},{10,20,Top-Z+69});
            Block(Safety,{-459,Y,(Top+Z+39)*.5},{4,6,Top-Z+68});
            Block(Alloy,{-462,Y,Z+43},{7,31,27});
            Block(Rubber,{-465,Y,Z+43},{5,19,14});
            Block(Rubber,{-344,Y,Top+49},{222,20,8});
            Block(Rubber,{-235,Y,(Top+Z+48)*.5},{10,20,Top-Z+53});
            Rail(Alloy,{-463,148*S,Z},{-463,-148*S,Top},6,6);
            Hose({-238,151*S,Z+13},{-421,156*S,Top},{-395,257*S,Z-83},8);
        }
        Mount("Torso");
    }
};
}

void ADrifter::BuildKit(int32 Style)
{
    KestrelKit::Clear(*this);
    if (!Struts.IsEmpty()) Walker::Remove(*this);
    Fit=FMath::Clamp(Style,0,3);
    if (Site==-2 || (Field && Field->Pilot==this)) Packed=-1;
    if (Fit==0) return;
    if (Fit==3)
    {
        Walker::Assemble(*this);
        return;
    }
    KestrelKit::FBench Bench(*this);
    if (Fit==1) Bench.Shrike();
    else Bench.Siege();
}

void ADrifter::LoadRack(int32 Parts)
{
    if (Fit!=0 || !Field || (Field->Pilot!=this && Site!=-2)) return;
    const int32 Layers=FMath::Clamp(Parts/2,0,4);
    if (Packed==Layers) return;
    Packed=Layers;
    KestrelKit::Clear(*this);
    if (Layers>0)
    {
        KestrelKit::FBench Bench(*this);
        Bench.Rack(Layers);
    }
}
