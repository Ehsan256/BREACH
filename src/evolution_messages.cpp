#include "evolution_messages.h"
#include "pvp.h"
#include "ui/ui_icons.h"
#include <algorithm>
#include <cmath>

namespace {
const Vec3 CYAN(.38f,.90f,1.f),GOLD(1.f,.80f,.26f),PINK(1.f,.46f,.70f),RED(1.f,.40f,.34f),GREEN(.52f,.95f,.56f),VIOLET(.74f,.58f,1.f),ORANGE(1.f,.60f,.24f);
typedef EvoMsgText T;
const T promoted[]={{"NEXT TOOL, PLEASE","The workshop is open."},{"FRESH GUN DAY","Handle with some care."},{"LEVEL UP","Nobody read the manual."},{"UPGRADED","Your old gun sends its regards."},
    {"KEEP CLIMBING","The ladder likes you."},{"NEW TOY","Try not to lose this one."},{"DELIVERED","Rate your shot from 1 to 5."},{"SMOOTH","Even the crosshair nodded."}};
const T first[]={{"FIRST!","The ice is broken. Somebody mop the floor."},{"EARLY BIRD","{name} was the worm."},{"RIBBON CUT","The match is officially open."},{"OPENING ACT","Hard to follow that one."},{"WARM-UP IS OVER","{name} noticed first."}};
const T dbl[]={{"TWO FOR ONE","Today only."},{"DOUBLE SCOOP","Extra sprinkles."},{"PAIR OF ACES","Nice hand."},{"BUY ONE, GET ONE","No refunds."},{"ENCORE","The crowd asked, you delivered."}};
const T triple[]={{"HAT TRICK","Please collect the hats."},{"THREE IN A ROW","Somebody call the referee."},{"TRIPLE DECKER","With extra cheese."},{"THREE COURSE MEAL","Dessert was {name}."},{"TRIO COMPLETE","They are starting a band."}};
const T multi[]={{"TRAFFIC JAM","{n} down. Please keep moving."},{"GROUP DISCOUNT","{n} at once is a very good deal."},{"SPRING CLEANING","{n} spots gone."},{"BOWLING NIGHT","{n} pins, one roll."},{"ALL YOU CAN EAT","{n} plates and still hungry."}};
const T streak[]={{"STILL WARM","{n} in one life. Somebody bring water."},{"ON A ROLL","{n} and counting. With butter."},{"UNPLUG THEM","{n} without a break."},{"BOSS MUSIC","{n} in a row. Do you hear it too?"},{"NOT EVEN SWEATING","{n} so far. Hydrate anyway."},{"MAIN CHARACTER","{n} scenes, no stunt double."}};
const T longshot[]={{"SPECIAL DELIVERY","{n} meters, no postage."},{"DIFFERENT TIME ZONE","{n} meters away. It is tomorrow there."},{"NICE TELESCOPE","{n} meters. Seen any planets?"},{"LONG DISTANCE CALL","{n} meters. {name} picked up."},{"HELLO FROM OVER HERE","{n} meters, give or take a sandwich."}};
const T point[]={{"PERSONAL SPACE","{name} forgot about it."},{"TOO CLOSE","You could count the buttons."},{"GROUP HUG","Interrupted."},{"NICE TO MEET YOU","{name} says bye."},{"ELBOW ROOM","Made some."}};
const T headshot[]={{"HAT REMOVED","It was a nice hat, {name}."},{"BRAIN FREEZE","{name} thought too fast."},{"RIGHT ON THE BUTTON","The button was on top."},{"HEADLINE NEWS","{name} made the front page."},{"KNOCK KNOCK","Somebody was home."},{"PERFECT HAIRCUT","A little off the top."}};
const T slap[]={{"SLAP OF SHAME","{name} drops one gun. Manners matter."},{"HANDS-ON LEARNING","{name} goes back one gun."},{"BONK","{name} lost a gun and some pride."},{"RETURN TO SENDER","One gun back for {name}."},{"HIGH FIVE","In the face. {name} drops one gun."},{"CUSTOMER SERVICE","{name} has been downgraded."}};
const T slapSoft[]={{"SLAP","It counts. The gun stays for now."},{"OLD SCHOOL","{name} felt that one."},{"NO BULLETS NEEDED","Good for the budget."},{"HANDMADE","Every slap is a little different."},{"SWATTED","{name} was buzzing around."}};
const T slapBack[]={{"SLAPPED BACK","{name} started it."},{"RIGHT BACK AT YOU","With interest, {name}."},{"SLAP EXCHANGE","{name} got the better offer."},{"BOOMERANG","It came back for {name}."},{"RETURN POLICY","{name} accepted the return."}};
const T slapped[]={{"SLAPPED","{name} took you down one gun."},{"ONE STEP BACK","{name} says hello. With a palm."},{"THAT STINGS","{name} pressed undo on your gun."},{"DOWNGRADED","{name} has very fast hands."},{"OUCH, AND ALSO OUCH","One gun lost to {name}."},{"BACK TO THE SHOP","{name} returned your gun."}};
const T slappedSoft[]={{"SLAPPED","Your gun is safe. Your cheek is not."},{"RED CHEEK","{name} left a print."},{"WAS THAT A HAND?","Yes. It was {name}."},{"PAT ON THE BACK","A little hard, {name}."},{"HELLO, PALM","You kept your gun at least."}};
const T bounty[]={{"BOUNTY CLAIMED","{name} was in first place. Was."},{"CROWN DELIVERY","{name} dropped something shiny."},{"TOP OF THE LIST","Crossed off: {name}."},{"BIG FISH","{name} got away zero times."},{"KNOCKED OFF THE POSTER","{name} looked good up there."}};
const T lead[]={{"THE FRONT IS YOURS","Everybody can see your back now."},{"COMING THROUGH","You are in the lead."},{"POLE POSITION","No brakes from here."},{"NEW LEADER","It is you. Act natural."},{"TOP OF THE LADDER","Nice view, windy though."}};
const T leadLost[]={{"OVERTAKEN","{name} forgot to signal."},{"SECOND PLACE","{name} borrowed the lead. Get it back."},{"PASSED ON THE LEFT","That was {name}."},{"LEAD LOST","Last seen with {name}."},{"HEY, THAT WAS MINE","{name} is in front now."}};
const T comeback[]={{"FROM LAST TO FIRST","Somebody write a movie about this."},{"PLOT TWIST","Last place is now first place."},{"ELEVATOR FIXED","Straight from the basement to the top."},{"SURPRISE","Nobody was looking at last place."},{"WHAT A CLIMB","The ladder needs a rest."}};
const T stuck[]={{"THIS GUN HATES YOU","Reloads are 25% faster until your next kill."},{"STUCK","Faster reloads now. Kick it if it helps."},{"SAME GUN AGAIN","You two should talk. Reloads are faster."},{"WRITER'S BLOCK","Faster reloads until the next kill."},{"TRY THE OTHER END","Reloads are faster until your next kill."}};
const T oneAway[]={{"ONE KILL FROM THE KATANA","Deep breath."},{"SO CLOSE","One kill and the katana is yours."},{"ALMOST GOLDEN","One more. No pressure at all."},{"LAST GUN","After this one it gets sharp."},{"DO NOT PANIC","One kill to the katana. Panic a little."}};
const T goldMe[]={{"GOLDEN KATANA","Two clean hits. One kill wins. Run!"},{"YOU ARE THE TARGET","One katana kill wins it. Everybody knows."},{"ALL THAT GLITTERS","It is you. One kill wins the match."},{"SHARP DRESSED","Gold suits you. One kill wins."},{"LAST DANCE","One katana kill and it is over."}};
const T goldOther[]={{"{name} WENT GOLD","Two hits kills. Keep your distance!"},{"GET {name}!","One katana kill ends the match."},{"SHINY AND DANGEROUS","{name} has the katana."},{"EVERYBODY VS {name}","One katana kill and it is over."},{"RUN OR SHOOT","{name} has the golden katana."}};
const T goldKill[]={{"KATANA DENIED","{name} is still golden. Stay ready."},{"NOT TODAY, {name}","The katana is not gone. Do it again."},{"POLISH THIS","{name} will be back, still golden."},{"SAVED THE MATCH","For now. {name} keeps the katana."},{"GOLD DUST","{name} is down. Not out."}};
const T goldStill[]={{"STILL GOLDEN","The katana stays with you."},{"SCRATCHED, NOT BROKEN","You keep the katana. Go again."},{"GOLD DOES NOT RUST","Same katana, next life."},{"SO CLOSE","The katana waits for you."},{"BRB","You keep the katana."}};
const T revenge[]={{"ACCOUNT SETTLED","{name}, paid in full."},{"AS I WAS SAYING","{name} interrupted you earlier."},{"REMEMBER ME?","{name} does now."},{"KARMA EXPRESS","{name} signed for it."},{"PLOT ARMOR EXPIRED","Better luck next episode, {name}."},{"YOUR TURN, {name}","Fair is fair."}};
const T repeat[]={{"THE USUAL?","{name}, number {n}. Same table."},{"REGULAR CUSTOMER","{name} gets a loyalty card. Visit {n}."},{"WE MEET AGAIN","{name}, {n} times now."},{"SEASON {n}","Starring {name}."},{"HELLO AGAIN","{name}, that makes {n}."},{"BUS STOP","{name} arrives every few minutes. {n} so far."}};
const T again[]={{"{name}. AGAIN.","That is {n}. Try another route."},{"SOMEBODY HAS YOUR ADDRESS","{name}, {n} times now."},{"DEJA VU","{name}, {n} times. Have we met?"},{"PLAN B?","{name} has read plan A {n} times."},{"SMALL MAP","{name} found you {n} times."}};
const T reloading[]={{"BAD TIME TO RELOAD","{name} did not wait."},{"ONE MOMENT PLEASE","{name} said no."},{"MAGAZINE BREAK","{name} skipped the line."},{"ALMOST LOADED","{name} heard the click."},{"HOLD THAT THOUGHT","And that magazine. Said {name}."}};
const T self[]={{"THAT WAS YOU","Points for honesty."},{"OWN GOAL","The crowd is confused."},{"NEW TECHNIQUE","Needs some work."},{"WRONG END","The other side is for enemies."},{"SCIENCE!","Experiment complete."},{"GRAVITY 1, YOU 0","Or whatever that was."}};
const T boxLost[]={{"GONE BEFORE THE GIFT","The box keeps it."},{"RETURN TO WAREHOUSE","You missed your own surprise."},{"NOBODY HOME","The present went back."},{"SO CLOSE","The box was almost finished."},{"MISSED DELIVERY","We will try again later."}};
const T victory[]={{"YOU WIN","Bow. Slowly. For the cameras."},{"SHARPEST IN THE ROOM","The katana agrees."},{"LADDER COMPLETE","There is nothing left to climb."},{"CHAMPION","Autographs after the match."},{"THAT WAS TIDY","One ladder, one katana, one winner."}};
const T defeat[]={{"{name} WINS","Good match. Rematch?"},{"{name} TAKES IT","You kept it interesting."},{"{name} WINS","The katana had an opinion."},{"{name} GOT THERE FIRST","The ladder will be back."},{"{name} WINS","Blame the chicken."}};
const T fFirst[]={{"{name} drew first",""},{"{name} opened the match",""},{"{name} was in a hurry",""}};
const T fSlap[]={{"{name} slapped {gun} back one gun",""},{"{gun} lost a gun to {name}'s palm",""},{"{name} taught {gun} some manners",""}};
const T fGold[]={{"{name} stopped the golden katana",""},{"{name} dulled {gun}'s katana for a bit",""},{"Not today, {gun}. Thanks to {name}",""}};
const T fMulti[]={{"{name} is on a spree",""},{"{name} brought a broom",""},{"{name} did not leave any for you",""}};
const T fDrop[]={{"Mystery box incoming. Look up!",""},{"Something fell off a plane",""},{"A box. Nobody ordered it.",""}};
const T fOpen[]={{"{name} is opening the box",""},{"{name} could not resist the box",""},{"{name} shakes the box",""}};
const T fItem[]={{"{name} got: {gun}",""},{"{name} unpacked: {gun}",""},{"The box gave {name}: {gun}",""}};
const T fGone[]={{"The box got bored and left",""},{"Nobody wanted the box",""},{"The box flew home",""}};
const T fBoost[]={{"Underdog help for {name}: {gun}",""},{"{name} gets a push: {gun}",""},{"Do not laugh yet. {name} got: {gun}",""}};
const T fLead[]={{"{name} takes the lead",""},{"{name} is in front now",""},{"New leader: {name}",""}};
#define POOL(a) a,(int)(sizeof(a)/sizeof(*a))
const EvoMsgDef defs[EVM_COUNT]={
    {"NEW GUN",ICON_ARROW,CYAN,2,EVS_POP,POOL(promoted)},{"FIRST KILL",ICON_FLAG,GOLD,6,EVS_FANFARE,POOL(first)},{"DOUBLE",ICON_MEDAL_MULTIKILL,CYAN,5,EVS_POP,POOL(dbl)},
    {"TRIPLE",ICON_MEDAL_MULTIKILL,VIOLET,6,EVS_FANFARE,POOL(triple)},{"MULTI KILL",ICON_MEDAL_MULTIKILL,PINK,7,EVS_FANFARE,POOL(multi)},{"KILL STREAK",ICON_MEDAL_STREAK,ORANGE,5,EVS_FANFARE,POOL(streak)},
    {"LONG SHOT",ICON_MEDAL_HEADSHOT,GREEN,4,EVS_POP,POOL(longshot)},{"POINT BLANK",ICON_BOMB,ORANGE,3,EVS_POP,POOL(point)},{"HEADSHOT",ICON_MEDAL_HEADSHOT,GOLD,3,EVS_POP,POOL(headshot)},
    {"MELEE KILL",ICON_EVO_HAND,PINK,7,EVS_SLAP,POOL(slap)},{"MELEE KILL",ICON_EVO_HAND,PINK,5,EVS_SLAP,POOL(slapSoft)},{"REVENGE",ICON_EVO_HAND,PINK,7,EVS_SLAP,POOL(slapBack)},
    {"YOU LOST A GUN",ICON_EVO_HAND,RED,8,EVS_SLAP,POOL(slapped)},{"MELEE KILL",ICON_EVO_HAND,RED,5,EVS_SLAP,POOL(slappedSoft)},{"LEADER DOWN",ICON_EVO_CROWN,GOLD,6,EVS_FANFARE,POOL(bounty)},
    {"FIRST PLACE",ICON_EVO_CROWN,GOLD,5,EVS_FANFARE,POOL(lead)},{"LEAD LOST",ICON_EVO_CROWN,RED,4,EVS_SAD,POOL(leadLost)},{"COMEBACK",ICON_MEDAL_STREAK,GREEN,7,EVS_FANFARE,POOL(comeback)},
    {"THREE DEATHS ON ONE GUN",ICON_EVO_CLOCK,ORANGE,4,EVS_SAD,POOL(stuck)},{"KATANA IS NEXT",ICON_OBJECTIVE,GOLD,6,EVS_POP,POOL(oneAway)},{"FINAL STEP",ICON_KNIFE,GOLD,10,EVS_GOLD,POOL(goldMe)},
    {"FINAL STEP",ICON_KNIFE,GOLD,9,EVS_GOLD,POOL(goldOther)},{"GOLDEN PLAYER DOWN",ICON_MEDAL_REVENGE,GOLD,8,EVS_FANFARE,POOL(goldKill)},{"KATANA KEPT",ICON_KNIFE,GOLD,8,EVS_SAD,POOL(goldStill)},
    {"REVENGE",ICON_MEDAL_REVENGE,VIOLET,5,EVS_POP,POOL(revenge)},{"SAME VICTIM",ICON_SKULL,ORANGE,4,EVS_POP,POOL(repeat)},{"SAME KILLER",ICON_SKULL,RED,6,EVS_SAD,POOL(again)},
    {"CAUGHT RELOADING",ICON_EVO_CLOCK,RED,6,EVS_SAD,POOL(reloading)},{"SELF-INFLICTED",ICON_BOMB,RED,6,EVS_SAD,POOL(self)},{"MYSTERY BOX",ICON_EVO_GIFT,VIOLET,5,EVS_SAD,POOL(boxLost)},
    {"VICTORY",ICON_EVO_TROPHY,GOLD,10,EVS_WIN,POOL(victory)},{"MATCH OVER",ICON_EVO_TROPHY,RED,10,EVS_LOSE,POOL(defeat)},
    {"",ICON_FLAG,GOLD,0,EVS_NONE,POOL(fFirst)},{"",ICON_EVO_HAND,PINK,0,EVS_NONE,POOL(fSlap)},{"",ICON_KNIFE,GOLD,0,EVS_NONE,POOL(fGold)},{"",ICON_MEDAL_MULTIKILL,ORANGE,0,EVS_NONE,POOL(fMulti)},
    {"",ICON_EVO_GIFT,VIOLET,0,EVS_WHISTLE,POOL(fDrop)},{"",ICON_EVO_GIFT,VIOLET,0,EVS_NONE,POOL(fOpen)},{"",ICON_EVO_GIFT,VIOLET,0,EVS_NONE,POOL(fItem)},{"",ICON_EVO_GIFT,VIOLET,0,EVS_NONE,POOL(fGone)},
    {"",ICON_STIM,GREEN,0,EVS_NONE,POOL(fBoost)},{"",ICON_EVO_CROWN,GOLD,0,EVS_NONE,POOL(fLead)}};
#undef POOL
void fill(std::string& s,const char* key,const std::string& v){for(size_t at;(at=s.find(key))!=std::string::npos;)s.replace(at,std::char_traits<char>::length(key),v);}
std::string upper(std::string s){for(char& c:s)if(c>='a'&&c<='z')c-=32;return s;}
}
const EvoMsgDef& evoMsgDef(int kind){return defs[kind<0||kind>=EVM_COUNT?0:kind];}
std::string evoMsgName(const std::string& raw) {
    std::string s;for(unsigned char c:raw)if(c>=32&&c<127&&c!='{'&&c!='}'){s.push_back((char)c);if(s.size()==16)break;}
    while(!s.empty()&&s.back()==' ')s.pop_back();
    return s.empty()?"PLAYER":s;
}
EvoMsg evoMsgMake(EvoMsgBoard& b,int kind,const EvoMsgVars& v) {
    const auto& d=evoMsgDef(kind);EvoMsg m;m.kind=kind;m.icon=d.icon;m.color=d.color;m.priority=d.priority;m.sound=d.sound;m.label=d.label;
    b.rng=b.rng*1664525u+1013904223u;
    int pick=(int)((b.rng>>16)%(unsigned)d.count);const auto last=b.lastText.find(kind);
    if(last!=b.lastText.end()&&last->second==pick)pick=(pick+1+(int)((b.rng>>8)%(unsigned)std::max(1,d.count-1)))%d.count;
    if(last!=b.lastText.end()&&last->second==pick)pick=(pick+1)%d.count;
    b.lastText[kind]=pick;
    m.head=d.text[pick].head;m.line=d.text[pick].line;
    for(std::string* s:{&m.head,&m.line}){const bool shout=s==&m.head&&kind<EVM_CARDS;fill(*s,"{name}",shout?upper(v.name):v.name);fill(*s,"{gun}",v.gun);fill(*s,"{n}",std::to_string(v.n));}
    if(m.priority>=8)m.seconds=3.4f;
    return m;
}
void evoMsgPush(EvoMsgBoard& b,EvoMsg m,float now) {
    m.at=now;
    // The queue stays short: the most important first, and of one kind only the newest.
    b.queue.erase(std::remove_if(b.queue.begin(),b.queue.end(),[&](const EvoMsg& q){return q.kind==m.kind;}),b.queue.end());
    auto at=std::find_if(b.queue.begin(),b.queue.end(),[&](const EvoMsg& q){return q.priority<m.priority;});
    b.queue.insert(at,std::move(m));if(b.queue.size()>3)b.queue.resize(3);
}
void evoMsgFeed(EvoMsgBoard& b,EvoMsg m,float now) {
    m.at=now;m.seconds=EVM_FEED_SECONDS;b.feed.push_back(std::move(m));if(b.feed.size()>3)b.feed.erase(b.feed.begin());
}
bool evoMsgTick(EvoMsgBoard& b,float now) {
    b.feed.erase(std::remove_if(b.feed.begin(),b.feed.end(),[&](const EvoMsg& m){return now>=m.at+m.seconds||now<m.at-1;}),b.feed.end());
    b.queue.erase(std::remove_if(b.queue.begin(),b.queue.end(),[&](const EvoMsg& m){return now>=m.at+EVM_STALE+m.priority*.15f||now<m.at-1;}),b.queue.end());
    if(b.queue.empty())return false;
    if(b.showing(now)) {
        const float age=now-b.cardAt;
        const bool better=b.queue[0].priority>b.card.priority&&age>=EVM_MIN_SHOW,routine=b.card.priority<=5&&age>=1.5f;
        if(!better&&!routine)return false;
    }
    b.card=b.queue[0];b.cardAt=now;b.queue.erase(b.queue.begin());return true;
}
int evoMsgForKill(const EvoKillFact& f,int me) {
    if(f.flags&EVF_WIN)return -1;                                      // the victory screen speaks for itself
    if(f.flags&EVF_SELF)return f.victim==me?EVM_SELF:-1;
    if(f.killer==me) {
        if(f.flags&EVF_HOLDER)return EVM_GOLD_KILL;
        if(f.flags&EVF_SLAP)return f.flags&EVF_REVENGE?EVM_SLAP_BACK:f.flags&EVF_LOST?EVM_SLAP:EVM_SLAP_SOFT;
        if(f.flags&EVF_FIRST)return EVM_FIRST_BLOOD;
        if(f.multi>=4)return EVM_MULTI;if(f.multi==3)return EVM_TRIPLE;
        if(f.flags&EVF_BOUNTY)return EVM_BOUNTY;
        if(f.multi==2)return EVM_DOUBLE;
        if(f.streak>=5&&f.streak%5==0)return EVM_STREAK;
        if(f.flags&EVF_REVENGE)return EVM_REVENGE;
        if(f.flags&EVF_LONG)return EVM_LONG_SHOT;
        if(f.flags&EVF_REPEAT)return EVM_REPEAT;
        if(f.flags&EVF_HEAD)return EVM_HEADSHOT;
        if(f.flags&EVF_POINT)return EVM_POINT_BLANK;
        return EVM_PROMOTED;
    }
    if(f.victim==me) {
        if(f.flags&EVF_HOLDER)return EVM_GOLD_STILL;
        if(f.flags&EVF_SLAP)return f.flags&EVF_LOST?EVM_SLAPPED:EVM_SLAPPED_SOFT;
        if(f.flags&EVF_RELOADING)return EVM_RELOADING;
        if(f.flags&EVF_REPEAT)return EVM_KILLED_AGAIN;
    }
    return -1;
}
int evoMsgFeedForKill(const EvoKillFact& f,int me) {
    if((f.flags&(EVF_SELF|EVF_WIN))||f.killer==me)return -1;
    if(f.flags&EVF_HOLDER)return f.victim==me?-1:EVM_F_GOLD;
    if(f.flags&EVF_LOST)return f.victim==me?-1:EVM_F_SLAP;
    if(f.flags&EVF_FIRST)return EVM_F_FIRST;
    return f.multi==3?EVM_F_MULTI:-1;
}
EvoStageNews evoMsgStages(EvoStageWatch& w,const PvpMatch& m,int me) {
    EvoStageNews news;const auto* p=m.find(me);if(!p)return news;
    const int last=m.evolutionStageCount()-1;
    int best=-1,second=-1,bestId=0,low=1<<20;
    for(const auto& q:m.pl)if(q.present){if(q.evolutionStage>best){second=best;best=q.evolutionStage;bestId=q.id;}else second=std::max(second,q.evolutionStage);low=std::min(low,q.evolutionStage);}
    const bool leads=bestId==me&&second<best&&best>0,behind=best>p->evolutionStage;
    if(w.epoch!=m.epoch){                                              // a late joiner starts from the present, not from old news
        w=EvoStageWatch();w.epoch=m.epoch;w.stage=p->evolutionStage;w.struggle=p->evolution.deathsAtStage;w.leads=leads;w.passed=behind;
        for(const auto& q:m.pl)if(q.present)w.stages[q.id]=q.evolutionStage;
        return news;
    }
    if(p->evolutionStage>w.stage&&p->evolutionStage==last-1)news.mine.push_back(EVM_ONE_AWAY);
    if(p->evolutionStage>w.stage&&p->evolutionStage==last)news.mine.push_back(EVM_GOLD_ME);
    if(p->evolution.deathsAtStage>=3&&w.struggle<3&&p->evolutionStage==w.stage&&p->evolutionStage<last)news.mine.push_back(EVM_STUCK);
    w.last|=best-p->evolutionStage>=4&&p->evolutionStage==low;
    if(w.last&&!behind&&p->evolutionStage<last){news.mine.push_back(EVM_COMEBACK);w.last=false;w.leads=leads;w.passed=false;}
    else if(leads&&!w.leads&&w.passed&&p->evolutionStage<last){news.mine.push_back(EVM_LEAD);w.passed=false;}
    if(behind&&!w.passed){w.passed=true;if(w.leads){news.passedBy=bestId;if(best<last)news.mine.push_back(EVM_LEAD_LOST);}w.leads=false;}
    if(leads)w.leads=true;
    for(const auto& q:m.pl)if(q.present) {
        const auto old=w.stages.find(q.id);
        if(old!=w.stages.end()&&q.id!=me&&old->second<last&&q.evolutionStage==last)news.goldOther=q.id;
        w.stages[q.id]=q.evolutionStage;
    }
    w.stage=p->evolutionStage;w.struggle=p->evolution.deathsAtStage;return news;
}

// ---- sounds. Small and dry on purpose: they sit under gunfire and must never mask a footstep for long. ----
const std::vector<short>& evoSoundPcm(int id) {
    static std::vector<short> bank[EVS_COUNT];
    id=id<0||id>=EVS_COUNT?0:id;auto& out=bank[id];if(!out.empty())return out;
    const float R=(float)EVO_SOUND_RATE;
    std::vector<float> s;unsigned noise=0x1234567u+id*977u;
    auto need=[&](float sec){s.resize(std::max(s.size(),(size_t)(sec*R)),0.f);};
    auto white=[&]{noise^=noise<<13;noise^=noise>>17;noise^=noise<<5;return (float)(noise&0xffff)/32768.f-1.f;};
    // wave: 0 sine, 1 soft square, 2 triangle. Pitch glides from f0 to f1.
    auto tone=[&](float at,float len,float f0,float f1,float vol,int wave,float decay){
        need(at+len);float ph=0;const int n=(int)(len*R),o=(int)(at*R);
        for(int i=0;i<n;i++){const float u=(float)i/n;ph+=(f0+(f1-f0)*u)/R;const float x=std::sin(ph*2*PI);
            const float v=wave==1?std::tanh(3*x)*.7f:wave==2?std::asin(x)*(2/PI):x;
            s[o+i]+=v*vol*std::exp(-u*decay)*std::min(1.f,i/90.f)*std::min(1.f,(n-i)/160.f);}
    };
    auto hiss=[&](float at,float len,float vol,float cut,float decay){
        need(at+len);float lp=0;const int n=(int)(len*R),o=(int)(at*R);
        for(int i=0;i<n;i++){const float u=(float)i/n;lp+=cut*(white()-lp);s[o+i]+=lp*vol*std::exp(-u*decay)*std::min(1.f,i/40.f)*std::min(1.f,(n-i)/160.f);}
    };
    auto note=[](int semi){return 440.f*std::pow(2.f,semi/12.f);};
    switch(id) {
        case EVS_POP: tone(0,.07f,420,900,.5f,0,2);tone(.06f,.14f,note(7),note(7),.34f,2,4);break;
        case EVS_SLAP: hiss(0,.11f,1.5f,.65f,7);tone(0,.09f,260,90,.7f,0,3);hiss(.05f,.18f,.35f,.3f,5);tone(.12f,.22f,900,1500,.12f,2,3);break;
        case EVS_FANFARE: {const int n[]={3,7,10,15};for(int i=0;i<4;i++){tone(i*.09f,i==3?.42f:.12f,note(n[i]),note(n[i]),.30f,1,i==3?3.f:1.5f);tone(i*.09f,i==3?.42f:.12f,note(n[i]-12),note(n[i]-12),.22f,2,3);}break;}
        case EVS_GOLD: {const int n[]={-9,-2,3,10};for(int i=0;i<4;i++)tone(i*.13f,1.15f-i*.13f,note(n[i]),note(n[i]),.24f,2,2.2f);hiss(0,.9f,.35f,.9f,5);tone(.52f,.8f,note(22),note(22),.16f,0,4);tone(.60f,.7f,note(27),note(27),.12f,0,4);break;}
        case EVS_SAD: {const int n[]={-2,-3,-4,-5};for(int i=0;i<4;i++)tone(i*.17f,i==3?.5f:.15f,note(n[i]),note(n[i]-(i==3?2:0)),.30f,1,i==3?2.f:1.f);break;}
        case EVS_TICK: tone(0,.03f,1500,1100,.42f,1,3);break;
        case EVS_JINGLE: {const int n[]={10,14,17,22,26};for(int i=0;i<5;i++)tone(i*.065f,.34f,note(n[i]),note(n[i]),.24f,2,4);break;}
        case EVS_CLUCK: tone(0,.05f,620,980,.5f,1,1);tone(.07f,.05f,600,900,.45f,1,1);tone(.15f,.17f,760,1250,.55f,1,2);break;
        case EVS_SQUEAK: tone(0,.09f,900,2100,.35f,2,1);tone(.09f,.10f,2100,1300,.30f,2,2);break;
        case EVS_HIC: tone(0,.06f,330,720,.6f,1,1);tone(.06f,.05f,720,300,.4f,1,3);break;
        case EVS_WHISTLE: tone(0,1.1f,1900,620,.24f,0,.4f);tone(0,1.1f,1915,628,.12f,0,.4f);break;
        case EVS_LAND: tone(0,.22f,150,45,.9f,0,4);hiss(0,.16f,.8f,.25f,6);tone(.10f,.2f,note(15),note(15),.16f,2,4);break;
        case EVS_CONFETTI: hiss(0,.07f,1.2f,.8f,5);tone(0,.08f,300,1200,.4f,0,2);for(int i=0;i<7;i++)tone(.08f+i*.05f,.09f,1400+white()*500,1700,.13f,2,3);break;
        case EVS_BOING: {need(.4f);float ph=0;for(int i=0;i<(int)(.4f*R);i++){const float t=i/R;ph+=(230+190*std::sin(t*48)*std::exp(-t*6)+t*300)/R;s[i]+=std::sin(ph*2*PI)*.45f*std::exp(-t*7);}break;}
        case EVS_JET: hiss(0,.28f,1.1f,.18f,1);tone(0,.28f,95,110,.22f,1,1);break;
        case EVS_DISCO: {   // two bars at 118 bpm: kick, off-beat hat, walking bass and a small riff
            const float beat=60.f/118.f;const int bass[]={-24,-12,-24,-17,-21,-9,-19,-7};const int riff[]={3,-99,7,10,-99,8,7,3,3,-99,7,12,-99,10,8,7};
            for(int i=0;i<8;i++){tone(i*beat,.16f,130,46,.62f,0,4);hiss(i*beat+beat*.5f,.05f,.30f,.95f,4);tone(i*beat,beat*.42f,note(bass[i]),note(bass[i]),.26f,1,2);tone(i*beat+beat*.5f,beat*.35f,note(bass[i]+12),note(bass[i]+12),.18f,1,3);}
            for(int i=0;i<16;i++)if(riff[i]>-90)tone(i*beat*.5f,.16f,note(riff[i]),note(riff[i]),.15f,2,3);
            need(8*beat);s.resize((size_t)(8*beat*R));break;}
        case EVS_WIN: {const int n[]={3,3,3,7,10,7,10,15};const float at[]={0,.12f,.24f,.36f,.54f,.72f,.84f,.98f};for(int i=0;i<8;i++){const float len=i==7?.8f:.14f;tone(at[i],len,note(n[i]),note(n[i]),.26f,1,i==7?2.f:1.5f);tone(at[i],len,note(n[i]-12),note(n[i]-12),.2f,2,2);if(i==7){tone(at[i],len,note(7),note(7),.18f,1,2);tone(at[i],len,note(10),note(10),.18f,1,2);}}break;}
        case EVS_LOSE: {const int n[]={3,1,-2,-5};for(int i=0;i<4;i++)tone(i*.2f,i==3?.7f:.22f,note(n[i]),note(n[i]),.26f,2,i==3?2.5f:1.5f);break;}
        case EVS_BUBBLE: tone(0,.12f,300,900,.45f,0,1.5f);tone(.10f,.12f,500,1300,.3f,0,2);break;
    }
    out.reserve(s.size());for(float v:s)out.push_back((short)(std::tanh(v)*26000.f));
    return out;
}
