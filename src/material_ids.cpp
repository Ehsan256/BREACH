#include "material_ids.h"

const MaterialDesc& materialDesc(int id) {
    static const MaterialDesc table[MAT_COUNT]={
        {"ground",MAT_GROUND,2,.94f,0,false},
        {"asphalt",MAT_ASPHALT,2,.90f,0,false},
        {"concrete",MAT_CONCRETE,2,.92f,0,false},
        {"metal",MAT_METAL,2,.44f,.9f,false},
        {"wood",MAT_WOOD,2,.88f,0,false},
        {"sand",MAT_SAND,2,.96f,0,false}, // legacy name: woven canvas, not terrain sand
        {"white",MAT_WHITE,1,.72f,0,false},
        {"desert_sand",MAT_GROUND,1.8f,.95f,0,true},
        {"plaster",MAT_CONCRETE,2,.9f,0,true},
        {"stucco",MAT_CONCRETE,3,.9f,0,true},
        {"sandstone",MAT_CONCRETE,2,.88f,0,true},
        {"rock",MAT_CONCRETE,1.8f,.9f,0,true},
        {"gravel",MAT_GROUND,2.1f,.95f,0,true},
        {"dry_soil",MAT_GROUND,1.3f,.95f,0,true},
        {"mud",MAT_GROUND,1.3f,.8f,0,true},
        {"grass_dirt",MAT_GROUND,2.51f,.94f,0,true},
        {"palm_bark",MAT_WOOD,1.3f,.94f,0,false},
        {"bark",MAT_WOOD,1,.94f,0,false},
        {"willow_bark",MAT_WOOD,1,.94f,0,false},
        {"brick",MAT_CONCRETE,3,.9f,0,true},
        {"rusted_metal",MAT_METAL,2.2f,.8f,.5f,true},
        {"corrugated_metal",MAT_METAL,1.12f,.5f,.85f,true},
        {"painted_metal",MAT_METAL,2.5f,.65f,.2f,false},
        {"roof_tiles",MAT_CONCRETE,2.5f,.85f,0,true},
        {"rubber",MAT_GROUND,2,.95f,0,false},
        {"moss_rock",MAT_CONCRETE,3,.95f,0,true},
        {"stone_blocks",MAT_CONCRETE,2,.9f,0,true},
        {"canvas",MAT_SAND,2,.96f,0,false},
        {"wood_planks",MAT_WOOD,2,.88f,0,false}
    };
    return table[id>=0&&id<MAT_COUNT?id:MAT_WHITE];
}
