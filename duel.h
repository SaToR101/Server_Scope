// One authority for the whole round. Only this simulation decides which shots connect.
namespace versus {
constexpr int seats=6,roundSeconds=180,capacity=18;
struct Rules{
 int speed=60,turn=17,whiteMs=90,radiusTenths=11,goldMs=150,lateMs=120,lookAhead=1;
 float radius()const{return radiusTenths*.1f;}
 float charge()const{return (whiteMs+goldMs)*.001f;}
 float gold()const{return goldMs*.001f;}
 void cycle(int row){
  switch(row){
   case 0:speed=speed>=90?40:speed+10;break;
   case 1:turn=turn>=23?11:turn+3;break;
   case 2:whiteMs=whiteMs>=240?30:whiteMs+30;break;
   case 3:goldMs=goldMs>=240?60:goldMs+30;break;
   case 4:lateMs=lateMs>=200?0:lateMs+40;break;
   case 5:radiusTenths=radiusTenths>=21?7:radiusTenths+2;break;
   case 6:lookAhead^=1;break;
  }
 }
 bool valid()const{
  return speed>=40&&speed<=90&&turn>=11&&turn<=23&&whiteMs>=30&&whiteMs<=240&&radiusTenths>=7&&radiusTenths<=21&&
         goldMs>=60&&goldMs<=240&&lateMs>=0&&lateMs<=200&&(lookAhead==0||lookAhead==1);
 }
};
constexpr float cooldown=.48f,spawnDelay=1.8f,boostTime=1.05f;
constexpr unsigned colors[]={0xffc426,0x369aff,0xbb72ff,0xff3951,0x22ebba,0xff78cc};
const char* const callsigns[]={"ИСКРА","ЛЁД","ИРИС","АЛЫЙ","МЯТА","НЕОН"};
enum Stage {Waiting,Playing,Results};
enum Presence {Vacant,Alive,Down,Hidden};
enum Keys : unsigned {Left=1,Right=2,Up=4,DownKey=8,Run=16,Fire=32,Dodge=64,Reload=128};
struct Input{V aim;unsigned keys=0;};
struct Player{
 int state=Vacant,kills=0,ammo=4,shots=0,style=Rise;
 V p,face{0,-1},dashDir,from;
 float dash=0,dodgeLock=0,wait=0,charge=0,cd=0,reload=0,bloom=0,spawn=0,boost=0,parry=0;
 float phase=0,pace=0,kneel=0,jump=0,hit=0;
 bool alive()const{return state==Alive;}
 bool ready()const{return alive()&&ammo&&!cd&&!charge&&!reload;}
 V muzzle()const{return p+face*1.82f;}
};
struct RoundShot{V p,v;int owner;float grace=0;};
struct State{
 Rules rules;
 int stage=Waiting,n=0,winner=-1;
 float left=roundSeconds;
 Player players[seats];
 RoundShot shots[capacity]{};
 int lateShot(int owner)const{
  for(int i=0;i<n;i++)if(shots[i].owner==owner&&shots[i].grace>0)return i;
  return -1;
 }
 int count()const{int n=0;for(auto &a:players)n+=a.state!=Vacant;return n;}
 int leader()const{
  int best=-1,who=-1;
  for(int i=0;i<seats;i++)if(players[i].state){
   int k=players[i].kills;
   if(k>best){best=k;who=i;}else if(k==best)who=-1;
  }
  return who;
 }
 bool slow()const{for(auto &a:players)if(a.boost)return true;return false;}
};
void yard(){
 g=Game{};g.mode=Versus;g.map=2;g.bounds={34,21};g.cam.zoom=.73f;
 for(float s=-1;s<=1;s+=2){
  auto block=[&](float x,float y,float w,float h,int type){
   g.boxes[g.nb++]={{s*x,s*y},w,h,type};
  };
  block(4,3,1.3f,1,0);block(4,10,1,2,2);block(3,-16,2,1,1);
  block(11,-4,1,2.1f,1);block(12,6,2,.92f,3);block(12,-12,1,1,0);
  block(12,15,1.3f,1,0);block(18,1,1.1f,2,2);block(20,-8,1.6f,1,3);
  block(20,11,1,2,1);block(26,-15,2,1,0);block(27,5,1,1.4f,0);
  block(28,-4,1,1,2);block(27,15,2,1,3);
 }
}
bool visible(V eye,V p){return g.wall(eye,p-eye)>1;}
int counter(const State &s,int id,V aim){
 const Player &a=s.players[id];
 if(!a.ready())return -1;
 float best=s.rules.radius();
 int target=-1;
 for(int i=0;i<seats;i++){
  const Player &b=s.players[i];
  if(i==id||!b.alive())continue;
  if(!b.charge){
   int shot=s.lateShot(i);
   if(shot<0||!visible(a.p,s.shots[shot].p))continue;
  }
  float gap=(aim-b.p).len();
  if(gap<=best&&visible(a.p,b.p)){
   target=i;best=gap;
  }
 }
 return target;
}
struct Match{
 State state;
 Input input[seats]{};
 V lastAim[seats]{};
 float still[seats]{};
 void spawn(int id){
  auto &a=state.players[id];int kills=a.kills;
  a=Player{};a.kills=kills;
  float best=-1;
  for(int y=-16;y<=16;y+=8)for(int x=-30;x<=30;x+=10){
   V p{float(x),float(y)};
   if(!g.freeAt(p))continue;
   float score=inf;
   for(auto &b:state.players)if(b.alive())score=minf(score,(p-b.p).len());
   if(score>best){a.p=p;best=score;}
  }
  a.state=Alive;a.face=(a.p*(-1)).unit();a.bloom=.4f;
  still[id]=0;lastAim[id]=input[id].aim=a.p+a.face*8;input[id].keys=0;
 }
 void start(){
  if(state.count()<2||state.stage==Playing)return;
  state.stage=Playing;state.winner=-1;state.n=0;state.left=roundSeconds;
  V spots[]={{-11,0},{11,0},{-7,-12},{7,12},{16,-8},{-16,8}};
  int j=0;
  for(int i=0;i<seats;i++)if(state.players[i].state){
   auto &a=state.players[i];a=Player{};a.state=Alive;
   a.p=spots[j++];a.face=(a.p*(-1)).unit();
   assert(g.freeAt(a.p));
   input[i]={};still[i]=0;lastAim[i]=input[i].aim=a.p+a.face*10;
  }
 }
 void drop(int id){
  state.players[id]=Player{};input[id]={};
  for(int i=state.n-1;i>=0;i--)if(state.shots[i].owner==id)state.shots[i]=state.shots[--state.n];
  if(state.stage==Playing&&state.count()<2)state.stage=Waiting;
 }
 void eliminate(int victim,int killer){
  Player &a=state.players[victim],&b=state.players[killer];
  a.state=Down;a.spawn=spawnDelay;a.charge=a.dash=a.boost=0;
  b.kills++;b.hit=.24f;
 }
 void recoil(Player &a,bool quick){
  a.charge=0;a.cd=cooldown;a.from=a.p;a.style=a.shots++%3;a.bloom=a.boost?0:1;
  if(a.style==Backflip){
   V back=a.face*(-1);
   a.jump=minf(1.95f,g.wall(a.p,back,.51f));
   if(quick||a.dash||a.jump<.9f||!g.freeAt(a.p+back*a.jump))a.style=Rise;
  }
  if(!--a.ammo)a.reload=1.08f;
 }
 void movePlayer(int id,float dt){
  Player &a=state.players[id];
  Input in=input[id];unsigned key=in.keys;
  V dir{float(!!(key&Right))-float(!!(key&Left)),float(!!(key&DownKey))-float(!!(key&Up))};
  auto decay=[dt](float &t){t=maxf(0,t-dt);};
  decay(a.dash);decay(a.wait);decay(a.hit);
  if(a.reload){decay(a.reload);if(!a.reload)a.ammo=4;}
  if(key&Reload&&!a.charge&&!a.reload&&a.ammo<4)a.reload=1.08f;
  if(key&Dodge&&!a.dodgeLock&&!a.wait&&!a.charge){
   a.dash=.18f;a.wait=.74f;a.dashDir=dir.len()?dir.unit():a.face.side();
   if(a.style==Backflip)a.style=Sweep;
   for(int j=0;j<state.n;j++){
    auto &shot=state.shots[j];
    V d=shot.v.unit(),r=a.p-shot.p;
    if(shot.owner!=id&&r.dot(d)>0&&r.dot(d)<state.rules.speed*.115f+.45f&&
       fabsf(d.side().dot(r))<.62f&&visible(shot.p,a.p)){
     auto &shooter=state.players[shot.owner];
     shooter.dodgeLock=boostTime;shooter.dash=0;
     a.boost=boostTime;a.reload=a.cd=a.bloom=0;if(!a.ammo)a.ammo=1;break;
    }
   }
  }
  float before=a.cd;decay(a.cd);
  bool flip=a.style==Backflip&&before>0;
  bool move=dir.len()&&!a.charge&&!flip&&a.cd<cooldown-.13f;
  float speed=key&Run?10.5f:5.9f;
  if(a.dash)g.move(a.p,a.dashDir*(dt*20));
  else if(flip)a.p=a.from-a.face*(a.jump*clamp((1-a.cd/cooldown-launch)/flight));
  else if(move)g.move(a.p,dir.unit()*(speed*dt));
  V target=in.aim-a.p;
  if(!a.charge&&!flip&&!a.dash&&a.cd<cooldown-.13f&&(move||target.len()>.001f))
   a.face=turnToward(a.face,(move?dir:target).unit(),dt*(state.rules.turn+(move?5:0)));
  float pace=move&&!a.dash?speed/10.5f:0;
  a.pace+=(pace-a.pace)*(1-expf(-dt*24));
  a.phase=fmodf(a.phase+dt*pace*(pace>.7f?19.5f:26.f),2*pi);
  a.kneel+=((!move&&!a.dash&&!a.reload?1:0)-a.kneel)*(1-expf(-dt*9));
  if(a.charge)return;
  bool tracking=false;
  for(auto &b:state.players)if(&a!=&b&&b.alive()&&(in.aim-b.p).len()<1.24f&&visible(a.p,b.p))tracking=true;
  float change=(in.aim-lastAim[id]).len();lastAim[id]=in.aim;
  still[id]=!move&&change<dt*4?still[id]+dt:0;
  float close=tracking?9:still[id]>.08f?5.3f:.65f;
  a.bloom=clamp(a.bloom+(tracking?0:maxf(0,change-dt*4)*.11f)-dt*close/(1+.035f*target.len()));
  if(move||a.dash)a.bloom=maxf(a.bloom,.8f);
  if(a.boost)a.bloom=0;
 }
 void projectiles(float dt,bool slow){
  for(int i=state.n-1;i>=0;i--){
   RoundShot &b=state.shots[i];
   float elapsed=dt*(slow&&!state.players[b.owner].boost?.24f:1);
   b.grace=maxf(0,b.grace-elapsed);
   V delta=b.v*elapsed;
   float at=g.wall(b.p,delta);
   int victim=-1;
   for(int j=0;j<seats;j++){
    auto &a=state.players[j];
    if(j==b.owner||!a.alive()||a.dash)continue;
    V v=a.p-b.p;float t=clamp(v.dot(delta)/delta.dot(delta));
    if(t<at&&(v-delta*t).len()<.54f){victim=j;at=t;}
   }
   if(victim>=0)eliminate(victim,b.owner);
   b.p=b.p+delta;
   if(at<=1||fabsf(b.p.x)>g.bounds.x||fabsf(b.p.y)>g.bounds.y)state.shots[i]=state.shots[--state.n];
  }
 }
 void step(float dt){
  if(state.stage!=Playing)return;
  state.left=maxf(0,state.left-dt);
  if(!state.left){state.winner=state.leader();state.stage=Results;return;}
  for(auto &a:state.players)a.boost=maxf(0,a.boost-dt);
  bool slow=state.slow();
  for(auto &a:state.players)a.dodgeLock=slow?maxf(0,a.dodgeLock-dt):0;
  float tick[seats]{};
  for(int i=0;i<seats;i++){
   auto &a=state.players[i];
   a.parry=maxf(0,a.parry-dt);
   tick[i]=slow&&!a.boost?dt*.24f:dt;
   if(a.state==Down){a.spawn-=dt;if(a.spawn<=0)spawn(i);}
   else if(a.alive())movePlayer(i,tick[i]);
  }
  // Resolve all counters before releasing any charged shots on this tick.
  for(int i=0;i<seats;i++){
   auto &a=state.players[i];
   bool fire=input[i].keys&Fire;input[i].keys&=31;
   if(!fire||!a.ready())continue;
   int j=counter(state,i,input[i].aim);
   if(j<0){a.charge=state.rules.charge();continue;}
   auto &b=state.players[j];
   a.face=(b.p-a.p).unit();
   bool perfect=b.charge<=state.rules.gold();
   if(b.charge)recoil(b,true);
   else{
    int shot=state.lateShot(j);
    state.shots[shot]=state.shots[--state.n];
   }
   if(perfect){a.boost=boostTime;a.parry=.58f;eliminate(j,i);}
   recoil(a,true);
  }
  for(int i=0;i<seats;i++){
   Player &a=state.players[i];
   if(!a.alive()||!a.charge)continue;
   a.charge=maxf(0,a.charge-tick[i]);
   if(!a.charge){
    V d=a.face.rot((rnd()-rnd())*a.bloom*.21f);
    if(state.n<capacity)state.shots[state.n++]={a.p,d*float(state.rules.speed),i,state.rules.lateMs*.001f};
    recoil(a,false);
   }
  }
  projectiles(dt,state.slow());
 }
 // Clear private data before it leaves the host, including old shot slots.
 State view(int id)const{
  State out;out.rules=state.rules;
  out.stage=state.stage;out.left=state.left;out.winner=state.winner;
  V eye=state.players[id].p;
  for(int i=0;i<seats;i++){
   auto &a=state.players[i];auto &b=out.players[i];
   if(i==id||(a.alive()&&visible(eye,a.p)))b=a;
   else if(a.state){b.state=a.state==Down?Down:Hidden;b.kills=a.kills;b.boost=a.boost;}
  }
  for(int i=0;i<state.n;i++){
   auto &b=state.shots[i];
   if(visible(eye,b.p))out.shots[out.n++]=b;
  }
  return out;
 }
};
}
