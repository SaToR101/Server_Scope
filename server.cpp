#define SCOPE_SERVER
#include "game.h"
#include "network.h"
#include "server.h"
#include <chrono>
#include <thread>
#include <csignal>
#include <charconv>

using namespace versus;
using Clock=std::chrono::steady_clock;
volatile std::sig_atomic_t stopping=0;
void stopServer(int){stopping=1;}

void setting(const char *key,int &value){
 const char *text=getenv(key);
 if(!text)return;
 auto end=text+strlen(text);
 auto result=std::from_chars(text,end,value);
 if(result.ec!=std::errc{}||result.ptr!=end){
  fprintf(stderr,"Expected integer for %s\n",key);
  exit(2);
 }
}
int main(){
 Server room;
 Rules rules;
 setting("MIN_PLAYERS",room.minPlayers);
 setting("START_DELAY",room.startDelay);
 setting("BULLET_SPEED",rules.speed);
 setting("TURN_SPEED",rules.turn);
 setting("WHITE_MS",rules.whiteMs);
 setting("GOLD_MS",rules.goldMs);
 setting("LATE_MS",rules.lateMs);
 setting("RADIUS_TENTHS",rules.radiusTenths);
 setting("LOOK_AHEAD",rules.lookAhead);
 if(!rules.valid()||room.minPlayers<2||room.minPlayers>seats||room.startDelay<1||room.startDelay>300){
  fprintf(stderr,"Invalid server settings. Check ranges in compose.yaml\n");
  return 2;
 }
 yard();
 room.openLink(true,unsigned(Clock::now().time_since_epoch().count()));
 if(room.page!=Room){fprintf(stderr,"UDP %d: %s\n",port,room.message);return 1;}
 room.setupRoom(rules);
 std::signal(SIGTERM,stopServer);
 std::signal(SIGINT,stopServer);
 setvbuf(stdout,nullptr,_IOLBF,0);
 printf("SCOPE UDP %d, starts %d s after %d players join\n",port,room.startDelay,room.minPlayers);
 auto last=Clock::now();
 int count=-1,stage=-1;
 while(!stopping){
  auto now=Clock::now();
  float dt=minf(.1f,std::chrono::duration<float>(now-last).count());
  last=now;
  room.pump(dt,{});
  room.advanceRoom(dt);
  auto &s=room.match.state;
  if(count!=s.count()||stage!=s.stage){
   count=s.count();stage=s.stage;
   printf("%s  %d/%d\n",stage==Waiting?"waiting":stage==Playing?"playing":"results",count,seats);
  }
  std::this_thread::sleep_until(now+std::chrono::microseconds(4167));
 }
 room.leave();
}
