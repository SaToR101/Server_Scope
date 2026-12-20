#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
constexpr float pi=3.14159265f, inf=10000, scale=70, waveBreak=1.6f, tilt=.8660254f;
constexpr int W=1920,H=1080,halfX=28,halfY=17;
constexpr float launch=.21f,flight=.55f,reflexDuration=1.35f;
float minf(float a,float b){return a<b?a:b;}
float maxf(float a,float b){return a>b?a:b;}
float clamp(float a,float l=0,float h=1){return minf(h,maxf(l,a));}
unsigned seed=1327;
float rnd(){seed=1664525*seed+1013904223;return (seed>>8)/16777216.f;}
struct V{
 float x=0,y=0;
 V operator+(V b)const{return {x+b.x,y+b.y};}
 V operator-(V b)const{return {x-b.x,y-b.y};}
 V operator*(float b)const{return {x*b,y*b};}
 float dot(V b)const{return x*b.x+y*b.y;}
 float len()const{return sqrtf(dot(*this));}
 V unit()const{return len()<.0001f?V{1,0}:*this*(1/len());}
 V side()const{return {-y,x};}
 V rot(float a)const{return *this*cosf(a)+side()*sinf(a);}
};
float smooth(float x){x=clamp(x);return x*x*(3-2*x);}
struct Options{
 int zoom=1,follow=1,shake=2,detail=1,music=3,effects=4;
 float scalePx()const{return scale+(zoom-1)*10;}
} options;
void adjust(int item){
 switch(item){
  case 20:options.detail^=1;break;
  case 21:options.zoom=(options.zoom+1)%3;break;
  case 22:options.follow=(options.follow+1)%3;break;
  case 23:options.shake=(options.shake+1)%3;break;
  case 24:options.music=(options.music+1)%5;break;
  case 25:options.effects=(options.effects+1)%5;break;
 }
}
struct Camera{
 V pos,velocity;
 float zoom=1;
 void follow(V hero,V aim,float dt,V opponent,float weight,bool holdZoom=false,V bounds={halfX,halfY},bool farAim=false){
  V span=opponent-hero;
  float screenFit=minf(1500/maxf(.1f,fabsf(span.x)),670/maxf(.1f,tilt*fabsf(span.y)));
  float widen=clamp(1-screenFit/options.scalePx(),0,.49f);
  if(!holdZoom)zoom+=(1-weight*widen-zoom)*(1-expf(-dt*6));
  V bias=aim-hero;
  bias=bias*minf(farAim?.43f:.34f,(farAim?8.5f:4.35f)/maxf(.01f,bias.len()));
  V target=hero+bias*(1-weight)+span*(.5f*weight);
  float unit=options.scalePx()*zoom;
  float mx=maxf(0,bounds.x-822/unit),my=maxf(0,bounds.y-358/(unit*tilt));
  target={clamp(target.x,-mx,mx),clamp(target.y,-my,my)};
  // Closed-form critically damped spring, independent of rendering frequency.
  float w=options.follow==0?28:options.follow==1?14:9;
  V error=pos-target,impulse=velocity+error*w;
  float decay=expf(-w*dt);
  pos=target+(error+impulse*dt)*decay;
  velocity=(velocity-impulse*(w*dt))*decay;
  pos.x=clamp(pos.x,hero.x-780/unit,hero.x+780/unit);
  pos.y=clamp(pos.y,hero.y-344/(unit*tilt),hero.y+344/(unit*tilt));
 }
};

V turnToward(V from,V to,float limit){
 float angle=atan2f(from.side().dot(to),from.dot(to));
 return fabsf(angle)<=limit?to:from.rot(angle<0?-limit:limit);
}
struct Motion{
 V velocity,lean,handLag;
 // Ignore small, reversing hand movements for spread only. The actual cursor stays raw.
 float aimTravel(V pixels,float dt){
  handLag=handLag*expf(-22*dt)+pixels;
  float distance=handLag.len();
  if(distance<=10)return 0;
  handLag=handLag*(10/distance);
  return (distance-10)/scale;
 }
 float pivot=0,footwork=0,sprint=0,kneel=0,run=0,phase=0,lift=0,spring=0,speed=0,brake=0;
 void step(V v,float dt){
  float pace=clamp(v.len()/4.9f);
  if(velocity.len()>3&&v.len()<1)brake=1;
  brake=maxf(0,brake-dt*5.5f);
  float blend=1-expf(-dt*(pace>run?19:31));
  lean=lean+(v*.012f-lean)*(1-expf(-dt*11));
  run+=(pace-run)*blend;
  sprint+=(clamp((v.len()-4.9f)/3.7f)-sprint)*blend;
  phase+=dt*(12.1f+3.9f*sprint)*pace;
  if(phase>=2*pi)phase-=2*pi;
  float height=run*(-.044f-.015f*sprint-(.012f+.018f*sprint)*cosf(2*phase-1.28f))-.061f*brake;
  speed+=(lift-height)*9;
  speed-=dt*(280*spring+19*speed);
  spring=clamp(spring+speed*dt,-.027,.027);
  lift=height;velocity=v;
 }
};
struct Box{V p;float w,h;int type;};
struct Enemy{V p,aim;int kind,hp;float cd,lock,hit,phase;V push,waypoint,travel{},rollDir{},heading{};float roll=0,rollCD=0,gait=0,strafe=1;};
struct Bullet{V p,v;float age;};
struct Spark{V p,v;float z,dz,t;unsigned c;};
struct Corpse{V p,v;float t;int kind;};
struct Kind{const char* name;float speed,dist,delay,wind,shot;int hp;unsigned color;};
Kind kinds[]={
 {"СТРЕЛОК",5.5,15,2,.46,11.7,1,0xff4158},{"РЕЙДЕР",8.1,11.5,1.8,.3,10.6,1,0xff792e},
 {"СНАЙПЕР",5.1,21,2.6,.71,23,1,0xc293ff},{"БАСТИОН",4.2,17,2.4,.5,12.8,2,0xff3054},
 {"ВЕЕР",6.2,14,2.8,.46,10.5,1,0x00eac8},{"ФАНТОМ",7.9,18,1.7,.35,14,1,0x78aaff},
 {"ДУЭЛЯНТ",8.2,12.5,1.35,.25,16,1,0xff4db9},{"ТИТАН",4.9,16,2.1,.56,15,3,0xffb12a}};
float hitRadius(const Enemy &u){return kinds[u.kind].hp>1?.82f:.64f;}
const char* maps[]={"ДОКИ","РЕАКТОР","ВЫСОТКА"};
enum Mode{Title,Play,Shop,Settings,Lost,Won,Versus};
enum Sound{Gun,Parry,Hostile,Damage,Click,Kill,Load,Clear,Slip,Reflex,Cue,Armor,Foot,Hover};
void sound(Sound);
enum ShotMove{Backflip,Sweep,Rise};
struct Game{
 ShotMove style=Rise;
 Mode mode=Title,back=Title;
 Camera cam;
 Motion motion;
 V muzzleDir,firedFacing;
 float jumpBack=0,blink=0,kickPower=0,hitMark=0,still=0,shotKneel=0;
 bool pendingDodge=false,finishing=false;
 V p,face{0,-1},dashDir,origin,from,to,impact;
 int wave=0,map=0,hp=5,ammo=4,cash=0,lv[5]={},kills=0,parries=0,shots=0;
 float slow=0,stop=0,flash=0,gold=0,hurt=0,dash=0,dashCD=0,reflex=0,reload=0,cd=0,bloom=0,trace=0,time=0,between=0,duration=.59f;
 V bounds{halfX,halfY};
 Box boxes[40];int nb=0;
 Enemy e[3];int ne=0;
 Bullet b[48];int n=0;
 Spark s[360];int ns=0;
 Corpse dead[8];int nd=0;
 int mag(){return 4+lv[0];}
 float spread(float range){return bloom*(.229f+.0037f*minf(range,22));}
 int cost(int i){return i==4?30:35+20*lv[i];}
 bool canBuy(int i){return cash>=cost(i)&&(i==4?hp<5:lv[i]<4);}
 void buy(int i){
  if(!canBuy(i))return;
  cash-=cost(i);if(i==4)hp++;else lv[i]++;
  if(i==0)ammo++;
  sound(Click);
 }
 float wall(V a,V d,float pad=0)const{
  float best=inf;
  for(int i=0;i<nb;i++){
   Box o=boxes[i];V q=o.p-a;
   float x=o.w+pad,y=o.h+pad;
   float dx=fabsf(d.x)<.00001f? .00001f:d.x,dy=fabsf(d.y)<.00001f?.00001f:d.y;
   float l=(q.x-x)/dx,r=(q.x+x)/dx,u=(q.y-y)/dy,v=(q.y+y)/dy;
   float t=maxf(0,maxf(minf(l,r),minf(u,v)));
   if(t<=minf(maxf(l,r),maxf(u,v)))best=minf(best,t);
  }
  return best;
 }
 float clearance(V d,float pad=0){
  float x=(halfX-pad-(d.x>0?p.x:-p.x))/maxf(.0001f,fabsf(d.x));
  float y=(halfY-pad-(d.y>0?p.y:-p.y))/maxf(.0001f,fabsf(d.y));
  return minf(wall(p,d,pad),minf(x,y));
 }
 bool flipping()const{return finishing||(cd>0&&style==Backflip);}
 float shotTime()const{return finishing?1-between/waveBreak:1-cd/duration;}
 V flipPosition(float t)const{
  // Constant horizontal velocity during flight, then brake on the landing foot.
  float u=clamp((t-launch)/flight),land=clamp((t-launch-flight)/.10f);
  V start=finishing?origin:from,dir=finishing?face:firedFacing;
  return start-dir*(jumpBack*(u*.92f+.08f*land*(2-land)));
 }
 bool freeAt(V a){
  if(fabsf(a.x)>bounds.x-.5f||fabsf(a.y)>bounds.y-.5f)return false;
  for(int i=0;i<nb;i++)if(fabsf(a.x-boxes[i].p.x)<boxes[i].w+.45f&&fabsf(a.y-boxes[i].p.y)<boxes[i].h+.45f)return false;
  return true;
 }
 void move(V &a,V v){
  if(freeAt({a.x+v.x,a.y}))a.x+=v.x;
  if(freeAt({a.x,a.y+v.y}))a.y+=v.y;
 }
 // Route to the closest reachable grid cell with a firing lane.
 V route(V a,float nearLimit,float farLimit){
  constexpr int width=halfX*2-1,cells=width*(halfY*2-1);
  int q[cells],parent[cells]={},end=0,goal=-1;
  auto point=[](int j){return V{float(j%width-halfX+1),float(j/width-halfY+1)};};
  for(int j=0;j<cells;j++){
   V v=point(j)-a;
   if(v.len()<1.55f&&freeAt(point(j))&&wall(a,v,.45f)>1){q[end++]=j;parent[j]=-1;}
  }
  for(int k=0;k<end;k++){
   int j=q[k];V h=point(j);
   float distance=(p-h).len();
   if(distance>nearLimit&&distance<farLimit&&wall(h,p-h,.1f)>1){goal=j;break;}
   const int offsets[]={-width,width,-1,1};
   for(int d:offsets){
    int m=j+d;
    if(m>=0&&m<cells&&!parent[m]&&(point(m)-h).len()<1.1f&&freeAt(point(m))&&wall(h,point(m)-h,.45f)>1){
     q[end++]=m;parent[m]=j+1;
    }
   }
  }
  if(goal<0)return p;
  while(parent[goal]>0&&wall(a,point(goal)-a,.45f)<=1)goal=parent[goal]-1;
  return point(goal);
 }
 void next(){
  wave++;map=((wave-1)/3)%3;nb=n=nd=ns=0;between=0;
  p={0,5};face={0,-1};cam={{0,-.75f},{}};motion={};ammo=mag();
  pendingDodge=finishing=false;style=Rise;flash=stop=hitMark=still=shotKneel=jumpBack=0;
  slow=dash=dashCD=reflex=reload=cd=bloom=trace=gold=hurt=0;
  for(float j=-1;j<=1;j+=2){
   auto box=[&](float x,float y,float w,float h,int t){boxes[nb++]={{x*j,y*j},w,h,t};};
   // Stagger cover around two long firing lanes and leave room to break contact.
   int trim=map==0?1:map+1;
   box(22,9,1.2f,1.7f,trim);box(10,-12,1.8f,.8f,map==2?3:0);
   box(23,-8,.96f,.96f,0);box(17,0,.96f,2,trim);
   box(19,-13,1.8f,.8f,trim);box(4,13,1,1,0);
   if(!map){box(7,2,1,1,0);box(9,2,1,1,0);box(12,-4,1,2,1);box(4.5f,-6,.85f,.85f,0);}
   if(map==1){box(5,0,1,2,2);box(11,4,2,.7f,1);box(13,-3,1,1,2);box(2.4f,-4,.8f,.8f,0);}
   if(map==2){box(8,4,2,.65f,3);box(4,-3,2,.65f,3);box(13,0,.8f,1.7f,3);box(15,-7,.8f,.8f,0);}
  }
  ne=wave==1?1:wave<4?2:wave%3==1?2:3;
  V spots[]={{0,-6.5f},{-13,8.5f},{16,-5}};
  if(map==1)spots[0]={-1,-8};
  if(map==2)spots[0]={1,-8};
  if(wave%2==0){spots[1]={13,8.5f};spots[2]={-16,-5};}
  for(int i=0;i<ne;i++){
   int type=i==0?(wave%3==0?7:(wave-1)%7):int(rnd()*minf(7,wave));
   e[i]={spots[i],(p-spots[i]).unit(),type,kinds[type].hp,.65f+i*.64f,0,0,rnd()*6,{},spots[i]};
   e[i].heading=e[i].aim;
   e[i].rollCD=.93f+i*.384f;e[i].strafe=i%2?-1.f:1.f;
   assert(freeAt(e[i].p));
  }
 }
 void start(){*this=Game{};mode=Play;next();}
 void burst(V a,unsigned c,int count,float power){
  for(int i=0;i<count&&ns<360;i++)s[ns++]={a,V{1,0}.rot(rnd()*6.28f)*(power*rnd()),1,rnd()*7,.16f+rnd()*.32f,c};
 }
 void advanceSparks(float dt){
  for(int i=ns-1;i>=0;i--){
   Spark &z=s[i];z.t-=dt;z.p=z.p+z.v*dt;z.z+=z.dz*dt;z.dz-=29*dt;if(z.t<=0)s[i]=s[--ns];
  }
 }
 void load(){if(!reload&&ammo<mag()){reload=1.25f-.13f*lv[2];sound(Load);}}
 float radius()const{return .61f+.058f*lv[3];}
 float window()const{return .42f+.024f*lv[3];}
 V aimPoint(V cursor)const{return p+face*(cursor-p).len();}
 // The reticle and the shot must agree when a fan of incoming rounds overlaps.
 int firstBullet(V d,int target,float distance)const{
  int first=-1;
  for(int i=0;i<n;i++){
   V r=b[i].p-p;
   float t=r.dot(d);
   if(t>0&&t<=distance&&(i==target||fabsf(r.dot(d.side()))<=.158f)&&wall(p,r)>1){
    first=i;distance=t;
   }
  }
  return first;
 }
 int targetAt(V cursor){
  V aim=aimPoint(cursor);
  auto gap=[&](int i){return maxf((cursor-b[i].p).len(),(aim-b[i].p).len());};
  int target=-1;
  float nearest=radius();
  for(int i=0;i<n;i++){
   V r=b[i].p-p;
   float distance=gap(i);
   if(b[i].age<window()&&distance<nearest&&r.dot(face)>0&&wall(p,r)>1){
    nearest=distance;target=i;
   }
  }
  if(target<0)return -1;
  int first=firstBullet(face,target,clearance(face));
  return first>=0&&b[first].age<window()&&gap(first)<radius()?first:-1;
 }
 void fire(V cursor){
  int target=targetAt(cursor);
  float error=(rnd()-rnd())*spread((cursor-p).len());
  V d=target>=0?face:face.rot(error);
  from=p;firedFacing=face;muzzleDir=d;bool hit=false,perfect=false;
  float dist=clearance(d);
  int first=target>=0?target:firstBullet(d,-1,dist);
  if(first>=0){
   perfect=first==target;
   V contact=b[first].p;
   b[first]=b[--n];
   if(perfect){
    impact=contact;gold=.58f;slow=maxf(slow,.36f);parries++;cash+=15;
    burst(impact,0xffba19,72,15);sound(Parry);
   }else{
    dist=(contact-p).dot(d);burst(contact,0x82ecff,22,8);sound(Armor);
   }
  }
  to=p+d*dist;
  for(int i=ne-1;i>=0;i--){
   Enemy &u=e[i];V v=u.p-p;float t=v.dot(d);
   if(t<0||t>dist||fabsf(v.dot(d.side()))>hitRadius(u))continue;
   hit=true;burst(u.p,kinds[u.kind].color,32,10);u.hit=.21f;
   u.push=d*8;u.lock=0;u.cd=maxf(u.cd,.18f);
   u.hp-=perfect?3:1;
   if(u.hp<=0){
    if(nd<8)dead[nd++]={u.p,d*18,0,u.kind};
    e[i]=e[--ne];cash+=12;kills++;sound(Kill);
   }else sound(Armor);
  }
  burst(to,0xffde8a,12,7);burst(p+d*.9f,0xffe69b,15,6);
  // Every trigger pull advances the same sequence, including misses and blocked shots.
  style=ShotMove(shots%3);
  if(style==Backflip){
   jumpBack=minf(2.35f,clearance(face*(-1),.52f));
   if(jumpBack<.9f||dash||(perfect&&ne))style=Rise;
  }
  still=0;shotKneel=motion.kneel;shots++;
  cd=duration=perfect&&ne?.3f:.59f;bloom=reflex?0:1;trace=.18f;
  kickPower=perfect?1:hit?.74f:.46f;flash=1;
  blink=hit?.032f:0;hitMark=hit?.24f:0;stop=perfect?.087f:hit?.052f:0;sound(Gun);
  if(!--ammo)load();
 }
 void ai(int i,float dt){
  Enemy &u=e[i];Kind k=kinds[u.kind];V r=p-u.p;float L=r.len();V dir=r.unit();
  u.hit=maxf(0,u.hit-dt);u.cd-=dt;
  if(u.hit>0){move(u.p,u.push*dt);u.push=u.push*(1-14*dt);if(u.hit>.095f)return;}
  u.rollCD=maxf(0,u.rollCD-dt);
  if(u.roll>0){
   u.roll=maxf(0,u.roll-dt);
   move(u.p,u.rollDir*(dt*(4+7*sinf(pi*u.roll/.36f))));
   u.travel=u.rollDir;u.waypoint=u.p;u.gait=0;
   return;
  }
  if(u.lock>0){
   u.gait*=expf(-dt*18);
   if(u.lock>.155f&&u.lock-dt<=.155f)sound(Cue);
   u.lock-=dt;
   if(u.lock<=0){
    int fan=u.kind==4||u.kind==7?1:0;
    for(int j=-fan;j<=fan&&n<48;j++)b[n++]={u.p,u.aim.rot(j*.23f)*(k.shot*(1+.009f*wave)),0};
    slow=maxf(slow,.46f);u.cd=k.delay*maxf(.59f,.94f-wave*.019f);sound(Hostile);
   }
   return;
  }
  bool clear=wall(u.p,r,.1f)>1;
  float range=k.dist+.75f*sinf(time*.77f+u.kind+i*2.1f);
  float minimum=maxf(9.3f,range*.73f);
  float maximum=u.kind==2?26:22;
  bool lane=clear&&L>minimum&&L<maximum;
  u.aim=dir;
  if(lane&&u.cd<=0){
   u.lock=k.wind;
   if(wave>=3){
    float lead=minf(.48f,k.wind+L/k.shot)*(.42f+.025f*wave);
    V guess=r+motion.velocity*lead;
    if(wall(u.p,guess,.06f)>1)u.aim=guess.unit();
   }
   return;
  }
  // Pick a reachable lateral lane, then commit until the roll has finished.
  if(clear&&!u.rollCD&&L<range+3&&k.hp==1&&u.cd>.41f&&
     (face.dot(dir)<-.95f||u.kind==1||u.kind==5||u.kind==6)){
   for(int j=0;j<2;j++){
    V side=dir.side()*(j?u.strafe:-u.strafe);
    V step=(side+dir*(L<minimum?-1.14f:L>range+1?.16f:-.34f)).unit();
    if(freeAt(u.p+step*3.1f)&&wall(u.p,step*3.1f,.46f)>1){
     u.rollDir=step;u.roll=.36f;u.strafe=j?u.strafe:-u.strafe;
     u.rollCD=u.kind==5?1.53f:2.66f;return;
    }
   }
  }
  float flank=u.strafe*(.76f+.21f*sinf(time*3+i));
  // Commit to a corner until we round it. Small changes of aim should not reverse the route.
  if(lane)u.waypoint=u.p;
  else if((u.waypoint-u.p).len()<.13f||wall(u.p,u.waypoint-u.p,.45f)<=1)
   u.waypoint=route(u.p,minimum+.75f,maximum-.5f);
  V v=lane?dir*clamp((L-range)*.62f,-1,1)+dir.side()*flank:(u.waypoint-u.p).unit();
  for(int j=0;j<ne;j++)if(i!=j){
   V sep=u.p-e[j].p;v=v+sep.unit()*maxf(0,2.3f-sep.len());
  }
  V old=u.p;move(u.p,v.unit()*(dt*k.speed));
  if((old-u.p).len()<dt*.2f)move(u.p,dir.side()*((flank>0?-1:1)*dt*k.speed));
  V moved=u.p-old;
  float speed=moved.len()/dt;
  if(speed>.1f)u.travel=moved.unit();
  u.gait+=(clamp(speed/4)-u.gait)*(1-expf(-dt*20));
  u.phase+=dt*speed*2.61f;
 }
 void tick(float dt,V input,V cursor,float mouse,bool fireKey,bool sprint,bool manual,bool dodge=false){
  if(mode!=Play||dt<=0)return;
  blink=maxf(0,blink-dt);
  if(stop>0){pendingDodge|=dodge;stop=maxf(0,stop-dt);return;}
  dodge|=pendingDodge;pendingDodge=false;
  auto decay=[](float &t,float d){t=maxf(0,t-d);};
  decay(slow,dt);decay(flash,dt*4);decay(hitMark,dt);decay(gold,dt);decay(hurt,dt);
  decay(dash,dt);decay(dashCD,dt);decay(reflex,dt);decay(cd,dt);decay(trace,dt);
  if(reload){decay(reload,dt);if(!reload){ammo=mag();sound(Click);}}
  if(manual)load();
  if(dodge&&!dashCD&&!finishing){
   if(flipping())style=Sweep;
   origin=p;dash=.19f;dashCD=.84f;
   dashDir=input.len()?input.unit():((cursor-p).len()<.0001f?face:(cursor-p).unit()).side();
   sound(Slip);
   for(int i=0;i<n;i++){
    V r=p-b[i].p,d=b[i].v.unit();
    float along=r.dot(d);
    if(along<=0||along>b[i].v.len()*.14f+.55f||fabsf(r.dot(d.side()))>.71f||wall(b[i].p,r)<=1)continue;
    reflex=slow=reflexDuration;cd=reload=bloom=0;ammo=ammo?ammo:1;
    burst(p,0x5dffe9,36,8);sound(Reflex);break;
   }
  }
  float world=dt*(reflex?.12f:slow?.19f:1);time+=world;
  bool pressed=fireKey&&!cd&&!reload&&ammo&&!between;
  float release=cd?smooth((duration-cd-.124f)/.11f):1;
  bool jumping=flipping()&&shotTime()-dt/duration<launch+flight+.10f;
  float speed=(sprint?8.6f:4.9f)*(pressed||finishing||jumping?0:release);
  V old=p;
  if(!pressed&&(dash||input.len()))move(p,(dash?dashDir*18:input.unit()*speed)*dt);
  float prevPhase=motion.phase;
  if(jumping&&!finishing)p=flipPosition(shotTime());
  motion.step(dash||jumping?V{}:(p-old)*(1/dt),dt);
  if((motion.phase>=pi&&prevPhase<pi)||motion.phase<prevPhase)sound(Foot);
  V prev=face;
  if(!pressed&&!finishing&&!jumping&&!dash&&release>0){
   V target=input.len()?input:cursor-p;
   if(target.len()>.001f)face=turnToward(face,target.unit(),dt*(input.len()?13.f:8.6f));
  }
  float yaw=atan2f(prev.side().dot(face),prev.dot(face));
  motion.pivot+=(clamp(yaw/(dt*6),-1,1)-motion.pivot)*(1-expf(-dt*22));
  motion.footwork=fmodf(motion.footwork+fabsf(yaw)*4.7f,2*pi);
  float brace=!input.len()&&!dash&&!between&&!reload?1-smooth((fabsf(motion.pivot)-.31f)*2.55f):0;
  motion.kneel+=(brace-motion.kneel)*(1-expf(-dt*(brace?6:21)));
  V focus=p;float weight=0;
  bool tracking=false,danger=slow>0;
  for(int i=0;i<ne;i++){
   V r=e[i].p-p;
   float gap=(cursor-e[i].p).len();
   tracking|=gap<=hitRadius(e[i])+.6f;
   danger|=e[i].lock>0;
   float score=smooth(1-gap/11)*smooth((28-r.len())/5);
   if(e[i].lock>0&&r.len()>13)score=maxf(score,.84f*smooth((kinds[e[i].kind].wind-e[i].lock)*6));
   if(wave==1&&time<2)score=maxf(score,smooth(2-time));
   if(score>weight){focus=e[i].p;weight=score;}
  }
  float range=(cursor-p).len();
  bool moving=dash||(input.len()&&release>0);
  // Once the barrel has caught up, small corrections should not interrupt focus.
  float turn=face.dot(cursor-p)<range*.998f?maxf(0,fabsf(yaw)-dt*2.2f):0;
  // Tracking affects convergence only. The barrel must still turn to meet the cursor.
  if(tracking)mouse=turn=0;
  bool steady=!moving&&mouse<dt*1.8f&&turn<.0001f;
  still=steady?minf(1,still+dt):0;
  float speedUp=danger?2.25f:1;
  float close=tracking?7.5f:(.36f+2.72f*smooth((still*speedUp-.065f)/.115f))*speedUp;
  float distance=1+.045f*range;
  bloom=clamp(bloom+maxf(0,mouse-dt*1.1f)*.139f+turn*.235f-dt*close*(1+.24f*lv[1])/distance);
  if(moving)bloom=maxf(bloom,sprint||dash?1:.78f);
  if(reflex)bloom=0;
  if(pressed)fire(cursor);
  // Keep the framing through the gold flash, even if the last target just disappeared.
  bool holdZoom=slow||gold;
  if(finishing)cam.follow(origin,p,dt,{},0,holdZoom);
  else cam.follow(p,cursor,dt,focus,weight,holdZoom);
  if(pressed)return;
  for(int i=0;i<ne;i++){
   ai(i,world);
   Enemy &u=e[i];
   V heading=u.roll>0?u.rollDir:u.gait>.4f&&!u.lock?u.travel:u.aim;
   u.heading=turnToward(u.heading,heading,world*16);
  }
  for(int i=n-1;i>=0;i--){
   Bullet &z=b[i];V delta=z.v*world;z.age+=dt;
   bool remove=wall(z.p,delta)<=1;
   z.p=z.p+delta;
   if(!remove&&!dash&&(p-z.p).len()<.45f){
    if(!hurt){hp--;hurt=.85f;sound(Damage);burst(p,0xff3045,22,7);if(!hp)mode=Lost;}
    remove=true;
   }
   if(remove||fabsf(z.p.x)>halfX||fabsf(z.p.y)>halfY)b[i]=b[--n];
  }
  advanceSparks(dt);
  for(int i=nd-1;i>=0;i--){
   Corpse &z=dead[i];z.t+=world;
   V delta=z.v*world;
   if(wall(z.p,delta)<=1||fabsf(z.p.x+delta.x)>halfX||fabsf(z.p.y+delta.y)>halfY)z.v=z.v*(-.26f);
   else z.p=z.p+delta;
   z.v=z.v*(1-3.8f*world);if(z.t>1.5f)dead[i]=dead[--nd];
  }
  if(!ne&&mode==Play){
   if(!between){
    cash+=25;between=waveBreak;n=0;sound(Clear);
    if(wave%3==0&&!input.len()&&!dash){
     origin=p;
     jumpBack=minf(3.8f,clearance(face*(-1),.52f));
     finishing=jumpBack>=.85f;
     if(!finishing&&style==Backflip)style=Sweep;
    }
   }
   between-=dt;
   if(finishing)p=flipPosition(1-between/waveBreak);
   if(between<=0){if(wave==12)mode=Won;else next();}
  }
 }
} g;
