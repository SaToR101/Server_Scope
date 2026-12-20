#include "game.h"
#ifdef TEST_RENDER
#include "render.h"
#else
#include "network.h"
#endif
#include "server.h"
void sound(Sound){}
using namespace versus;
constexpr float dt=1.f/120;
Match duel(){
 Match m;auto &p=m.state.players;
 p[0].state=p[1].state=Alive;m.start();
 p[0].p={-6,0};p[1].p={6,0};
 m.input[0].aim=p[1].p;m.input[1].aim=p[0].p;
 return m;
}
void run(Match &m,int ticks){while(ticks--)m.step(dt);}
void rules(){
 yard();
 Match m=duel();
 auto &p=m.state.players;
 m.input[0].keys=Fire;run(m,24);
 assert(p[0].charge&&m.state.n==0);
 run(m,9);assert(m.state.n==1&&p[1].alive()&&m.state.shots[0].p.x<0);
 run(m,30);assert(p[1].state==Down&&p[0].kills==1&&m.state.n==0);
 run(m,225);assert(p[1].alive()&&g.freeAt(p[1].p)&&(p[0].p-p[1].p).len()>28);
 for(int perfect=0;perfect<2;perfect++){
  m=duel();m.input[0].keys=Fire;
  run(m,perfect?22:7);p[1].face={1,0};
  V click=p[0].p+V{0,m.state.rules.radius()-.02f};
  assert(counter(m.state,1,click)==0&&counter(m.state,1,p[0].p+V{0,m.state.rules.radius()+.02f})==-1);
  assert(counter(m.state,1,p[0].muzzle())==-1);
  m.input[1]={click,Fire};m.step(dt);
  assert(p[1].face.x<-.999f&&fabsf(p[1].face.y)<.001f);
  assert(!m.state.n&&!p[0].charge&&p[1].ammo==3&&p[0].ammo==3);
  assert((p[0].state==Down)==perfect&&p[1].kills==perfect&&m.state.slow()==bool(perfect));
  run(m,48);assert(!m.state.n);
 }
 // The same click can fall in either window depending on lobby settings.
 for(int white=60;white<=180;white+=120){
  m=duel();m.state.rules.whiteMs=white;m.state.rules.radiusTenths=17;
  m.input[0].keys=Fire;run(m,14);
  V edge=p[0].p+V{0,1.6f};
  assert(counter(m.state,1,edge)==0);
  m.input[1]={edge,Fire};m.step(dt);
  assert((p[0].state==Down)==(white==60)&&!m.state.n);
 }
 // Late parry removes the released shot without consuming a second round.
 m=duel();m.input[0].keys=Fire;run(m,41);
 assert(m.state.n==1&&m.state.lateShot(0)==0);
 m.input[1]={p[0].p,Fire};m.step(dt);
 assert(!m.state.n&&p[0].state==Down&&p[1].kills==1&&p[1].parry);
 assert(p[0].shots==1&&p[0].ammo==3&&p[1].ammo==3);
 m=duel();m.state.rules.lateMs=0;m.state.rules.speed=40;m.state.rules.whiteMs=240;
 m.input[0].keys=Fire;run(m,43);assert(p[0].charge&&!m.state.n);
 run(m,7);assert(m.state.n==1&&fabsf(m.state.shots[0].v.len()-40)<.01f);
 assert(counter(m.state,1,p[0].p)==-1);
 m=duel();m.input[0].keys=Fire;run(m,45);
 assert(counter(m.state,1,p[0].p)==-1);
 assert(m.state.n==1);
 m.input[1].keys=Dodge|Up;m.step(dt);
 assert(p[1].boost&&p[1].dash&&p[0].dodgeLock);
 p[2].state=Alive;p[2].p={-7,-12};
 m.input[0].keys=m.input[2].keys=Dodge;m.step(dt);
 assert(!p[0].dash&&!p[0].wait&&p[2].dash);
 run(m,26);auto a=p[0].p,b=p[1].p;
 m.input[0].keys=m.input[1].keys=Run|Right;run(m,24);
 assert(p[1].alive()&&p[1].bloom==0&&(p[1].p-b).len()>1.9f&&(p[0].p-a).len()<.6f);
 run(m,77);assert(!m.state.slow()&&!p[0].dodgeLock);
 m.input[0].keys=Dodge;m.step(dt);assert(p[0].dash);
 m=duel();m.input[1].keys=Dodge|Up;m.step(dt);assert(!m.state.slow());
 m=duel();m.state.shots[0]={{3,0},{60.f,0},0};m.state.n=1;
 m.input[0].keys=m.input[1].keys=Dodge;m.step(dt);
 assert(p[0].dodgeLock&&!p[0].dash&&p[1].dash);
 // Occlusion applies on the wire, to the parry prompt and to fast shots.
 m=duel();p[0].p={0,3};p[1].p={8,3};p[1].charge=.19f;
 assert(!visible(p[0].p,p[1].p)&&counter(m.state,0,p[1].p)==-1);
 m.state.shots[0]={{7,3},{-60.f,0},1};m.state.n=1;
 State seen=m.view(0);assert(!seen.n&&seen.players[1].state==Hidden&&!seen.players[1].charge);
 assert(seen.players[1].p.len()==0&&seen.shots[0].p.len()==0);
 m.projectiles(.22f,false);assert(m.state.n==0&&p[0].alive());
 p[1].p={-6,3};assert(m.view(0).players[1].alive());
 m.state.left=.005f;p[0].boost=.8f;m.step(dt);
 assert(m.state.stage==Results&&m.state.winner==-1);
 m.start();p[1].kills=2;m.state.left=.001f;m.step(dt);
 assert(m.state.winner==1);m.drop(1);assert(m.view(0).winner==1);
 p[1].state=Alive;m.start();
 assert(m.state.stage==Playing&&p[1].kills==0&&m.state.left==roundSeconds);
}
void dedicatedTest(){
 yard();
 Server room;room.begin(true,{},991);
 Rules config;config.speed=80;room.setupRoom(config);
 auto &s=room.match.state;
 assert(!s.count());
 Session clients[seats];
 sockaddr_in addr[seats]{};
 for(int i=0;i<seats;i++){
  auto &client=clients[i];client.begin(false,{},i+1);
  addr[i].sin_port=5000+i;
  Snapshot offer;offer.h=room.accept(addr[i],client.command({}));
  client.receive({},offer,sizeof(Header));
  room.accept(addr[i],client.command({}));room.update(dt,{});
  auto frame=room.frame(i);client.receive({},frame,sizeof frame);
  assert(client.page==Room&&client.id==i&&client.view.rules.speed==80);
  if(!i){room.advanceRoom(15);assert(!room.timer&&s.stage==Waiting);}
 }
 assert(s.count()==seats);
 room.advanceRoom(9);assert(s.stage==Waiting);
 room.advanceRoom(1);assert(s.stage==Playing);
 room.accept(addr[0],clients[0].command({{8,0},Fire|Right}));
 room.update(dt,{});
 assert(s.players[0].charge&&s.players[0].p.x>-11);
 s.left=.001f;room.update(dt,{});assert(s.stage==Results);
 room.advanceRoom(6);assert(s.stage==Waiting);
 room.advanceRoom(10);assert(s.stage==Playing&&s.rules.speed==80);
 auto bye=clients[0].command({});bye.h.op=Leave;room.accept(addr[0],bye);
 assert(!s.players[0].state&&s.count()==5&&s.stage==Playing);
 for(int i=0;i<62;i++)room.update(.1f,{});
 assert(!s.count()&&s.stage==Waiting);
}
void protocolTest(){
 yard();
 Session host,client[seats+1];sockaddr_in addr[seats+1]{};
 for(int i=0;i<=seats;i++){addr[i].sin_port=1234+i;addr[i].sin_addr.s_addr=123;}
 host.begin(true,{},677);
 host.match.start();assert(host.match.state.stage==Waiting);
 auto &rules=host.match.state.rules;
 for(int row=0;row<7;row++)rules.cycle(row);
 assert(rules.valid()&&rules.speed==70&&rules.turn==20&&rules.whiteMs==120&&rules.radiusTenths==13&&
        rules.goldMs==180&&rules.lateMs==160&&!rules.lookAhead);
 for(int i=1;i<=seats;i++){
  auto &c=client[i];c.begin(false,addr[0],100*i);
  Snapshot offer;offer.h=host.accept(addr[i],c.command({}));
  c.receive(addr[0],offer,sizeof(Header));
  if(i==seats){assert(c.page==Setup&&offer.h.op==Busy);break;}
  assert(offer.h.op==Offer&&c.page==Connecting);
  host.accept(addr[i],c.command({}));host.update(dt,{});
  auto s=host.frame(i);c.receive(addr[0],s,sizeof s);
  assert(c.id==i&&c.page==Room&&c.view.count()==i+1);
  assert(c.view.rules.speed==70&&c.view.rules.radiusTenths==13&&!c.view.rules.lookAhead);
 }
 host.match.start();host.update(2*dt,{});
 for(int i=1;i<seats;i++){
  auto s=host.frame(i);assert(valid(s.state,i));
  client[i].receive(addr[0],s,sizeof s);assert(client[i].view.stage==Playing);
 }
 auto &c=client[1];
 auto missed=c.command({{-11,0},Fire}),resent=c.command({{-11,0},0});
 host.accept(addr[2],resent);assert(!host.match.input[1].keys);
 host.accept(addr[1],resent);host.update(dt,{});
 assert(host.match.state.players[1].charge);
 host.accept(addr[1],missed);host.accept(addr[1],resent);
 assert(!host.match.input[1].keys);
 auto latest=host.frame(1);
 auto bad=latest;bad.state.n=capacity+1;
 auto prev=c.peers[0].sequence;
 c.receive(addr[0],bad,sizeof bad);assert(c.peers[0].sequence==prev);
 bad=latest;bad.state.rules.speed=-1;
 c.receive(addr[0],bad,sizeof bad);assert(c.peers[0].sequence==prev);
 bad=latest;unsigned bits=0x7fc00000u;memcpy(&bad.state.players[1].p.x,&bits,4);
 c.receive(addr[0],bad,sizeof bad);assert(c.peers[0].sequence==prev);
 c.receive(addr[0],latest,sizeof latest);assert(c.peers[0].sequence>prev);
 // Simulate a full round, with packet loss, duplicates and out-of-order delivery.
 for(int f=0;f<10810;f++){
  for(int i=1;i<seats;i++){
   Input in{{0,0},unsigned(1<<((f/75+i)%4))|Run};
   if(f%61==i)in.keys|=Fire;
   if(f%173==i)in.keys|=Dodge;
   auto r=client[i].command(in);
   if((f+i)%8)host.accept(addr[i],r);
   if(f%11==0)host.accept(addr[i],r);
  }
  host.update(dt*2,{});
  for(int i=1;i<seats;i++){
   auto s=host.frame(i);assert(valid(s.state,i));
   auto &v=host.match.state.players[i];assert(g.freeAt(v.p));
   if((f+i)%13)client[i].receive(addr[0],s,sizeof s);
   if(f%31==0)client[i].receive(addr[0],latest,sizeof latest);
  }
 }
 assert(host.view.stage==Results);
 for(int i=1;i<seats;i++){
  assert(client[i].view.stage==Results&&client[i].view.winner==host.view.winner);
  for(int j=0;j<seats;j++)assert(host.view.players[j].kills==client[i].view.players[j].kills);
 }
 host.match.start();host.update(dt,{});
 Request leave=c.command({});leave.h.op=Leave;host.accept(addr[1],leave);
 assert(host.match.state.count()==5);
 for(int i=0;i<62;i++)host.update(.1f,{});
 assert(host.view.stage==Waiting&&host.view.count()==1);
 c.update(7,{});assert(c.page==Setup);
}
#ifdef TEST_RENDER
void visuals(){
 yard();net.begin(true,{},37);net.update(dt,{});
 mouse={184,923};draw();assert(hover==5);
 mouse={1580,810};draw();assert(hover==18);
 net.host=false;draw();assert(hover==-1);net.host=true;
 Camera nearCam,farCam;
 for(int i=0;i<120;i++){
  nearCam.follow({},{25,0},dt,{},0,true,g.bounds);
  farCam.follow({},{25,0},dt,{},0,true,g.bounds,true);
 }
 assert(farCam.pos.x>8&&nearCam.pos.x<4.4f);
 net.match=duel();net.view=net.match.view(0);
 for(int i=0;i<6;i++){
  auto &a=net.view.players[i];a.state=Alive;a.p={float(i-3)*3,0};
  a.pace=1;a.phase=i;a.face=V{1,0}.rot(i);
 }
 for(int j=0;j<16;j++){
  options.detail=j%2;net.id=j%6;
  g.cam.pos=j<8?V{}:V{j%2?33.f:-33.f,j%3?20.f:-20.f};
  net.view.players[0].charge=.1f;net.view.players[2].parry=.5f;
  net.view.players[2].boost=.85f;
  draw();assert(aiming());
 }
 net.view.stage=Results;draw();assert(!aiming());
 net.page=Setup;mouse={151,403};draw();assert(hover==7);
}
#endif
int main(){
 // The first address may belong to WSL, even when its metric is lower.
 HostAddress lan;
 lan.consider(0xac1a8001,false,false,1);
 lan.consider(0xc0a8018b,true,true,45);
 lan.consider(0x0a000002,false,true,2);
 lan.consider(0xa9fe0101,true,true,1);
 lan.consider(0x7f000001,true,true,1);
 lan.consider(0xc0a80201,true,false,1);
 assert(lan.ip==0xc0a8018b);
 lan.consider(0x0a010102,true,true,12);
 assert(lan.ip==0x0a010102);
 Network field;
 for(char c:"192.168.0.19\b4")field.edit(c);
 assert(!strcmp(field.ip,"192.168.0.14"));
 rules();protocolTest();dedicatedTest();
#ifdef TEST_RENDER
 visuals();
#endif
 puts("Online rules and six sessions OK");
}
