namespace versus {
struct Server:Network{
 int minPlayers=2,startDelay=10;
 float timer=0;
 void setupRoom(Rules rules){
  firstPeer=0;
  match.state.players[0]={};
  match.state.rules=rules;
  view=match.view(0);
 }
 void advanceRoom(float dt){
  auto &s=match.state;
  if(s.stage==Playing){timer=0;return;}
  if(s.stage==Results){
   timer+=dt;
   if(timer>=6){s.stage=Waiting;timer=0;}
   return;
  }
  if(s.count()<minPlayers){timer=0;return;}
  timer+=dt;
  if(timer>=startDelay){match.start();timer=0;}
 }
};
}
