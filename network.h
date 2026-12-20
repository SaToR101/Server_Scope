#include "duel.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#endif

namespace versus {
constexpr unsigned protocol=0x5343500b;
constexpr int port=29741;
enum Op:unsigned {Hello,Offer,Control,Frame,Leave,Busy};
struct Header{unsigned magic=protocol,op=Hello,nonce=0,token=0,seq=0;};
struct Request{Header h;int x=0,y=0;unsigned keys=0,taps=0;};
struct Snapshot{Header h;int slot=0;State state;};
// The wire format uses little-endian 32-bit words with no pointers or implicit padding.
static_assert(sizeof(Request)==36&&sizeof(Snapshot)==1172);
bool sane(float x){
 unsigned bits;memcpy(&bits,&x,4);
 return (bits&0x7fffffff)<=0x43800000u; // also rejects infinities and NaNs with fast-math
}
bool valid(const State &s,int slot){
 if(!s.rules.valid()||slot<0||slot>=seats||s.winner< -1||s.winner>=seats||s.stage<Waiting||s.stage>Results||!sane(s.left)||s.left<0||s.left>roundSeconds||
    s.n<0||s.n>capacity||!s.players[slot].state||s.players[slot].state==Hidden)return false;
 auto ok=[](V v){return sane(v.x)&&sane(v.y);};
 for(auto &p:s.players){
  if(p.state<Vacant||p.state>Hidden||p.kills<0||p.kills>9999||p.ammo<0||p.ammo>4||
     p.shots<0||p.shots>9999||p.style<Backflip||p.style>Rise||
     !ok(p.p)||!ok(p.from)||!ok(p.face)||!ok(p.dashDir)||p.face.len()<.99f||p.face.len()>1.01f||
     p.dashDir.len()>1.01f||fabsf(p.p.x)>34||fabsf(p.p.y)>21)return false;
  float timers[]={p.dash,p.dodgeLock,p.wait,p.charge,p.cd,p.reload,p.bloom,p.spawn,p.boost,p.parry,p.phase,p.pace,p.kneel,p.jump,p.hit};
  for(float f:timers)if(!sane(f)||f<0||f>7)return false;
  if(p.dodgeLock>boostTime||p.dash>.19f||p.charge>s.rules.charge()||p.cd>cooldown||p.bloom>1||p.pace>1.001f||
     p.kneel>1.001f||p.boost>boostTime||p.parry>.58f||p.jump>2)return false;
 }
 for(int i=0;i<s.n;i++){
  auto &b=s.shots[i];
  if(!sane(b.grace)||b.grace<0||b.grace>s.rules.lateMs*.001f||!ok(b.p)||!ok(b.v)||b.owner<0||b.owner>=seats)return false;
 }
 return true;
}
bool same(sockaddr_in a,sockaddr_in b){
 return a.sin_port==b.sin_port&&a.sin_addr.s_addr==b.sin_addr.s_addr;
}
struct Peer{
 sockaddr_in addr{};
 unsigned nonce=0,token=0,sequence=0,taps=0;
 float silent=0;
};
enum Page{Setup,Connecting,Room};
struct Session{
 Page page=Setup;
 bool host=false;
 int id=0,firstPeer=1;
 Match match;
 State view;
 Peer peers[seats];
 unsigned sequence=0,taps=0,salt=0;
 float elapsed=0,accum=0;
 const char *message="";
 void begin(bool server,sockaddr_in address,unsigned nonce){
  *this=Session{};
  host=server;page=server?Room:Connecting;salt=nonce|1;
  if(host)match.state.players[0].state=Alive;
  else{peers[0].addr=address;peers[0].nonce=salt;}
 }
 void end(const char *reason){page=Setup;message=reason;}
 Request command(Input in){
  auto &p=peers[0];
  Request r{{protocol,p.token?Control:Hello,p.nonce,p.token,++sequence}};
  r.x=int(clamp(in.aim.x,-96,96)*1024);r.y=int(clamp(in.aim.y,-96,96)*1024);
  r.keys=in.keys&31;
  for(int i=0;i<3;i++)if(in.keys&(Fire<<i)){
   unsigned bit=1u<<(8*i);taps=(taps&~(255u*bit))|((taps+bit)&(255u*bit));
  }
  r.taps=taps;
  return r;
 }
 // Only validated commands from the assigned endpoint can drive that slot.
 Header accept(sockaddr_in source,const Request &r){
  auto h=r.h;Header ignore{};
  if(h.magic!=protocol||!h.nonce||page!=Room||!host)return ignore;
  int slot=-1,empty=-1;
  for(int i=firstPeer;i<seats;i++){
   auto &p=peers[i];
   if(!p.token&&empty<0)empty=i;
   if(p.token&&same(p.addr,source)&&p.nonce==h.nonce)slot=i;
  }
  if(h.op==Hello){
   if(slot<0){
    if(empty<0||match.state.stage!=Waiting)return {protocol,Busy,h.nonce};
    slot=empty;
    peers[slot]={source,h.nonce,(salt+=0x9e3779b9u)|1u};
   }
   return {protocol,Offer,h.nonce,peers[slot].token};
  }
  if(slot<0)return ignore;
  auto &p=peers[slot];
  if(p.token!=h.token||h.seq<=p.sequence)return ignore;
  if(h.op==Leave){match.drop(slot);p=Peer{};return ignore;}
  if(h.op!=Control||r.x<-98304||r.x>98304||r.y<-98304||r.y>98304||r.keys>31)return ignore;
  auto &a=match.state.players[slot];
  if(!a.state){
   if(match.state.stage!=Waiting)return {protocol,Busy,h.nonce};
   a.state=Alive;
  }
  auto &in=match.input[slot];
  in.aim={r.x/1024.f,r.y/1024.f};
  in.keys=(in.keys&~31u)|r.keys;
  for(int i=0;i<3;i++)if((p.taps^r.taps)&(255u<<(8*i)))in.keys|=Fire<<i;
  p.taps=r.taps;p.sequence=h.seq;p.silent=0;
  return ignore;
 }
 Snapshot frame(int i)const{
  auto &p=peers[i];
  return {{protocol,Frame,p.nonce,p.token,sequence},i,match.view(i)};
 }
 void receive(sockaddr_in source,const Snapshot &s,int bytes){
  Peer &p=peers[0];auto h=s.h;
  if(host||page==Setup||bytes<int(sizeof(Header))||!same(source,p.addr)||h.magic!=protocol||h.nonce!=p.nonce)return;
  if(page==Connecting&&h.op==Busy){end("НЕТ МЕСТ ИЛИ БОЙ УЖЕ ИДЁТ");return;}
  if(page==Connecting&&h.op==Offer&&h.token){p.token=h.token;return;}
  if(!p.token||h.token!=p.token)return;
  if(h.op==Leave){end("ХОСТ ЗАКРЫЛ КОМНАТУ");return;}
  if(h.op!=Frame||bytes!=sizeof(Snapshot)||h.seq<=p.sequence||!valid(s.state,s.slot))return;
  p.sequence=h.seq;p.silent=0;id=s.slot;view=s.state;page=Room;
 }
 void update(float dt,Input in){
  if(!host){
   peers[0].silent+=dt;
   if(peers[0].silent>6)end("НЕТ ОТВЕТА ОТ ХОСТА");
   return;
  }
  for(int i=firstPeer;i<seats;i++)if(peers[i].token){
   auto &p=peers[i];p.silent+=dt;
   if(p.silent>.3f)match.input[i].keys=0;
   if(p.silent>(p.sequence?6.f:2.f)){match.drop(i);p=Peer{};}
  }
  if(firstPeer){in.keys|=match.input[0].keys&~31u;match.input[0]=in;}
  accum+=dt;
  constexpr float step=1.f/120;
  while(accum>=step){match.step(step);accum-=step;}
  view=match.view(0);sequence++;
 }
};

#ifdef _WIN32
using Handle=SOCKET;
constexpr Handle invalid=INVALID_SOCKET;
#else
using Handle=int;
constexpr Handle invalid=-1;
#endif
struct HostAddress{
 unsigned ip=0,metric=0;
 int rank=0;
 void consider(unsigned address,bool wifi,bool gateway,unsigned cost){
  if(!(address>>24)||address>>24==127||address>>16==0xa9fe||address>>24>=224)return;
  int priority=1+2*wifi+gateway;
  if(priority>rank||(priority==rank&&cost<metric)){
   ip=address;metric=cost;rank=priority;
  }
 }
};
#ifdef _WIN32
void wifiAddress(char (&text)[16]){
 ULONG size=15000;
 ULONG flags=GAA_FLAG_INCLUDE_GATEWAYS|GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER;
 for(int attempt=0;attempt<3;attempt++){
  auto *list=(IP_ADAPTER_ADDRESSES*)malloc(size);
  if(!list)return;
  ULONG result=GetAdaptersAddresses(AF_INET,flags,nullptr,list,&size);
  if(result==ERROR_BUFFER_OVERFLOW){free(list);continue;}
  HostAddress best;
  if(result==NO_ERROR)for(auto *a=list;a;a=a->Next){
   if(a->OperStatus!=IfOperStatusUp||a->IfType==IF_TYPE_SOFTWARE_LOOPBACK||a->IfType==IF_TYPE_TUNNEL)continue;
   bool gateway=false;
   for(auto *gw=a->FirstGatewayAddress;gw;gw=gw->Next){
    auto *v=(sockaddr_in*)gw->Address.lpSockaddr;
    if(v&&v->sin_family==AF_INET&&v->sin_addr.s_addr){gateway=true;break;}
   }
   for(auto *u=a->FirstUnicastAddress;u;u=u->Next){
    auto *v=(sockaddr_in*)u->Address.lpSockaddr;
    if(!v||v->sin_family!=AF_INET||u->DadState!=IpDadStatePreferred)continue;
    best.consider(ntohl(v->sin_addr.s_addr),a->IfType==IF_TYPE_IEEE80211,gateway,a->Ipv4Metric);
   }
  }
  free(list);
  unsigned ip=htonl(best.ip);
  if(ip)inet_ntop(AF_INET,&ip,text,sizeof text);
  return;
 }
}
#endif
struct Network:Session{
 Handle fd=invalid;
 char ip[16]{},local[16]{};
 void closeLink(){
  if(fd==invalid)return;
#ifdef _WIN32
  closesocket(fd);WSACleanup();
#else
  close(fd);
#endif
  fd=invalid;
 }
 void send(const void *data,int size,sockaddr_in dest){
  sendto(fd,(const char*)data,size,0,(sockaddr*)&dest,sizeof(dest));
 }
 void leave(){
  if(fd!=invalid){
   if(host){
    for(int i=firstPeer;i<seats;i++)if(peers[i].token){
     Header h{protocol,Leave,peers[i].nonce,peers[i].token};
     send(&h,sizeof h,peers[i].addr);
    }
   }else{
    auto r=command({});r.h.op=Leave;
    send(&r,sizeof r,peers[0].addr);
   }
  }
  closeLink();end("");
 }
 void edit(char c){
  size_t n=strlen(ip);
  if(c==8&&n)ip[n-1]=0;
  if(((c>='0'&&c<='9')||c=='.')&&n<15){ip[n]=c;ip[n+1]=0;}
 }
 void openLink(bool server,unsigned nonce){
  leave();
  sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(port);
#ifdef _WIN32
  WSADATA w;
  if(WSAStartup(MAKEWORD(2,2),&w)){end("ОШИБКА СЕТИ");return;}
  fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  if(fd==invalid){WSACleanup();end("СЕТЬ НЕДОСТУПНА");return;}
  u_long enable=1;
  if(ioctlsocket(fd,FIONBIO,&enable)){closeLink();end("ОШИБКА СОКЕТА");return;}
#else
  fd=socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK,IPPROTO_UDP);
  if(fd==invalid){end("СЕТЬ НЕДОСТУПНА");return;}
#endif
  if(server){
   if(bind(fd,(sockaddr*)&addr,sizeof(addr))){closeLink();end("ПОРТ ЗАНЯТ ИЛИ НЕДОСТУПЕН");return;}
   local[0]=0;
#ifdef _WIN32
   wifiAddress(local);
#elif !defined(SCOPE_SERVER)
   char name[256];addrinfo *list=nullptr,hints{};
   hints.ai_family=AF_INET;hints.ai_socktype=SOCK_DGRAM;
   if(!gethostname(name,sizeof name)&&!getaddrinfo(name,nullptr,&hints,&list)){
    for(auto *p=list;p;p=p->ai_next){
     auto &a=((sockaddr_in*)p->ai_addr)->sin_addr;
     if(ntohl(a.s_addr)>>24!=127&&inet_ntop(AF_INET,&a,local,sizeof local))break;
    }
    freeaddrinfo(list);
   }
#endif
  }else if(inet_pton(AF_INET,ip,&addr.sin_addr)!=1||!addr.sin_addr.s_addr||ntohl(addr.sin_addr.s_addr)>>24>=224){
   closeLink();end("ПРОВЕРЬ АДРЕС IPV4");return;
  }
  begin(server,addr,nonce);view=match.view(0);
 }
 void pump(float dt,Input in){
  if(page==Setup)return;
  for(int i=0;i<96;i++){
   sockaddr_in addr{};socklen_t len=sizeof(addr);
   char data[sizeof(Snapshot)+1];
   int n=recvfrom(fd,data,sizeof data,0,(sockaddr*)&addr,&len);
   if(n<0)break;
   if(host&&n==sizeof(Request)){
    Request r;memcpy(&r,data,n);auto h=accept(addr,r);
    if(h.op!=Hello)send(&h,sizeof h,addr);
   }else if(!host&&(n==sizeof(Header)||n==sizeof(Snapshot))){
    Snapshot s;memcpy((char*)&s,data,n);receive(addr,s,n);
    if(page==Setup){closeLink();return;}
   }
  }
  update(dt,in);
  if(page==Setup){closeLink();return;}
  elapsed+=dt;
  float period=page==Connecting?.18f:view.stage==Playing?1.f/60:.08f;
  if(elapsed<period&&!(in.keys&~31u))return;
  elapsed=fmodf(elapsed,period);
  if(host){
   for(int i=firstPeer;i<seats;i++)if(peers[i].sequence){
    auto s=frame(i);send(&s,sizeof s,peers[i].addr);
   }
  }else{
   auto r=command(in);send(&r,sizeof r,peers[0].addr);
  }
 }
} net;
}
