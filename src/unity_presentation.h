#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define BP_API __declspec(dllexport)
typedef struct BreachVertex { float p[3],n[3],uv[2],color[3]; } BreachVertex;
typedef struct BreachDraw { int32_t key,mesh,material,flags;float model[16],color[4]; } BreachDraw;
typedef struct BreachFx { float position[3],velocity[3],color[4],size,rotation,streak;int32_t kind; } BreachFx;
typedef struct BreachFrame {
 uint32_t abi,tick;int32_t map,mode,state,score,kills,wave,enemies,players,netRole,netStatus,localId,team;
 float health,armor,time,hitmarker,damageFlash,flashBlind,matchTime;int32_t grenades,headshots;
} BreachFrame;
BP_API int breach_asset_root(const char* root);
BP_API int breach_game_configure(int mode,int difficulty,int skin);
BP_API int breach_game_restart(void);
BP_API int breach_game_frame(BreachFrame* frame,uint32_t size);
BP_API int breach_scene_draws(BreachDraw* draws,int capacity,int viewSpace);
BP_API int breach_mesh_data(int mesh,BreachVertex* vertices,int vertexCapacity,uint32_t* indices,int indexCapacity,int* vertexCount,int* indexCount);
BP_API int breach_effects(BreachFx* effects,int capacity,int viewSpace);
BP_API int breach_room(int role,int port,const char* ip,const char* name);
BP_API int breach_text(int kind,char* text,int capacity);
BP_API int breach_audio_start(void);
BP_API int breach_audio_read(float* samples,int sampleCount);
BP_API int breach_audio_rate(void);
BP_API int breach_settings(float sensitivity,float fov,float master,float sfx,float music,float voice);
#ifdef __cplusplus
}
#include <string>
std::string unityAssetPath(const char* relative);
#endif
