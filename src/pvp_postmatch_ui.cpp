#include "game.h"
#include "pad.h"
#include "match_stats.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

void Game::pvpDrawSummary() {
    if(!pvpOn()||!pvpm.over)return;
    if(msUi.open){matchModalDraw();return;}
    const auto summary=pvpm.summary();const auto l=pvpPostLayout(width,height);const float u=l.ui;
    const Vec4 dim(.56f,.65f,.71f,1),white(.91f,.95f,.98f,1),gold(.98f,.77f,.34f,1),green(.38f,.88f,.68f,1);
    const Vec4 red(1.f,.45f,.40f,1);
    // what it means for the person looking at it
    const PvpRow* mine=nullptr;int place=0;
    for(int i=0;i<(int)summary.rows.size();i++)if(summary.rows[i].id==pvpLocalId()){mine=&summary.rows[i];place=i+1;}
    const bool won=mine&&!summary.draw&&mine->winnerSide;
    const bool verdict=mine&&!infectionOn()&&!huntOn()&&!serverEnabled();
    const std::string title=summary.draw?(deathRaceOn()?"NO WINNER":"DRAW"):!verdict?summary.headline:won?"VICTORY":"DEFEAT";
    const Vec4 accent=summary.draw||!verdict?gold:won?green:red;
    const bool huntSummary=huntOn(),huntStage=huntResultActive();
    if(huntSummary)huntHud();
    else{hud.rect(0,0,(float)width,(float)height,{.007f,.015f,.025f,.94f});
        hud.rect(l.x,l.y,l.w,l.h,{.026f,.044f,.061f,1});hud.rect(l.x,l.y,l.w,3*u,accent);}
    // Draw geometry before text: all font calls switch the HUD texture.
    struct Text {float x,y,s;Vec4 color;std::string value;};std::vector<Text> texts;
    auto text=[&](float x,float y,float scale,Vec4 color,const std::string& value){texts.push_back({x,y,scale*u,color,value});};
    auto right=[&](float x,float y,float scale,Vec4 color,const std::string& value){text(x-fontSmall.measure(value,scale*u),y,scale,color,value);};
    auto fit=[&](std::string value,float maxWidth,float scale){while(value.size()>2&&fontSmall.measure(value,scale*u)>maxWidth)value.pop_back();return value;};
    const float left=l.x+20*u;
    const NetLobbyPlayer* me=nullptr;for(const auto& p:pvpPost.lobby.p)if(p.id==pvpLocalId())me=&p;
    if(!huntStage)pvpDrawProgress(l);
    if(!huntSummary){
    text(left,l.y+17*u,.34f,dim,std::string("MATCH COMPLETE  /  ")+PVP_MODE_NAMES[pvpm.mode]+"  /  "+mapDisplayName(mapIndex));
    text(left,l.y+39*u,.87f,accent,fit(title,520*u,.87f));
    std::string story;
    auto say=[&](const std::string& s){if(!s.empty())story+=(story.empty()?"":"  /  ")+s;};
    if(verdict&&!summary.draw)say(summary.headline);
    if(trainOn())say(trainOutcomeName(train.outcome));
    if(deathRaceOn()){char b[40];std::snprintf(b,sizeof b,"RACE TIME %d:%04.1f",int(race.time)/60,std::fmod(race.time,60.f));say(b);}
    say(summary.reason);
    if(verdict&&!pvpm.teamMode())say("YOU FINISHED "+placeText(place)+" OF "+std::to_string(summary.rows.size()));
    text(left,l.y+81*u,.36f,white,fit(story,560*u,.36f));
    if(matchShowsTeamScore(pvpm.mode))right(l.x+l.w-20*u,l.y+43*u,.85f,white,std::to_string(summary.teamScore[0])+" : "+std::to_string(summary.teamScore[1]));
    const auto columns=matchColumns(pvpm.mode);
    if(!deathRaceOn())for(const auto& row:summary.rows)if(row.mvp) {
        std::string line="MVP  "+row.name;
        for(size_t i=0;i<columns.size()&&i<3;i++)line+=std::string("  /  ")+columns[i].label+" "+matchStat(row,columns[i].stat);
        text(left,l.y+108*u,.42f,gold,fit(line,820*u,.42f));
    }
    {   // XP earned this match, broken down, with the level bar
        static const char* names[prog::XPE_COUNT]={"KILLS","HEADSHOTS","OBJECTIVES","WAVES","KILLS","MATCH","WIN"};
        int sum[prog::XPE_COUNT]={},total=prt.xpBonus;
        for(int e=0;e<prog::XPE_COUNT;e++){sum[e==prog::XPE_PVP_KILL?prog::XPE_KILL:e]+=prt.xpEvent[e];total+=prt.xpEvent[e];}
        std::string parts;
        auto part=[&](const char* name,int xp){if(xp>0)parts+=(parts.empty()?"":"  /  ")+std::string(name)+" "+std::to_string(xp);};
        for(int e=0;e<prog::XPE_COUNT;e++)part(names[e],sum[e]);
        part("CHALLENGES",prt.xpBonus);
        const float edge=l.x+l.w-20*u;
        right(edge,l.y+15*u,.38f,gold,"+"+std::to_string(total)+" XP  /  LEVEL "+std::to_string(prog::g_prof.level()));
        right(edge,l.y+81*u,.28f,dim,fit(parts,520*u,.28f));
        hud.rect(edge-260*u,l.y+101*u,260*u,5*u,{1,1,1,.12f});
        hud.rect(edge-260*u,l.y+101*u,260*u*prog::levelProgress(prog::g_prof.xp),5*u,gold);
    }
    // the mode's own columns, spread between the names and the next-round column
    const float first=905.f-std::min(74.f*(columns.size()-1),555.f),step=columns.size()>1?(905.f-first)/(columns.size()-1):0;
    auto columnX=[&](size_t j){return l.x+(first+step*j)*u;};
    text(left,l.tableY-20*u,.31f,dim,"PLAYER");
    for(size_t j=0;j<columns.size();j++)right(columnX(j),l.tableY-20*u,.31f*std::min(1.f,(step?step-6:80)*u/std::max(1.f,fontSmall.measure(columns[j].label,.31f*u))),dim,columns[j].label);
    right(l.x+1098*u,l.tableY-20*u,.31f,dim,"NEXT ROUND");
    const int pages=std::max(1,((int)summary.rows.size()+l.rows-1)/l.rows),page=clampInt(pvpPost.page,0,pages-1);
    for(int i=0;i<l.rows&&page*l.rows+i<(int)summary.rows.size();i++) {
        const auto& row=summary.rows[page*l.rows+i];const float y=l.tableY+i*l.row;
        Vec4 color=row.team<0?white:pvpTeamColor(row.team);
        hud.rect(left,y-1*u,l.w-40*u,l.row-1*u,row.mvp?Vec4(.95f,.7f,.25f,.12f):row.id==pvpLocalId()?Vec4(.65f,.85f,1,.09f):Vec4(1,1,1,.025f));
        text(left+8*u,y+1*u,.40f,color,fit(row.name+(infectionOn()?(row.infection.wasFirst?" [ZERO]":row.infection.wasLast?" [LAST]":""):"")+(row.id==pvpLocalId()?" (YOU)":"")+(row.mvp?" *":""),(first-90)*u,.40f));
        for(size_t j=0;j<columns.size();j++)right(columnX(j),y+1*u,.40f,j?white:gold,matchStat(row,columns[j].stat));
        const NetLobbyPlayer* next=nullptr;for(const auto& p:pvpPost.lobby.p)if(p.id==row.id)next=&p;
        const bool bot=row.id>=matchset::BOT_ID_BASE&&row.id<matchset::BOT_ID_BASE+matchset::PLAYERS_MAX;
        std::string status=net.active()&&!bot?"LEFT":"BOT";Vec4 sc=dim;
        if(next){status=(pvpm.teamMode()?std::string(pvpTeamName(next->team,pvpm.mode))+" / ":"")+(next->ready?"READY":"CHOOSING");sc=next->ready?green:dim;}
        right(l.x+1098*u,y+2*u,.30f,sc,status);
    }
    if(infectionOn()) {
        const auto& round = pvpm.infection;
        const auto seconds = [](float v) { return std::to_string((int)std::lround(v)) + "s"; };
        const std::string first = round.firstConversion < 0 ? "NONE" : seconds(round.firstConversion);
        const std::string chase = round.lastSurvivorAt < 0 ? "NONE" : seconds(round.elapsed-round.lastSurvivorAt);
        text(left,l.y+121*u,.28f,gold,"FIRST CONVERSION "+first+"  /  ROUND ENDED "+seconds(round.elapsed)+"  /  LAST SURVIVOR CHASE "+chase+"  /  INFECTED RESPAWNS "+std::to_string(round.ticketsUsed));
        const char* result = round.outcome == INFECTION_OUTCOME_EXHAUSTED ? "HORDE DEFEATED" :
            round.outcome == INFECTION_OUTCOME_DISCONNECTED ? "HORDE DISCONNECTED" :
            round.outcome == INFECTION_OUTCOME_CONVERTED ? "ALL SURVIVORS CONVERTED" : "HELD UNTIL TIME EXPIRED";
        right(l.x+l.w-20*u,l.y+43*u,.45f,gold,result);
    }
    if(deathRaceOn()&&race.phase==DR_FINISHED){   // counted by the race host
        const float top=l.tableY+4*l.row+12*u;const float at[]={305,420,520,605,720};
        const char* heads[]={"TOP SPEED","BEST LAP","CAR DAMAGE","HITS","OVERTAKES"};
        text(left+8*u,top,.32f,gold,"RACE STATS");
        for(int j=0;j<5;++j)right(l.x+at[j]*u,top,.31f,dim,heads[j]);
        auto ahead=[&](int a,int b){                      // the winner, then whoever finished first, then who was further round
            if((race.winner==a)!=(race.winner==b))return race.winner==a;
            const auto& x=race.cars[a];const auto& y=race.cars[b];
            if((x.finishAt>=0)!=(y.finishAt>=0))return x.finishAt>=0;
            return x.finishAt>=0?x.finishAt<y.finishAt:deathRaceProgress(x)>deathRaceProgress(y);
        };
        for(int t=0;t<race.carCount;++t){
            int place=0;for(int o=0;o<race.carCount;++o)place+=o!=t&&ahead(o,t);
            const auto& st=race.cars[t].stats;const float y=top+(t+1)*17*u;char lap[24]="--";
            if(st.bestLap>0)std::snprintf(lap,sizeof lap,"%d:%04.1f",int(st.bestLap)/60,std::fmod(st.bestLap,60.f));
            const std::string values[]={std::to_string(int(std::lround(st.topSpeed*3.6f)))+" KM/H",lap,
                std::to_string(int(std::lround(st.damage))),std::to_string(st.hits),std::to_string(st.overtakes)};
            text(left+8*u,y,.38f,deathRaceCarColor(t),std::string(deathRaceCarName(t))+" CAR"+(race.winner>=0?"  "+placeText(place+1):""));
            for(int j=0;j<5;++j)right(l.x+at[j]*u,y,.38f,white,values[j]);
        }
    }
    if(pages>1)right(l.x+l.w-20*u,l.y+121*u,.28f,dim,"LEFT / RIGHT   PAGE "+std::to_string(page+1)+" / "+std::to_string(pages));
    }
    if(!huntStage){
    text(left,l.voteY,.35f,white,"VOTE FOR THE NEXT MAP");
    int winner=pvpPost.lobby.winner();
    for(int i=0;i<(int)pvpPost.lobby.maps.size();i++) {
        int map=pvpPost.lobby.maps[i],votes=0;for(const auto& p:pvpPost.lobby.p)if(p.vote==i)++votes;
        const bool selected=me&&me->vote==i;float x=l.x+(20+i*370)*u,y=l.voteY+24*u;
        hud.rect(x,y,360*u,69*u,selected?Vec4(.12f,.23f,.27f,1):Vec4(.055f,.085f,.11f,1));
        hud.rect(x,y,3*u,69*u,selected?green:i==winner?gold:dim);
        extern void drawMapArt(HUD&,int,float,float,float,float,float);
        drawMapArt(hud,map,x+7*u,y+4*u,106*u,61*u,1);
        text(x+123*u,y+9*u,.43f,white,fit("["+std::to_string(i+1)+"] "+mapDisplayName(map),228*u,.43f));
        text(x+123*u,y+38*u,.30f,selected?green:dim,"VOTES: "+std::to_string(votes)+(selected?" / YOUR PICK":"")+(map==mapIndex?" / REMATCH":"")+(i==winner?" / LEADING":""));
    }
    if(pvpPost.lobby.maps.empty())text(left,l.voteY+45*u,.40f,dim,"WAITING FOR HOST CHOICES...");
    if(!pvpEvolutionOn())text(left,l.teamY,.32f,dim,infectionOn()?"PATIENT ZERO IS DRAWN AT OUTBREAK":huntSummary?"HUNTER ROLE ROTATES BETWEEN ROUNDS":rocketRiotOn()?"NEW RIOT / KILLS RESET / EVENTS RESHUFFLED / COVER RESTORED":juggernautOn()?"NEW RELAY / SCORES AND OWNERSHIP RESET / ANY WEAPON AND ALL GADGETS":pvpm.teamMode()?"YOUR TEAM NEXT ROUND":"FREE-FOR-ALL / EVERY PLAYER FOR THEMSELVES");
    if(pvpm.teamMode()&&!huntSummary&&!infectionOn())for(int team=0;team<2;team++) {
        float x=l.x+(20+team*180)*u,y=l.teamY+20*u;const bool selected=me&&me->team==team;
        hud.rect(x,y,170*u,32*u,selected?Vec4(.13f,.21f,.29f,1):Vec4(.05f,.08f,.105f,1));
        if(selected)hud.rect(x,y+30*u,170*u,2*u,pvpTeamColor(team));
        text(x+12*u,y+6*u,.39f,pvpTeamColor(team),std::string(team?"[R] ":"[B] ")+pvpTeamName(team,pvpm.mode)+(selected?"  SELECTED":""));
    }
    }
    if((!net.active()||net.isHost())&&!huntStage) {
        hud.rect(l.x+400*u,l.teamY+20*u,290*u,32*u,{.07f,.13f,.15f,1});
        text(l.x+412*u,l.teamY+26*u,.37f,white,"[M] CHANGE MODE OR MAP");
    }
    if(postLoadoutsAvailable()) {
        hud.rect(l.x+700*u,l.teamY+20*u,230*u,32*u,{.07f,.13f,.15f,1});
        text(l.x+712*u,l.teamY+26*u,.37f,white,(padInUse()?std::string("[Y]"):"["+keyName(g_set.key[ACT_CHANGE_CLASS])+"]")+" LOADOUTS");
    }
    const int total=(int)pvpPost.lobby.p.size(),ready=pvpPost.lobby.readyCount();
    right(l.x+l.w-20*u,huntStage?l.readyY-18*u:l.teamY+24*u,.38f,dim,std::to_string(ready)+" / "+std::to_string(total)+" READY");
    const bool disconnected=net.status()==NET_LOST||net.status()==NET_FAILED;
    std::string button=me&&me->ready?"[ENTER] READY / CLICK TO CANCEL":infectionOn()?"[ENTER] PLAY AGAIN / READY":"[ENTER] READY FOR REMATCH";
    if(pvpPost.lobby.countdown>=0)button="NEXT ROUND IN "+std::to_string((int)std::ceil(pvpPost.lobby.countdown))+" / [ENTER] CANCEL READY";
    if(disconnected){const int left=sessionEndLeft();button=left<0?"HOST NOT ANSWERING / [ENTER] RETURN TO MENU":(net.kickedText.empty()?net.statusText():net.kickedText)+" / [ENTER] RETURN TO MENU ("+std::to_string(left)+")";}
    hud.rect(left,l.readyY,l.w-40*u,43*u,disconnected?Vec4(.25f,.07f,.06f,1):Vec4(.08f,.26f,.23f,1));
    text(l.x+(l.w-fontSmall.measure(button,.47f*u))*.5f,l.readyY+9*u,.47f,disconnected?white:green,button);
    text(left,l.y+624*u,.30f,dim,huntStage?"ROUND SUMMARY AND MAP VOTE FOLLOW / REMATCH CONTROLS ARE AVAILABLE NOW":"EVERYONE READY STARTS A 5-SECOND COUNTDOWN. CHANGING A CHOICE CANCELS YOUR READY STATUS.");
    right(l.x+l.w-20*u,l.y+624*u,.30f,dim,"[ESC] LEAVE SESSION");
    for(const auto& t:texts)hud.text(fontSmall,t.x,t.y,t.s,t.color,t.value);
    evoRivalryDrawAwards();
}
