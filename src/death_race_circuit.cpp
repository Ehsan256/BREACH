#include "death_race_circuit.h"

namespace circuit {
namespace {
const Def& christmas(){
    static const Def d{
        "CHRISTMAS CIRCUIT",
        // A return circuit through the Frostlight valley, outside the original
        // shelters. All coordinates already use the stretched map.
        {{0,0,-510},{70,0,-490},{113,0,-420},{113,0,-265},{110,0,-90},
         {111,0,115},{113,0,300},{105,0,455},{61,0,507},{0,0,516},{-63,0,496},
         {-113,0,427},{-113,0,265},{-110,0,65},{-112,0,-140},{-114,0,-340},{-88,0,-464},{-40,0,-505}},
        {.19f,.24f},{.57f,.68f},
        {{.18f,.71f}},
        {{.328f,.817f}},2,
        {{{"FROZEN LAKE",.067f,.168f,-1,14.5f,4.8f},
          {"TIMBER RUN",.276f,.393f,-1,15,4.2f},
          {"RIDGE PASS",.411f,.544f,1,17,3.8f},
          {"ROOFTOPS",.562f,.697f,-1,15,4.4f},
          {"UNDERWORKS",.752f,.902f,-1,15,4.4f}}},
        {{.09f,.15f,.28f,.40f,.47f,.55f,.65f,.79f,.88f}},
        {{{.245f,.27f},{.61f,.635f}}},{{{.36f,.38f},{.83f,.85f}}},
        {{{.142f,2.4f},{.242f,-2.4f},{.646f,2.4f},{.775f,2.4f}}},
        false,"ICE / REDUCED TRACTION","DEEP SNOW / KEEP TO THE ROAD"};
    return d;
}
const Def& canyon(){
    // SUNSCORCH CANYON: an S-bending mesa loop. Feature positions follow the
    // same lap fractions as the winter circuit so ramps, branches, crossings
    // and pickups never collide with each other.
    static const Def d{
        "SUNSCORCH CANYON",
        {{0,0,-440},{62,0,-432},{108,0,-392},{122,0,-305},{104,0,-222},{84,0,-140},{98,0,-58},
         {122,0,25},{124,0,135},{98,0,212},{92,0,295},{116,0,372},{92,0,438},{34,0,468},
         {-42,0,452},{-78,0,384},{-116,0,318},{-122,0,215},{-98,0,132},{-92,0,42},{-116,0,-48},
         {-122,0,-165},{-98,0,-250},{-102,0,-345},{-68,0,-418}},
        {.19f,.24f},{.57f,.68f},
        {{.18f,.71f}},
        {{.328f,.817f}},1,
        {{{"SALT FLAT",.067f,.168f,-1,13.5f,4.8f},
          {"OLD TRESTLE",.276f,.393f,-1,15,4.2f},
          {"MESA LEDGE",.411f,.544f,1,17,3.8f},
          {"GORGE JUMP",.562f,.697f,-1,15,4.4f},
          {"MINE SHAFT",.752f,.902f,-1,15,4.4f}}},
        {{.09f,.15f,.28f,.40f,.47f,.55f,.65f,.79f,.88f}},
        {{{.245f,.27f},{.61f,.635f}}},{{{.36f,.38f},{.83f,.85f}}},
        {{{.142f,2.4f},{.242f,-2.4f},{.646f,2.4f},{.775f,2.4f}}},
        true,"LOOSE SALT / REDUCED TRACTION","SOFT SAND / KEEP TO THE ROAD"};
    return d;
}
int current=CHRISTMAS;
}
const Def& def(int id){return id==CANYON?canyon():christmas();}
const Def& def(){return def(current);}
int active(){return current;}
void activate(int id){current=id==CANYON?CANYON:CHRISTMAS;}
}
