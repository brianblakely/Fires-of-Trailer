#include "Operations.h"
#include "Ashfall.h"
#include "Barrage.h"
#include "BasinTerrain.h"
#include "Foundry.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"

// Coordinates are in basin metres. Seconds are a dwell time for contacts, a
// deadline for sprints and escapes. Each flight lists its rigs in drop order:
// k Kestrel, s Shrike, g Siege, b Bastion. Capitals denote veteran pilots.
struct FOpStage
{
    EOpAction Action;
    int32 X,Y;
    float Seconds;
    const TCHAR* Task;
    const char* Flight="";
};

namespace FieldOrders
{
struct FDocket
{
    const TCHAR *Name,*Area,*Brief;
    int32 Pay,Count;
    const FOpStage* Legs;
    template<int N>
    constexpr FDocket(const TCHAR* Title,const TCHAR* Place,const TCHAR* Summary,int32 Fee,
                      const FOpStage (&Route)[N])
        :Name(Title),Area(Place),Brief(Summary),Pay(Fee),Count(N),Legs(Route) {}
};

using enum EOpAction;

// Lifeline. Restore district services along the railway and push the relief
// corridor through the ice. The scattered teams use the player's shield as a
// temporary return path when working on live machinery.
static constexpr FOpStage Circuit[]={
    {Guard,146,17,1.6f,TEXT("West bus")},
    {Guard,327,39,2,TEXT("East bus")},
    {Fight,413,61,0,TEXT("Protect the line"),"ks"},
    {Shelling,378,42,12,TEXT("Hold the bypass")}
};
static constexpr FOpStage Thaw[]={
    {Lift,1210,117,1.1f,TEXT("Read antenna")},
    {Hold,1435,139,3,TEXT("Load heater")},
    {Carry,1870,182,0,TEXT("Deliver heater")},
    {Guard,1940,110,2.4f,TEXT("Power coil")}
};
static constexpr FOpStage NightTrain[]={
    {Fight,-484,510,0,TEXT("Clear the siding"),"sk"},
    {Hold,-692,510,2,TEXT("Set points")},
    {Race,-337,510,19,TEXT("Yard switch")},
    {Race,-105,510,15,TEXT("East switch")},
    {Race,280,510,24,TEXT("Clear signal")},
    {Fight,425,520,0,TEXT("Break the picket"),"g"}
};
static constexpr FOpStage Well[]={
    {Hold,377,654,4,TEXT("Sink gauge")},
    {Guard,530,607,2.4f,TEXT("Prime pump")},
    {Fight,479,665,0,TEXT("Stop the thieves"),"kk"},
    {Guard,540,737,2,TEXT("Bleed pipe")},
    {Shelling,476,711,13,TEXT("Hold pressure")}
};
static constexpr FOpStage Heart[]={
    {Fight,496,-560,0,TEXT("Breach melt hall"),"g"},
    {Strike,608,-560,0,TEXT("Core mount")},
    {Hold,749,-560,4,TEXT("Lift reactor")},
    {Carry,372,-560,0,TEXT("Shield core")},
    {Carry,0,0,0,TEXT("Depot run")},
    {Guard,35,4,2,TEXT("Cold start")}
};
static constexpr FOpStage Jumpers[]={
    {Lift,-1620,-240,1.3f,TEXT("Spot valves")},
    {Hold,-1830,-187,2,TEXT("Set charge")},
    {Hold,-1985,-367,2,TEXT("Set fuse")},
    {Escape,-1760,-261,9,TEXT("Clear tanks")},
    {Fight,-1640,-241,0,TEXT("Cut pursuit"),"ss"}
};
static constexpr FOpStage Distress[]={
    {Lift,-118,1600,1,TEXT("Trace signal")},
    {Fight,-218,1780,0,TEXT("Save downed rig"),"ks"},
    {Hold,-292,1840,3,TEXT("Take pilot")},
    {Carry,-202,1550,0,TEXT("Lift pilot")},
    {Carry,-115,881,0,TEXT("Rendezvous")},
    {Carry,0,0,0,TEXT("Med bay")}
};
static constexpr FOpStage Light[]={
    {Lift,-470,-372,1.3f,TEXT("Find beam")},
    {Lift,-593,-612,1.4f,TEXT("Phase link")},
    {Guard,-660,-530,2,TEXT("Route power")},
    {Fight,-701,-498,0,TEXT("Defend the relay"),"bk"},
    {Shelling,-663,-553,15,TEXT("Keep uplink")}
};
static constexpr FOpStage Debt[]={
    {Hold,21,2,2,TEXT("Load cooler")},
    {Race,310,302,23,TEXT("Cross town")},
    {Race,468,672,21,TEXT("Get to triage")},
    {Mines,527,690,0,TEXT("Break blockade"),"sg"},
    {Guard,545,538,2.5f,TEXT("Run filters")}
};
static constexpr FOpStage Iron[]={
    {Lift,1593,155,1.5f,TEXT("Map grid")},
    {Mines,1780,205,0,TEXT("Bait the scouts"),"ssk"},
    {Fight,1963,180,0,TEXT("Siege chief"),"Gk"},
    {Guard,2013,125,2.5f,TEXT("Reboot grid")},
    {Shelling,1875,161,18,TEXT("Hold the line")}
};

// Counterstrike. Carry the war to the privateers.
static constexpr FOpStage Ears[]={
    {Lift,-335,-414,1.2f,TEXT("Sweep band")},
    {Hold,-489,-411,3,TEXT("Tap dish")},
    {Lift,-692,-609,1.4f,TEXT("Find leak")},
    {Hold,-712,-554,4,TEXT("Copy keys")},
    {Race,-420,-262,24,TEXT("Evade sweep")}
};
static constexpr FOpStage Hounds[]={
    {Hold,851,83,2,TEXT("Find trail")},
    {Race,1228,119,18,TEXT("Catch scout")},
    {Fight,1400,136,0,TEXT("Marked runner"),"S"},
    {Race,1710,166,19,TEXT("Head off pack")},
    {Fight,1810,138,0,TEXT("Hound pack"),"ssk"}
};
static constexpr FOpStage Crossfire[]={
    {Hold,-308,510,3,TEXT("Arm field")},
    {Mines,-482,510,0,TEXT("Draw gunners"),"sgg"},
    {Guard,-604,512,1.6f,TEXT("Flip IFF")},
    {Mines,-668,510,0,TEXT("Snap the trap"),"bs"}
};
static constexpr FOpStage Rain[]={
    {Lift,142,-1209,1.3f,TEXT("Read static")},
    {Guard,186,-1589,2,TEXT("Jam north")},
    {Guard,317,-1814,2,TEXT("Jam west")},
    {Fight,228,-1945,0,TEXT("Silence escorts"),"gb"},
    {Guard,117,-1948,2.5f,TEXT("Jam south")}
};
static constexpr FOpStage Heartburn[]={
    {Fight,-1707,-252,0,TEXT("Kill perimeter"),"sk"},
    {Strike,-1787,-373,0,TEXT("Inlet lock")},
    {Guard,-1923,-375,2.2f,TEXT("Overload")},
    {Escape,-2020,-216,7,TEXT("Outrun fire")},
    {Escape,-1675,-247,11,TEXT("Flee delta")}
};
static constexpr FOpStage Knives[]={
    {Strike,480,-560,0,TEXT("Break gate")},
    {Fight,557,-560,0,TEXT("Hall guards"),"ss"},
    {Strike,630,-560,0,TEXT("Door latch")},
    {Fight,695,-560,0,TEXT("Warden"),"Sg"},
    {Strike,804,-560,0,TEXT("Cut chain")},
    {Escape,508,-560,11,TEXT("Exit furnace")}
};
static constexpr FOpStage Wire[]={
    {Lift,-1600,80,1.2f,TEXT("Find trunk")},
    {Hold,-1600,240,2,TEXT("Splice wire")},
    {Race,-1600,716,22,TEXT("Beat tracer")},
    {Race,-1600,1210,23,TEXT("West node")},
    {Race,-1600,1600,17,TEXT("Turn corner")},
    {Race,-1033,1600,26,TEXT("Cutout")},
    {Shelling,-1012,1600,10,TEXT("Copy codes")}
};
static constexpr FOpStage Season[]={
    {Hold,-137,1047,2,TEXT("Set beacon")},
    {Fight,-230,1822,0,TEXT("The jackal"),"Sk"},
    {Lift,183,1600,1.5f,TEXT("Trace wing")},
    {Race,727,1600,26,TEXT("Cut the pass")},
    {Fight,1600,1156,0,TEXT("The vulture"),"Bs"}
};
static constexpr FOpStage Crown[]={
    {Mines,197,-1687,0,TEXT("Open the road"),"skk"},
    {Hold,127,-1939,3,TEXT("Mine west")},
    {Hold,336,-1961,3,TEXT("Mine east")},
    {Escape,276,-1750,8,TEXT("Clear arches")},
    {Fight,378,-1786,0,TEXT("Crown gunner"),"G"}
};
static constexpr FOpStage Flag[]={
    {Lift,-290,475,1.4f,TEXT("Survey quay")},
    {Mines,-364,510,0,TEXT("Cut deck watch"),"gsk"},
    {Strike,-505,510,0,TEXT("Slip lock")},
    {Shelling,-620,483,10,TEXT("Raise the gate")},
    {Fight,-690,511,0,TEXT("Captain"),"Bks"},
    {Hold,-703,485,3,TEXT("Take log")}
};

// Inheritance. Piece together the first hours of the collapse and put the
// archive on the air before the marshal has every copy burned.
static constexpr FOpStage Tracks[]={
    {Hold,1600,-404,3,TEXT("Take sample")},
    {Lift,1600,-811,1.2f,TEXT("Log crater")},
    {Strike,1600,-1296,0,TEXT("Split slag")},
    {Hold,1470,-1600,4,TEXT("Test alloy")},
    {Mines,1186,-1600,0,TEXT("Kill trackers"),"bss"}
};
static constexpr FOpStage Witness[]={
    {Mines,383,-560,0,TEXT("Breach cordon"),"gsk"},
    {Strike,502,-560,0,TEXT("Cell door")},
    {Fight,600,-560,0,TEXT("Break jailers"),"Gs"},
    {Hold,731,-560,3,TEXT("Board miner")},
    {Carry,318,-560,0,TEXT("Extract")},
    {Carry,-26,0,0,TEXT("Safe house")}
};
static constexpr FOpStage Undertow[]={
    {Guard,521,409,2.5f,TEXT("Ping cable")},
    {Hold,520,559,3,TEXT("Drain main")},
    {Shelling,555,691,16,TEXT("Hold the splice")},
    {Guard,521,854,2.5f,TEXT("Light fiber")},
    {Race,114,894,25,TEXT("Follow pulse")},
    {Lift,-137,1050,1.5f,TEXT("Read return")}
};
static constexpr FOpStage Robbers[]={
    {Fight,-214,1712,0,TEXT("Clear dredge"),"bs"},
    {Strike,-354,1838,0,TEXT("Vault one")},
    {Mines,-225,1850,0,TEXT("Vault raiders"),"Sg"},
    {Strike,-124,1839,0,TEXT("Vault two")},
    {Hold,-145,1806,4,TEXT("Pack files")},
    {Carry,-189,1450,0,TEXT("Save files")}
};
static constexpr FOpStage Glass[]={
    {Lift,1290,125,1.4f,TEXT("Spot salvo")},
    {Shelling,1612,155,11,TEXT("Restart radar")},
    {Race,1886,183,13,TEXT("Cross flats")},
    {Shelling,2043,188,14,TEXT("Raise mast")},
    {Lift,2123,174,1.4f,TEXT("Trim mast")},
    {Guard,2167,187,2,TEXT("Test power")}
};
static constexpr FOpStage OldGuard[]={
    {Fight,209,-1783,0,TEXT("First sentry"),"G"},
    {Strike,290,-1978,0,TEXT("Open seal")},
    {Fight,224,-2040,0,TEXT("Last sentry"),"Bk"},
    {Hold,160,-1980,4,TEXT("Take disk")},
    {Carry,187,-1600,0,TEXT("Copy disk")},
    {Escape,137,-1170,15,TEXT("Clear vault")}
};
static constexpr FOpStage Fault[]={
    {Lift,-1570,-230,1.5f,TEXT("Read vents")},
    {Strike,-1763,-218,0,TEXT("Trip vent")},
    {Escape,-2013,-191,9,TEXT("Vent one")},
    {Escape,-2047,-373,7,TEXT("Vent two")},
    {Escape,-1720,-341,11,TEXT("Vent three")},
    {Shelling,-1678,-244,14,TEXT("Seal the fault")}
};
static constexpr FOpStage Paper[]={
    {Hold,-631,-514,3,TEXT("Pack proof")},
    {Carry,-407,-164,0,TEXT("West post")},
    {Hold,-332,501,3,TEXT("Print log")},
    {Carry,105,506,0,TEXT("East post")},
    {Fight,445,637,0,TEXT("Stop the purge"),"Gsk"},
    {Guard,499,706,2.5f,TEXT("Feed press")}
};
static constexpr FOpStage Channel[]={
    {Guard,-477,-391,2,TEXT("Power dish")},
    {Mines,-592,-515,0,TEXT("Clear the field"),"sgg"},
    {Lift,-672,-584,1.5f,TEXT("Aim beam")},
    {Fight,-710,-512,0,TEXT("Hold transmitter"),"Ssb"},
    {Shelling,-648,-475,20,TEXT("Stay on air")},
    {Fight,-580,-486,0,TEXT("Kill jammers"),"Bk"}
};
static constexpr FOpStage Dawn[]={
    {Lift,160,-1390,1.3f,TEXT("Find bunker")},
    {Mines,193,-1650,0,TEXT("Break the line"),"gsb"},
    {Strike,201,-1840,0,TEXT("Break seal")},
    {Fight,325,-1925,0,TEXT("Honor guard"),"Gs"},
    {Shelling,243,-1983,12,TEXT("Crack bunker")},
    {Fight,189,-2048,0,TEXT("Marshal"),"Bgs"},
    {Guard,224,-1980,3,TEXT("All clear")}
};

static constexpr FDocket Dockets[]={
    {TEXT("Dead circuit"),TEXT("Railhead"),TEXT("Shield both buses and defend the bypass."),820,Circuit},
    {TEXT("Thaw"),TEXT("White Reach"),TEXT("Scan the mast in flight. Run a heater to the ice."),850,Thaw},
    {TEXT("The night train"),TEXT("Drydock"),TEXT("Clear the siding. Race the train to each switch."),1100,NightTrain},
    {TEXT("Deep well"),TEXT("Sluice"),TEXT("Prime the well and save it from the pump thieves."),980,Well},
    {TEXT("Spare heart"),TEXT("Furnace"),TEXT("Pry out the reactor and bring it home intact."),1020,Heart},
    {TEXT("Smoke jumpers"),TEXT("Kiln Delta"),TEXT("Plant two charges. Outrun the blast."),1240,Jumpers},
    {TEXT("Distress call"),TEXT("Quarry"),TEXT("Locate the pilot. Bring him back to the med bay."),1360,Distress},
    {TEXT("Borrowed light"),TEXT("Relay"),TEXT("Link the aerials in flight and protect the dish."),1210,Light},
    {TEXT("Water debt"),TEXT("Sluice"),TEXT("Run medicine to triage and break the blockade."),1390,Debt},
    {TEXT("Cold iron"),TEXT("White Reach"),TEXT("Kill the siege chief. Get the grid back online."),2400,Iron},
    {TEXT("Tin ears"),TEXT("Relay"),TEXT("Tap the dishes. Slip away before the sweep."),1130,Ears},
    {TEXT("Red hounds"),TEXT("North road"),TEXT("Catch the marked runner. Cut off his pack."),1310,Hounds},
    {TEXT("Crossfire"),TEXT("Drydock"),TEXT("Pull the gunners onto mines. Mop up the rest."),1640,Crossfire},
    {TEXT("Blinding rain"),TEXT("Crownfall"),TEXT("Use shield current to ground all three jammers."),1460,Rain},
    {TEXT("Heartburn"),TEXT("Kiln Delta"),TEXT("Break the lock. Force a meltdown and get clear."),1580,Heartburn},
    {TEXT("Knife work"),TEXT("Furnace"),TEXT("Punch the locks and kill the warden."),1875,Knives},
    {TEXT("Wire runners"),TEXT("West line"),TEXT("Beat the security trace and steal the codes."),1470,Wire},
    {TEXT("Hunting season"),TEXT("Quarry"),TEXT("Bring down both aces before they can regroup."),2150,Season},
    {TEXT("Hollow crown"),TEXT("Crownfall"),TEXT("Mine the arches and hunt down their gunner."),1880,Crown},
    {TEXT("Black flag"),TEXT("Drydock"),TEXT("Storm the slips. Take the captain's log."),3200,Flag},
    {TEXT("Footprints"),TEXT("East line"),TEXT("Sample the craters and eliminate your tail."),1640,Tracks},
    {TEXT("The witness"),TEXT("Furnace"),TEXT("Free the miner and carry him to safety."),2040,Witness},
    {TEXT("Undertow"),TEXT("Sluice"),TEXT("Light the buried data line. Follow its signal."),1660,Undertow},
    {TEXT("Grave robbers"),TEXT("Quarry"),TEXT("Break both vault seals. Recover the ledgers."),2290,Robbers},
    {TEXT("Glass rain"),TEXT("White Reach"),TEXT("Survive the artillery. Raise the weather mast."),1750,Glass},
    {TEXT("The old guard"),TEXT("Crownfall"),TEXT("Kill the sentries and salvage the archive disk."),2450,OldGuard},
    {TEXT("Fault line"),TEXT("Kiln Delta"),TEXT("Breach the plant. Stay ahead of the vent chain."),1900,Fault},
    {TEXT("Paper trail"),TEXT("Relay"),TEXT("Spread the evidence. Restart the printing press."),2240,Paper},
    {TEXT("Open channel"),TEXT("Relay"),TEXT("Keep the transmitter alive through the assault."),3100,Channel},
    {TEXT("Daybreak"),TEXT("Crownfall"),TEXT("Storm the bunker. End the marshal's rule."),5200,Dawn}
};
static_assert(UE_ARRAY_COUNT(Dockets)==30);

static FVector Location(const FOpStage& Leg)
{
    return FVector(Leg.X*100.,Leg.Y*100.,466.+100.*BasinTerrain::Height(Leg.X,Leg.Y));
}

// Resolve decoration, slopes, decks and the simulated terrain in the live world.
// A clean approach matters for a pilot who has to land or swing a pile driver.
static FVector Pad(AAshfallMode& M,FVector Guess,bool Aerial=false)
{
    const FCollisionObjectQueryParams Solids(ECC_WorldStatic);
    for (int I=0;I<=32;++I)
    {
        const FVector Offset=I==0 ? FVector::ZeroVector :
            FRotator(0,I*137.5,0).Vector()*(670.+100.*I);
        FVector P=Guess+Offset;
        P.Z=BasinTerrain::Height(P.X*.01,P.Y*.01)*100;
        FHitResult Floor;
        if (!M.GetWorld()->LineTraceSingleByObjectType(Floor,P+FVector(0,0,980),P-FVector(0,0,940),
                                                       Solids) || Floor.ImpactNormal.Z<.78) continue;
        P.Z=Floor.ImpactPoint.Z+466;
        if (M.GetWorld()->SweepTestByObjectType(P,P+FVector(0,0,Aerial?5000:500),FQuat::Identity,Solids,
                                                FCollisionShape::MakeCapsule(260,445))) continue;
        return P;
    }
    return Guess;
}

// Recessed lamps, relay poles, transformer bays and armored shear pins use
// nonblocking surfaces so a landing or melee lunge doesn't catch on the prop.
static AActor* Hardware(AAshfallMode& M,FVector At,EOpAction Action,double Yaw)
{
    auto* Actor=M.GetWorld()->SpawnActor<AStaticMeshActor>();
    auto* Root=Actor->GetStaticMeshComponent();
    Root->SetMobility(EComponentMobility::Movable);
    Root->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Root->SetVisibility(false);
    Actor->SetActorLocationAndRotation(At-FVector(0,0,466),FRotator(0,Yaw,0));
    auto* Box=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Tube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Steel=Foundry::Surface(Actor,{.125,.146,.17},.8f,.31f);
    auto* Rubber=Foundry::Surface(Actor,{.022,.026,.031},.31f,.56f);
    auto* Paint=Foundry::Surface(Actor,{.57,.165,.029},.59f,.42f);
    const FLinearColor Glow=Action==Mines || Action==Strike ? FLinearColor(1,.04,.005) :
        Action==Race || Action==Escape ? FLinearColor(1,.47,.055) : FLinearColor(.05,.6,1);
    auto* Lamp=Foundry::Surface(Actor,Glow,.1f,.2f,9.f);
    auto Add=[&](UStaticMesh* Shape,UMaterialInterface* Skin,FVector Pos,FVector Size,double Turn=0)
    {
        auto* Mesh=NewObject<UStaticMeshComponent>(Actor);
        Mesh->SetupAttachment(Root);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(Shape);
        Mesh->SetMaterial(0,Skin);
        Mesh->SetRelativeLocationAndRotation(Pos,FRotator(0,Turn,0));
        Mesh->SetRelativeScale3D(Size*.01);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(Skin!=Lamp);
        Mesh->RegisterComponent();
    };
    if (Action==Mines)
    {
        Add(Tube,Rubber,{0,0,20},{400,400,83});
        Add(Tube,Paint,{0,0,70},{301,301,20});
        Add(Tube,Lamp,{0,0,91},{242,242,22});
        Add(Tube,Steel,{0,0,104},{185,185,34});
        for (int I=0;I<6;++I)
            Add(Box,Lamp,FRotator(0,I*60,0).Vector()*193+FVector(0,0,64),{49,43,33},I*60);
        return Actor;
    }
    if (Action==Race || Action==Escape || Action==Shelling)
    {
        const bool Zone=Action==Shelling;
        for (int I=0;I<(Zone?6:2);++I)
        {
            const FVector P=FRotator(0,90+I*(Zone?60:180),0).Vector()*(Zone?3270.:1260.);
            Add(Tube,Rubber,P+FVector(0,0,40),{148,148,138});
            Add(Tube,Steel,P+FVector(0,0,481),{38,38,832});
            Add(Tube,Lamp,P+FVector(0,0,755),{49,49,265});
            Add(Tube,Paint,P+FVector(0,0,907),{64,64,42});
        }
        return Actor;
    }
    Add(Tube,Rubber,{0,0,-12},{802,802,112});
    Add(Tube,Steel,{0,0,51},{768,768,27});
    for (int I=0;I<12;++I)
        Add(Box,I%3?Paint:Lamp,FRotator(0,I*30,0).Vector()*342+FVector(0,0,68),{36,114,11},I*30);
    if (Action==Strike)
    {
        Add(Tube,Steel,{0,0,192},{440,440,260});
        Add(Tube,Paint,{0,0,351},{500,500,63});
        Add(Tube,Lamp,{0,0,398},{370,370,39});
        Add(Tube,Rubber,{0,0,440},{460,460,58});
        for (int I=0;I<8;++I)
            Add(Box,Rubber,FRotator(0,I*45,0).Vector()*220+FVector(0,0,189),{45,38,280},I*45);
    }
    else if (Action==Guard || Action==Lift)
    {
        const bool High=Action==Lift;
        Add(Box,Steel,{0,0,151},{312,364,166});
        for (int S:{-1,1})
        {
            const FVector P(0,S*125,220);
            Add(Tube,Rubber,P+FVector(0,0,194),{112,112,420});
            for (int K=0;K<8;++K)
                Add(Tube,K%3?Steel:Lamp,P+FVector(0,0,34+K*44),{154,154,19});
            if (High)
            {
                Add(Tube,Steel,P+FVector(0,0,1470),{35,35,2360});
                Add(Tube,Lamp,P+FVector(0,0,2630),{52,52,178});
                Add(Tube,Steel,P+FVector(0,0,2896),{10,10,406});
            }
        }
    }
    else
    {
        Add(Box,Rubber,{0,0,159},{370,304,201});
        Add(Box,Steel,{0,0,279},{402,325,43});
        for (int S:{-1,1})
        {
            Add(Box,Paint,{S*134.,0,164},{61,358,255});
            Add(Box,Lamp,{S*134.,0,291},{37,367,34});
        }
    }
    return Actor;
}
}

void FOperations::Populate(AAshfallMode& Mode)
{
    for (const auto& Job:FieldOrders::Dockets)
        Mode.Jobs.Add({Job.Name,Job.Area,Job.Brief,FieldOrders::Location(Job.Legs[0]),Job.Pay});
}

EOpAction FOperations::Kind() const
{
    return Current ? Current->Action : EOpAction::Hold;
}

void FOperations::RemoveEquipment()
{
    for (const auto& Prop:Equipment)
        if (AActor* Actor=Prop.Get()) Actor->Destroy();
    Equipment.Reset();
    Mines.Reset();
}

void FOperations::Stop(AAshfallMode& M)
{
    if (!Current) return;
    RemoveEquipment();
    // Shells reference their source and target directly. Retire those links
    // before destroying this flight; leave unrelated ordnance intact.
    M.Rounds.RemoveAll([](const FShell& R){
        return (R.Source && R.Source->Site==Site) || (R.Target && R.Target->Site==Site);
    });
    for (int I=M.Band.Num()-1;I>=0;--I)
    {
        ADrifter* R=M.Band[I];
        if (R->Site!=Site) continue;
        if (M.Lock==R) M.Lock=nullptr;
        if (M.Pinned==R) M.Pinned=nullptr;
        M.Band.RemoveAtSwap(I);
        R->Destroy();
    }
    Step=0;
    Current=nullptr;
}

void FOperations::Start(AAshfallMode& M)
{
    Stop(M);
    Point=M.Pilot->GetActorLocation();
    Enter(M,0);
}

void FOperations::Enter(AAshfallMode& M,int32 Stage)
{
    RemoveEquipment();
    Step=Stage;
    Current=&FieldOrders::Dockets[M.Active-10].Legs[Step];
    Deployed=false;
    Armed=false;
    Time=Charge=DamageTaken=0;
    LastHP=M.Pilot->HP;
    Battery=Kind()==EOpAction::Carry ? 6.4f : Kind()==EOpAction::Fight ? 4.f : .82f;
    Previous=Point;
    Point=FieldOrders::Pad(M,FieldOrders::Location(*Current),Kind()==EOpAction::Lift);
    if (Kind()==EOpAction::Lift) Point.Z+=2700;
    if (Kind()==EOpAction::Fight || Kind()==EOpAction::Mines) return;
    const FVector Base=Point-FVector(0,0,Kind()==EOpAction::Lift?2700:0);
    Equipment.Add(FieldOrders::Hardware(M,Base,Kind(),(Point-Previous).Rotation().Yaw));
}

FVector FOperations::Target(const AAshfallMode& M) const
{
    if (Deployed)
    {
        ADrifter* Nearest=nullptr;
        double Best=DBL_MAX;
        for (const auto& R:M.Band)
        {
            if (R->Site!=Site || R->HP<=0) continue;
            const double Distance=FVector::DistSquared(M.Pilot->Center(),R->Center());
            if (Distance<Best) {Nearest=R;Best=Distance;}
        }
        if (Nearest) return Nearest->Center();
    }
    return Point;
}

void FOperations::Deploy(AAshfallMode& M)
{
    Deployed=true;
    const double Bearing=(Point-M.Pilot->GetActorLocation()).GetSafeNormal2D().Rotation().Yaw;
    if (Kind()==EOpAction::Mines)
    {
        // The clusters on the near side put a trap between the pilot and the flight.
        for (int I=0;I<7;++I)
        {
            const double Side=(I-3)*2370.;
            FVector P=Point+FRotator(0,Bearing,0).RotateVector(FVector(I%2?-2700:-5130,Side,0));
            P=FieldOrders::Pad(M,P);
            Mines.Add(P);
            Equipment.Add(FieldOrders::Hardware(M,P,EOpAction::Mines,Bearing));
        }
        M.Notice(TEXT("Red mines  /  bait attackers and stand clear"),false);
    }
    const int Chapter=M.Active/10;
    for (int I=0;Current->Flight[I];++I)
    {
        const char Type=Current->Flight[I];
        const bool Ace=Type>='A' && Type<='Z';
        int32 Fit=0;
        switch (Type)
        {
        case 's': case 'S': Fit=1; break;
        case 'g': case 'G': Fit=2; break;
        case 'b': case 'B': Fit=3; break;
        default: break;
        }
        // The hounds flank from behind. Leaving the road puts both wings
        // on the same bearing and spoils their crossfire.
        const double Spread=M.Active==21 ? 126. : 64.;
        const double Offset=I==0?0.:I==1?-Spread:Spread;
        const FVector Axis=FRotator(0,Bearing+Offset,0).Vector();
        // Try adjacent bearings if a bulkhead separates the flight from
        // the objective. A landing pad needs room for the incoming drop.
        FVector Home;
        for (double Turn:{0.,-30.,30.,-60.,60.,-90.,90.})
        {
            const FVector Landing=Point+Axis.RotateAngleAxis(Turn,FVector::UpVector)*(I?7200.:5630.);
            Home=FieldOrders::Pad(M,Landing,true);
            if (!M.Blocked(Point,Home) && !M.Blocked(Home,Home+FVector(0,0,840))) break;
        }
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* R=M.GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),Home+FVector(0,0,420),
                                                   FRotator(0,Bearing+180,0),Params);
        R->FinishPaint(true,Ace);
        R->BuildKit(Fit);
        const int Bonus=Ace && M.Active%10==9 ? Chapter*65 : 0;
        R->HP=R->MaxHP=(Ace?325.f:129.f)+Chapter*(Ace?56:23)+Bonus+25*(M.Book->Cycle-1);
        R->Site=Site;
        R->Serial=M.Band.Num()+1;
        R->Anchor=Home;
        R->Aggro=true;
        R->Think=1.2f+I*.61f;
        R->Launch=2.6f+I*1.7f;
        R->Drift=-Axis*1200;
        M.Band.Add(R);
        M.FX->Missile(R->Center());
    }
}

void FOperations::Barrage(AAshfallMode& M,float Dt)
{
    // Freeze the aim point on the first flash. Dodge across the circle or
    // raise a shield before the bolt lands. The dish tolerates brief exits.
    if (Kind()==EOpAction::Shelling && FVector::Dist2D(Point,M.Pilot->Center())>6500)
    {
        Armed=false;
        Battery=.82f;
        return;
    }
    Battery-=Dt;
    if (Battery>1.2f) return;
    if (!Armed)
    {
        StrikePoint=M.Pilot->Center()+M.Pilot->Drift*.26;
        Armed=true;
    }
    const FVector Origin=StrikePoint+FVector(650,1300,15800);
    // Concrete roofs break the lock along the transport route.
    if (Kind()==EOpAction::Carry && M.Blocked(Origin,StrikePoint))
    {
        Battery=1.8f;
        Armed=false;
        return;
    }
    if (Battery>0)
    {
        M.FX->BeamCharge(Origin,StrikePoint,1.f-Battery/1.2f);
        return;
    }
    const bool Hit=FVector::Dist(StrikePoint,M.Pilot->Center())<1570;
    M.FX->BeamFire(Origin,StrikePoint,Hit && M.Pilot->Guard);
    M.FX->Blast(StrikePoint-FVector(0,0,442),1.24f);
    if (Hit) M.Damage(M.Pilot,24,Origin);
    Battery=Kind()==EOpAction::Carry ? 6.4f : Kind()==EOpAction::Fight ? 4.8f : 3.8f-.28f*(M.Active/10);
    Armed=false;
}

FString FOperations::Order(const AAshfallMode& M) const
{
    if (!Current) return {};
    const int Count=FieldOrders::Dockets[M.Active-10].Count;
    const FString Prefix=FString::Printf(TEXT("%d/%d  %s  /  "),Step+1,Count,Current->Task);
    const int Left=FMath::Max(0,FMath::CeilToInt(Current->Seconds-Time));
    const int Percent=FMath::FloorToInt(100*Charge/FMath::Max(1.f,Current->Seconds));
    switch (Kind())
    {
    case EOpAction::Hold: return Prefix+FString::Printf(TEXT("Park <18 m  %d%%"),Percent);
    case EOpAction::Guard: return Prefix+FString::Printf(TEXT("Shield <18 m  %d%%"),Percent);
    case EOpAction::Lift: return Prefix+FString::Printf(TEXT("Lift 27 m  %d%%"),Percent);
    case EOpAction::Strike: return Prefix+TEXT("Punch  <19 m");
    case EOpAction::Carry: return Prefix+FString::Printf(TEXT("%s  %d%%"),Armed?TEXT("Dodge!"):TEXT("Cargo"),FMath::CeilToInt(100.f-2.5f*DamageTaken));
    case EOpAction::Shelling:
        return Prefix+FString::Printf(TEXT("%s %02ds"),Armed?TEXT("Dodge!"):TEXT("33 m"),FMath::CeilToInt(Current->Seconds-Charge));
    case EOpAction::Race: return Prefix+FString::Printf(TEXT("Boost  %02ds"),Left);
    case EOpAction::Escape: return Prefix+(Left?FString::Printf(TEXT("Blast  %02ds"),Left):FString(TEXT("Regroup")));
    case EOpAction::Fight:
    case EOpAction::Mines:
        if (Armed) return Prefix+TEXT("Incoming!");
        if (M.Active==29 && Deployed && Kind()==EOpAction::Fight && M.Remaining(Site)>1)
            for (const auto& R:M.Band)
                if (R->Site==Site && R->Ace && R->HP>0) return Prefix+TEXT("Cut repair links");
        return Prefix+(Deployed?FString::Printf(TEXT("%d left"),M.Remaining(Site)):FString(TEXT("Approach")));
    }
    return Prefix;
}

bool FOperations::Tick(AAshfallMode& M,float Dt)
{
    if (!Current) return false;
    ADrifter& P=*M.Pilot;
    const FVector Position=P.GetActorLocation();
    const double Distance=FVector::Dist(Position,Point);
    const double Flat=FVector::Dist2D(Position,Point);
    Time+=Dt;
    const float Duration=Current->Seconds;
    bool Done=false;
    switch (Kind())
    {
    case EOpAction::Fight:
    case EOpAction::Mines:
        if (!Deployed && Flat<19100) Deploy(M);
        if (!Deployed) return false;
        if (Kind()==EOpAction::Fight && M.Active%10==9)
        {
            // Each district commander has a different counter. The chief
            // fires paired salvos. Escorts repair the captain. The marshal
            // calls down strikes once his outriders have fallen.
            for (auto& R:M.Band)
            {
                if (R->Site!=Site || R->HP<=0 || !R->Ace || R->Stun>0) continue;
                if (M.Active==19)
                {
                    // Launch only resets upward after the AI fires. Never
                    // retrigger while the cooldown is held behind cover.
                    if (R->Launch>Battery && !R->Guard) M.Combat(R,&P,true);
                    Battery=R->Launch;
                }
                if (M.Active==29 && R->HP<R->MaxHP)
                {
                    for (auto& Wing:M.Band)
                    {
                        if (Wing->Site!=Site || Wing->HP<=0 || Wing->Ace || Wing->Stun>0 ||
                            FVector::Dist(R->Center(),Wing->Center())>16000 ||
                            M.Blocked(R->Center(),Wing->Center())) continue;
                        R->HP=FMath::Min(R->MaxHP,R->HP+Dt*23.f);
                        M.FX->Tracer(Wing->Center(),R->Center(),false);
                    }
                }
                if (M.Active==39 && Step==5 && M.Remaining(Site)==1 &&
                    FVector::Dist(R->Center(),P.Center())<25500)
                    Barrage(M,Dt);
            }
        }
        for (int I=Mines.Num()-1;I>=0;--I)
        {
            const FVector At=Mines[I];
            bool Trigger=FVector::Dist(At,Position)<1460;
            for (auto& R:M.Band)
                if (R->Site==Site && R->HP>0 && FVector::Dist(At,R->Center())<1460)
                    Trigger=true;
            if (!Trigger) continue;
            M.FX->Blast(At,1.87f);
            if (FVector::Dist(At,Position)<2050) M.Damage(&P,32,At);
            for (auto& R:M.Band)
                if (R->Site==Site && R->HP>0 && FVector::Dist(At,R->Center())<2260)
                {
                    R->Stun=1.9f;
                    R->Guard=false;
                    M.Damage(R,192,At);
                }
            if (Equipment[I].IsValid()) Equipment[I]->Destroy();
            Equipment.RemoveAtSwap(I);
            Mines.RemoveAtSwap(I);
        }
        Done=M.Remaining(Site)==0;
        break;
    case EOpAction::Race:
        if (Time>Duration)
        {
            Enter(M,Step-1);
            M.Notice(TEXT("Window missed  /  reset at previous post"),false);
            return false;
        }
        Done=Flat<1890 && FMath::Abs(Position.Z-Point.Z)<3300;
        break;
    case EOpAction::Carry:
        Barrage(M,Dt);
        DamageTaken+=FMath::Max(0.f,LastHP-P.HP);
        LastHP=P.HP;
        if (DamageTaken>=40)
        {
            Enter(M,Step-1);
            M.Notice(TEXT("Cargo cradle breached  /  return to pickup"),false);
            return false;
        }
        Done=Distance<2050;
        break;
    case EOpAction::Escape:
        Done=Distance<2680;
        if (Time-Dt<Duration && (Time>=Duration || Done))
        {
            const FVector Axis=(Point-Previous).GetSafeNormal2D();
            M.FX->Blast(Previous,3.7f);
            M.FX->FireFront(Previous-FVector(0,0,380),Axis*9700.,4100.f);
            if (FVector::Dist(Position,Previous)<9500)
            {
                M.Damage(&P,62,Previous);
                P.Shake=1.6f;
            }
        }
        break;
    case EOpAction::Strike:
        // Same contact window as AAshfallMode::Drive (including slow frames).
        Done=Distance<1900 && P.Pulse<=.455f && P.Pulse>=.39f &&
            (Flat<500 || ((Point-Position).GetSafeNormal2D()|P.GetActorForwardVector())>.35);
        if (Done) M.FX->Blast(Point,.97f);
        break;
    case EOpAction::Shelling:
        Barrage(M,Dt);
        if (Distance<3300) Charge+=Dt;
        Done=Charge>=Duration;
        break;
    case EOpAction::Hold:
    case EOpAction::Guard:
    case EOpAction::Lift:
    {
        const bool Contact=Kind()==EOpAction::Lift ? !P.Ground && Flat<2480 && Position.Z>=Point.Z-100 :
            Distance<1850 && (Kind()==EOpAction::Guard?P.Guard:P.Ground && P.Drift.Size2D()<400);
        Charge=FMath::Max(0.f,Charge+Dt*(Contact?1.f:-.41f));
        Done=Charge>=Duration;
        break;
    }
    }
    if (!Done || P.HP<=0) return false;
    if (Kind()==EOpAction::Guard || Kind()==EOpAction::Lift || Kind()==EOpAction::Hold)
        M.FX->Shield(Point,1100);
    if (Step+1==FieldOrders::Dockets[M.Active-10].Count) return true;
    Enter(M,Step+1);
    if (Kind()==EOpAction::Carry) M.Notice(TEXT("Cradle locked  /  40 armor damage breaks seal"));
    else if (Kind()==EOpAction::Shelling) M.Notice(TEXT("Incoming fire  /  dodge or shield inside the ring"),false);
    else if (Kind()==EOpAction::Escape) M.Notice(TEXT("Detonation armed  /  clear 95 m"),false);
    else M.FX->Chime();
    return false;
}
