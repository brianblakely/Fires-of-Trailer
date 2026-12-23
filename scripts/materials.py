"""Rebuild the Foundry master materials in the Unreal editor."""
import unreal as u

library = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
folder = '/Game/Foundry'

def begin(name, lit=False, transparent=False):
    global mat, row
    path = folder + '/' + name
    mat = (assets.load_asset(path) if assets.does_asset_exist(path)
           else u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew()))
    library.delete_all_material_expressions(mat)
    row = -600
    if not lit:
        mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    if transparent:
        mat.set_editor_property('blend_mode', u.BlendMode.BLEND_TRANSLUCENT)

def node(kind, x=-1100, y=None, **values):
    global row
    if y is None:
        y = row
        row += 190
    n = library.create_material_expression(mat, getattr(u, 'MaterialExpression'+kind), x, y)
    for key, value in values.items():
        n.set_editor_property(key, value)
    return n

def scalar(name, value):
    return node('ScalarParameter', parameter_name=name, default_value=float(value))

def tint():
    return node('VectorParameter', parameter_name='Color', default_value=u.LinearColor(.1,.12,.15,1))

def wire(src, dst, pin):
    assert library.connect_material_expressions(src, '', dst, pin), pin

def output(src, prop):
    assert library.connect_material_property(src, '', getattr(u.MaterialProperty,'MP_'+prop)), prop

def custom(title, y, source, dim=3, **connections):
    inputs = []
    for key in connections:
        item = u.CustomInput()
        item.set_editor_property('input_name', key)
        inputs.append(item)
    n = node('Custom', -670, y, inputs=inputs, description=title, code=source,
             output_type=getattr(u.CustomMaterialOutputType, 'CMOT_FLOAT'+str(dim)))
    for key, value in connections.items():
        wire(value, n, key)
    return n

def finish():
    if mat.get_name() in ('M_Rime', 'M_Vapour', 'M_Ion', 'M_Cinder'):
        library.set_material_usage(mat, u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    errors = library.recompile_material(mat)
    if errors:
        raise RuntimeError(str(errors))
    assert assets.save_loaded_asset(mat, False)

noise = """
struct Weather {
 float hash(float2 p) {
    float3 q = frac(p.xyx*float3(.1031,.103,.0973));
    q += dot(q,q.yzx+33.33);
    return frac((q.x+q.y)*q.z);
 }
 float n(float2 p) {
    float2 i=floor(p), f=frac(p); f=f*f*(3.-2.*f);
    return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),lerp(hash(i+float2(0,1)),hash(i+1.),f.x),f.y);
 }
 float fb(float2 p) {
    float a=0., w=.51;
    [unroll] for (int k=0;k<6;k++) {
        a += w*n(p); w*=.5;
        p=mul(float2x2(1.68,1.29,-1.29,1.68),p)+9.83;
    }
    return a;
 }
};
Weather w;
"""
begin('M_Rime', lit=True)
c = tint()
world, normal = node('WorldPosition'), node('PixelNormalWS')
wear = custom('Oxide, run-off and wind-scoured ice', -670, noise + """
float3 b=abs(N);
float3 localPos=P-Origin*Chassis;
float2 p=b.z>.68?localPos.xy:(b.x>b.y?localPos.yz:localPos.xz);
float ice = w.fb(p*float2(.00058,.0016));
float patina = w.fb(p*.021);
float grit = lerp(w.n(p*.32),.5,saturate(length(fwidth(p))*.067));
float streak = w.n(p*float2(.047,.0014));
float roof=(1.-smoothstep(17200.,18750.,abs(P.x-64850.)))*(1.-smoothstep(6600.,7700.,abs(P.y+56000.)))*(1.-smoothstep(5900.,6650.,P.z));
float frost=smoothstep(.72,1.,N.z)*Icing*saturate(ice*2.75+patina*.61+grit*.18-1.08)*(1.-roof);
float glacier=smoothstep(115000.,152000.,length(P.xy))*(1.-Chassis)*Icing;
float drift=sin(p.x*.037+p.y*.011+ice*20.+patina);
frost=lerp(frost,smoothstep(.5,.96,N.z+ice*.24+patina*.16+drift*.037),saturate(glacier));
float ridge=1.-smoothstep(.12,.43,abs(frac((localPos.z+streak*14.+ice*250.)*.0047)-.5));
float pits=saturate((.42-patina)*6.)*.46 + saturate((grit-.76)*5.)*.35;
float gritFade=saturate(1.-length(fwidth(p))*.068);
float2 slice=abs(frac((p+float2(14.,79.))/lerp(float2(450.,225.),float2(99.,149.),Chassis))-.5);
float mill=smoothstep(.49,.50,max(slice.x,slice.y))*(1.-Chassis)*smoothstep(.4,.08,frost)*(1.-glacier);
float gouge=smoothstep(.76,.99,w.n(float2(p.x+p.y*.28,p.y*.022)*1.84))*gritFade;
float grime = (.45+ice*.64+streak*.4-pits)*(.54+.84*patina)*(1.-mill*.5);
grime+=gouge*1.1+Chassis*smoothstep(.7,.94,grit)*.34;
grime=lerp(grime,grime*(.64+.54*ice+.28*ridge+.06*drift),glacier);
float bevel=saturate(.55*length(fwidth(N)))*gritFade;
grime+=Chassis*(bevel*(1.+patina)*1.95+smoothstep(.74,.84,streak)*.35);
float oil=.28*roof*smoothstep(.35,.76,ice+.24*patina);
return float3(grime*(1.-oil), frost, saturate(streak*.24+patina*.48+grit*.32+mill*.21-oil-gouge*.45));
""", P=world, N=normal, Icing=scalar('Snow',1),Origin=node('ObjectPositionWS'),Chassis=scalar('Rig',0))
base = custom('Steel and powder', -275, """
float3 tint = C.rgb*D.x;
float rust = smoothstep(.18,.04,D.z) * saturate(1.-D.y);
return lerp(lerp(tint, float3(.098,.051,.032), rust*.72), float3(.41,.49,.58)*D.x,D.y);
""", C=c, D=wear)
output(base,'BASE_COLOR')
output(custom('Ice is a dielectric', 20, 'return M*(1.-D.y);',1,D=wear,M=scalar('Metal',.55)), 'METALLIC')
output(custom('Abrasion',265,'return clamp(lerp(R,.68,D.y)+.74*(D.z-.58),.12,.95);',1,D=wear,R=scalar('Rough',.48)), 'ROUGHNESS')
output(custom('Pitted mill finish',775, noise+"""
float3 offset=(P-O*FrameRig);
float2 uv=offset.xy+offset.z*float2(.43,.71);
float2 dx=ddx(uv), dy=ddy(uv);
float aa=1.-smoothstep(2.,31.,max(length(dx),length(dy)));
float chisel=w.n(uv*.18)+.5*w.n(uv*.86);
float2 slope=float2(w.n((uv+float2(.96,0))*.18),w.n((uv+float2(0,.96))*.18))-w.n(uv*.18);
float2 rivulet=float2(w.n(uv*.024),w.n(uv*.024+4.5))-.5;
float2 delta=slope*(chisel+.12)*.46*aa+rivulet*.13;
return normalize(float3(delta,1.));
""",P=world,O=node('ObjectPositionWS'),FrameRig=scalar('Rig',0)),'NORMAL')
output(custom('Lamp',515,'return C.rgb*G;',C=c,G=scalar('Glow',0)),'EMISSIVE_COLOR')
finish()

begin('M_Vapour', transparent=True)
billows=custom('Turbulent combustion',-1060,noise+"""
float2 p=(Wp.xy+Wp.z*float2(.72,-.93))*.0052+float2(T*.43,T*1.17);
float2 f2=Wp.yz*.007+Wp.x*float2(.001,.003)+float2(T*.1,-T*1.4);
p+=.39*float2(w.n(f2*1.45),w.n(p*1.84));
float v=.55*w.fb(p)+.45*w.fb(f2);
float curling=w.n(p*4.7+v*5.6);
float sparks=w.n(p*18.6+v*4.);
return saturate(v*.76+curling*.31+sparks*.23-.12);
""",1,Wp=node('WorldPosition'),T=node('Time'))
output(custom('Blackbody and burning soot',-580,"""
float core=smoothstep(.28,.69,Cell);
float3 c=lerp(float3(.018,.007,.004),C.rgb,core*core);
float3 hot=lerp(c,float3(1.,.72,.42),smoothstep(.67,.985,Cell));
return G*lerp(C.rgb,hot*(.084+core*1.92),Flame);
""", C=tint(),G=scalar('Glow',1), Cell=billows,Flame=scalar('Plasma',0)),'EMISSIVE_COLOR')
a = custom('Particle falloff', -170, noise + """
float facing=saturate(dot(N,V));
float veil=smoothstep(.03,.95,facing+vapor*.95-.565);
if (Soft<0.) return Alpha*(.28+32.*pow(1.-facing,3.2)+pow(vapor,6.)*14.);
return saturate(Alpha*lerp(1.,veil*veil*(.38+vapor*1.12),Soft));
""",1, Alpha=scalar('Opacity',.3), Soft=scalar('Feather',0),N=node('PixelNormalWS'),
           V=node('CameraVectorWS'),vapor=billows)
fade = node('DepthFade',-300,0,fade_distance_default=100.)
wire(a,fade,'Opacity')
output(fade, 'OPACITY')
finish()

# The shell and rolling combustor share one evaluation of the density field
# between light output and opacity. Depth intersections dissolve into the deck.
def scatter(field, fade_distance):
    output(custom('Radiant flux', -350, 'return F.rgb*G;', F=field,
                  G=scalar('Glow', 1)), 'EMISSIVE_COLOR')
    density = custom('Optical thickness', -120, 'return saturate(F.a*A);', 1,
                     F=field, A=scalar('Opacity', 1))
    fade = node('DepthFade', -250, 40, fade_distance_default=fade_distance)
    wire(density, fade, 'Opacity')
    output(fade, 'OPACITY')
    finish()

begin('M_Ion', transparent=True)
ion = custom('Advecting plasma and caustics', -680, noise+"""
float3 normalDir=normalize(N);
float mu=saturate(dot(normalDir,V));
float timeStep=T*.83+Phase;
float3 c=normalDir*5.14+float3(Phase,0.,-timeStep*.63);
float2 a=c.xy+c.z*float2(.72,-.39);
float2 b=c.yz+c.x*float2(-.51,.88);
float2 drift=float2(w.n(a+.24*timeStep),w.n(b-.31*timeStep))-.5;
float2 p=a+1.42*drift+.19*sin(b*2.45-timeStep);
float2 q=b-1.75*drift.yx+.14*cos(a*2.83+timeStep);
float2 warp=float2(w.n(p*2.1),w.n(q*2.19))-.5;
float eddy=w.fb(p*1.65+.59*warp)+w.n(q*3.7-.87*warp)*.33;
float filaments=w.n(q*9.8+warp*3.8);
float dust=w.n(p*37.+eddy*7.);
float ridge=abs(eddy+filaments*.079-.735);
float sharp=1.-smoothstep(.003,.037+min(.074,fwidth(ridge)),ridge);
float fiber=sharp*sharp*smoothstep(.28,.82,filaments);
float micro=smoothstep(.68,.94,dust)*(1.-smoothstep(.15,1.4,length(fwidth(p))));
float rim=pow(1.-mu,1.49);
float foam=saturate(eddy*1.71-.58+filaments*.26);
float mist=saturate(.026+rim*.84+pow(foam,3.)*.26+fiber*.47+micro*.13);
float alpha=mist*smoothstep(.04,.36,mu+.17*(foam-.45));
float3 water=lerp(float3(.006,.057,.14),float3(.044,.51,1.39),foam);
float3 ice=float3(.15,.75,1.48)*(.13+1.55*rim+3.3*fiber+1.42*micro);
return float4(water+ice,alpha);
""",4,N=node('PixelNormalWS'),V=node('CameraVectorWS'),T=node('Time'),Phase=scalar('Phase',0))
scatter(ion, 45.)

begin('M_Cinder', transparent=True)
burn = custom('Rolling fuel and luminous reaction front', -680, noise+"""
float3 normalDir=normalize(N);
float mu=saturate(dot(normalDir,V));
float3 c=normalDir*1.78+Wp*.00136-float3(T*.13,-T*.09,T*1.6);
float2 a=c.xy+c.z*float2(.46,-.81);
float2 b=c.yz+c.x*float2(-.63,.71);
float2 curl=float2(w.n(a+T*.48),w.n(b-T*.45))-.5;
float2 p=a+1.21*curl+float2(.16,-.33)*T;
float2 q=b-1.46*curl.yx;
float large=w.n(p)*.53+w.n(q*1.64)*.47;
float2 flow=float2(w.n(p*2.3),w.n(q*2.1))-.5;
float medium=w.n(q*4.1+flow*1.78);
float fine=w.n(p*10.7-flow*4.3+medium*1.24);
float detail=w.n(q*26.+fine*3.7);
float heat=.52*large+.29*medium+.13*fine+.06*detail;
float cloud=mu+.92*(large-.5)+.54*(medium-.5)+.36*(fine-.5);
float density=smoothstep(.035,.43,cloud)*smoothstep(0.,.18,mu);
float flame=smoothstep(.26,.75,heat);
float turbulent=1.-smoothstep(.008,.086,abs(heat-.58));
float edge=1.-smoothstep(.035,.27,abs(cloud-.30));
float fronts=(edge*(.7+.73*medium)+.72*turbulent)*(.5+.89*fine);
float3 coal=lerp(float3(.021,.011,.009),float3(2.85,.38,.018),flame*flame);
float3 gold=float3(5.8,2.21,.46)*fronts;
float3 flash=float3(12.,7.4,3.8)*smoothstep(.73,1.58,fronts+.49*flame);
float3 flux=(coal+gold+flash)*Burn*float3(.72,.61,.49);
float soot=saturate((heat-.23)*2.8);
return float4(flux+float3(.029,.022,.018),density*(.63+.36*soot));
""",4,N=node('PixelNormalWS'),V=node('CameraVectorWS'),T=node('Time'),
              Wp=node('WorldPosition'),Burn=scalar('Burn',1))
scatter(burn, 72.)

begin('M_CinderSky')
mat.set_editor_property('two_sided',True)
mat.set_editor_property('is_sky',True)
output(custom('Stratosphere', -270, noise+"""
float3 d=-normalize(V);
float h=max(d.z,0.);
float2 p = d.xy/(h+.075);
float2 q = p*float2(.65,.85)+float2(-3.27,11.81)+float2(.004*T,.001*T);
float bank = w.fb(q);
float f=w.fb(q*2.74+bank*2.2);
float curl=w.fb(q*7.+float2(f,bank)*1.5);
float dens=saturate(bank*.67+f*.33+curl*.22-.12);
float sun=saturate(dot(d,normalize(float3(.94,-.32,.26))));
float3 sky=lerp(float3(.19,.28,.42),float3(.032,.046,.081),h);
float3 cloud=lerp(float3(.54,.66,.85),float3(.021,.032,.060),smoothstep(.20,.68,dens));
float3 air=lerp(sky,cloud,smoothstep(.13,.38,f));
float stream=w.fb(q*float2(2.7,4.8)+float2(.013*T,f*2.7));
float wisps=smoothstep(.47,.81,stream+.27*(curl-.5));
air=air*(.51+.33*stream)+wisps*float3(.27,.34,.38);
float flash=smoothstep(.4,.83,f)*pow(saturate(1.-abs(curl-.55)),28.);
air+=float3(.59,.092,.16)*flash*smoothstep(.035,.25,h);
air+=float3(1.,.87,.68)*(.11*pow(sun,8.)+.34*pow(sun,90.)+.52*pow(sun,2200.))*saturate(1.56-2.*dens);
return lerp(float3(.31,.42,.54),air,smoothstep(.0,.19,h));
""", V=node('CameraVectorWS'),T=node('Time')), 'EMISSIVE_COLOR')
finish()

begin('M_Rangefinder')
output(custom('Coated objective and concentric emitter',-220, """
float3 q=Wp-Lens.rgb;
float r=length(q)/5.97;
float inner=saturate(1.-r*r);
float pulse=.98+.08*sin(37.*T)+.04*cos(91.*T);
float falloff=exp(-7.2*r*r);
float glass=(.45+.5*cos(118.*r+sin(r*68.)*.8))*inner;
float aperture=(1.-smoothstep(.32,.335,r))+exp(-abs(r-.42)*80.);
float rim=exp(-abs(r-.74)*58.)+.6*exp(-abs(r-.867)*63.);
float3 red=float3(1.,.003,.001);
float3 emission=red*(.08+falloff*(5.+glass)+rim*.66+glass*.65);
emission+=float3(1.,.045,.014)*aperture*4.;
emission+=float3(1.,.84,.73)*exp(-58.*r*r)*7.;
float reflectance=1.-saturate(dot(V.xyz,N.xyz));
emission+=float3(.07,.11,.13)*reflectance;
return (r<1.1 ? emission*pulse : red*2.4)*Glow;
""",Wp=node('WorldPosition'),Lens=node('VectorParameter',parameter_name='Lens',default_value=u.LinearColor(0,0,0,1)),
           N=node('PixelNormalWS'),V=node('CameraVectorWS'),Glow=scalar('Glow',1),T=node('Time')),'EMISSIVE_COLOR')
finish()

# Give the close orbital shell depth priority over the map's weather sky.
begin('M_Corona')
mat.set_editor_property('two_sided',True)
mat.set_editor_property('is_sky',False)
output(custom('Ignition front', -280, noise+"""
float3 ray=-normalize(V);
float2 uv=ray.yz/max(.05,ray.x);
float2 texel=abs(ddx(uv))+abs(ddy(uv));
float grain=w.hash(floor(uv*1350.+floor(T*24.)*9.7));
if(T<16.) {
    // Transient plasma filaments unravel over the old launch platforms.
    float x=uv.x,y=uv.y+.094;
    float z=max(.003,-y);
    float time=T*.165;
    float2 loc=float2(x,y);
    float2 p=float2(10.*x,34.*y);
    float wind=w.fb(p*.53+float2(time*.21,0));
    float swells=w.fb(p+3.*wind+float2(0,-time));
    float tangle=w.fb(p*3.+float2(swells,wind)*6.-float2(0,2.*time));
    float detail=w.fb(p*11.+5.*tangle);
    float feather=swells*.5+.37*tangle+.13*detail;
    float width=.004+.008*wind+.0008*T;
    float ground=y-(feather-.47)*.047;
    float heat=exp(-abs(ground)/width)*(.43+pow(1.66*feather,6.));
    float back=exp(-abs(ground)*11.)*pow(wind,2.);
    float plume=0.;
    [unroll] for (int i=0;i<7;++i) {
        float height=i==0?.326:i==1?.102:.041+.038*w.hash(float2(i,1));
        float side=i==0?.057:i==1?-.052:(i-4)*.086;
        float u=y/height;
        float width0=i==0?.013:.005;
        float arc=x-side-(side*3.+.062*sin(11.*side))*y+.021*y*cos(24.*y+time)+(wind-.5)*.019;
        float fil=w.fb(float2(arc*91.,u*3.9-time*2.)+swells*.89);
        float curl=(fil-.5)*.022+sin(26.*u-time*6.)*.0028;
        float tide=abs(arc+curl);
        float bright=exp(-tide/width0)*(.16+pow(1.73*fil,7.));
        plume+=bright*smoothstep(-.012,.08,u)*(1.-smoothstep(.08,.64+T*.035,u));
    }
    float3 red=float3(1.,.042,.072);
    float center=exp(-length(loc*float2(.88,1.55))*23.);
    float3 color=red*(.186*back+.52*heat+.98*plume)+float3(.074,.028,.050)*back;
    color+=float3(.53,.039,.074)*exp(-length(float2(x*.63,y*1.7))*7.)*(wind+.2);
    color+=float3(1.,.28,.147)*(.82*heat*heat+.15*plume)*exp(-abs(x)*4.5);
    color+=float3(1.,.55,.35)*center*(.46+5.*heat+min(12.,.003/(.00002+dot(loc,loc))));
    color+=float3(.81,.08,.11)*exp(-abs(y)*340.)*.44;
    // The reflected column breaks up across thousands of roofs, seams and tanks.
    float2 plane=float2(x,1.)/z*float2(.79,1.52)+float2(.28,-.07*T);
    float2 deck=plane*float2(5.,3.);
    float2 edge=abs(frac(deck)-.5);
    float gap=step(max(edge.x,edge.y),.46);
    float gloss=w.hash(floor(deck));
    float joints=w.n(plane*float2(4.,13.));
    float grit=w.fb(plane*float2(2.,5.));
    float reflect=pow(saturate(.45*gloss+.44*grit+.46*joints),6.)*(.23+gap);
    float path=exp(-abs(x)*31./(1.+z*4.));
    float3 wet=float3(.77,.32,.32)*reflect*(.16+1.94*path)*exp(-z*11.);
    wet+=float3(.28,.071,.096)*exp(-z*16.)*(.19+gloss*grit);
    wet+=float3(.16,.08,.11)*grit*gap*gloss*gloss;
    wet+=float3(.5,.2,.11)*smoothstep(.94,.998,w.hash(floor(plane*28.)))*gloss*.14;
    color=lerp(color,wet,smoothstep(.001,.009,-y));
    [unroll] for(int k=0;k<3;k++) {
        float s=x*float(130-k*32);
        float h=w.hash(float2(floor(s),k+3));
        float tower=.001-.011*k+(.005+.027*pow(abs(x)*2.,3.))*h;
        tower+=.008*step(abs(frac(s)-.42),.046)*step(.77,h);
        float roof=step(y,tower)*step(tower-.005-.002*k,y);
        float pier=step(abs(frac(s)-.44),.11)*step(y,tower)*step(-.006-.016*k,y);
        color*=1.-max(roof,pier)*(.46+.49*abs(x))*smoothstep(.02,.44,abs(x));
    }
    return color*(.92+.16*grain)*smoothstep(.7,4.4,T)*(.52+.052*T);
}
// An expanding shock boundary curls around a dark moon. The angular radius
// comes from the ray intersection, so the bright limb stays fixed on the disc.
float t=T-21.25;
float2 q=uv*float2(1.,1.12);
float2 p=float2(q.x*1.8,q.y*4.1-q.x*1.7)+float2(-t*.012,2.34);
float2 bend=float2(w.fb(p*2.6),w.fb(p*2.7+24.))-.5;
float coarse=w.fb(p*3.2+bend*4.);
float ridges=w.fb(p*9.6+bend*5.5+coarse*3.);
float foam=w.fb(p*39.+bend*14.+ridges*4.);
float peaks=w.fb(p*114.+foam*4.);
float glow=.49*coarse+.26*ridges+.18*foam+.14*peaks;
float2 c=q-float2(.063,.286);
float spiral=length(c*float2(.71,1.));
float frontLine=spiral-.386-.005*t-(glow-.54)*.145;
float arch=q.y-q.x*.41-.262-(glow-.56)*.24+q.x*q.x*.21;
float heat=exp(-abs(frontLine)*77.)*.87+exp(-abs(arch)*38.)*1.35;
float vein=exp(-abs(glow-.508)*66.)+.6*exp(-abs(glow-.623)*98.);
float sparks=pow(saturate(foam*.75+peaks*.67),7.)*1.8;
float gas=smoothstep(-.03,-.18,frontLine)*smoothstep(.28,.02,arch);
float3 color=float3(.006,.001,.004)*glow;
float hot=(gas*(.12+vein*.7)+heat)*(.055+sparks*2.5);
color+=float3(1.6,.022,.056)*hot+float3(1.7,.51,.081)*hot*hot*.76;
color+=gas*float3(1.6,.002,.034)*pow(saturate(glow*1.54),8.)*(.09+.035*t);
color+=exp(-abs(arch)*13.)*float3(.46,.023,.043);
color+=float3(1.,.64,.32)*exp(-abs(arch)*39.)*(.24+sparks*2.);
color+=float3(1.,.58,.34)*exp(-8.*length((q-float2(.31,.38))*float2(.94,1.66)))*max(.28,37.-t*5.);
color+=.42*smoothstep(.9996,1.,w.hash(floor(uv*690.)));
float3 center=float3(1.,-.164+.0022*t,.155);
float radius=.064;
float3 cp=ray*dot(center,ray)-center;
float d=length(cp)/radius;
float flare=pow(saturate(dot(cp/max(.001,length(cp)),normalize(float3(-.03,.91,.41)))),5.);
if (d<1.) {
    float3 n=cp/radius-ray*sqrt(saturate(1.-d*d));
    float2 crust=n.yz*3.+n.x*float2(.49,.76)+t*.026;
    float veins=w.fb(crust*2.8+w.fb(crust*1.3)*3.);
    float plates=w.fb(crust*16.+veins*7.);
    float cracks=smoothstep(.61,.89,veins*.64+plates*.49);
    color=float3(.012,.003,.008)*plates+float3(.32,.032,.011)*cracks*cracks;
    color+=float3(.8,.12,.023)*pow(d,8.)*(.2+flare*2.)*plates;
}
color+=float3(.98,.25,.041)*exp(-abs(d-1.)*13.)*(.31+4.*flare);
color+=float3(1.,.69,.4)*exp(-abs(d-1.)*55.)*(.31+16.*flare);
float fall=abs(q.x+.098-.0022*t+1.14*pow(max(0.,.18-q.y),1.6)+(glow-.5)*.094);
color+=float3(1.,.42,.1)*exp(-fall*135.)*smoothstep(.196,.13,q.y)*smoothstep(-.23,.08,q.y)*(1.+sparks*6.);
[unroll] for(int j=0;j<4;j++) {
    float2 axis=uv-float2(.09+(j-1.6)*.22,.022-.087*((j+1)%3));
    float gleam=exp(-length(axis)*113.);
    float streak=exp(-abs(axis.y+.41*axis.x)*1200.-abs(axis.x)*14.);
    float pulse=.21+pow(saturate(cos(t*1.4+3.8*j)),12.);
    color+=float3(1.,.036,.068)*pulse*(2.*gleam+streak+pow(gleam,6.)*37.);
}
color+=float3(.39,.002,.041)*gas*pow(saturate(glow*1.51),5.);
return color*float3(1.12,.88,1.14)*(.95+.1*grain);

""", V=node('CameraVectorWS'),T=scalar('Front',0)), 'EMISSIVE_COLOR')
finish()
