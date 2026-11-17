#include "game.h"
#include "evolution_decoy.h"
#include "models.h"
#include "hud_layout.h"
#include <cmath>

void Game::evoDecoyDrawWorld() {
    if(!(pvpEvolutionOn()||juggernautOn())||pvpm.over)return;
    float planes[6][4];
    for(int axis=0;axis<3;axis++)for(int side=0;side<2;side++) {
        float* p=planes[axis*2+side];for(int col=0;col<4;col++)p[col]=sceneFrame.vp.m[col*4+3]+(side?-1.f:1.f)*sceneFrame.vp.m[col*4+axis];
        const float norm=std::sqrt(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]);if(norm>1.e-8f)for(int i=0;i<4;i++)p[i]/=norm;
    }
    auto visible=[&](Vec3 at,float radius){for(const auto& p:planes)if(p[0]*at.x+p[1]*at.y+p[2]*at.z+p[3]<-radius)return false;return true;};
    sceneShader.use();sceneShader.set1i("uUseRough",0);
    for(auto& pair:evoDecoy.owners) {
        auto& d=pair.second;if(!d.serial||pvpm.t<d.started||length2(d.visualPos-cameraPos())>145.f*145.f)continue;
        const float finish=d.active?d.until:d.ended;
        const float age=pvpm.t-d.started,fade=clampf((pvpm.t-finish)/EVO_DECOY_DISSOLVE,0,1);
        if(fade>=1)continue;
        if(!d.actor)d.actor=std::make_shared<Enemy>();
        Enemy& actor=*d.actor;actor.pos=d.visualPos;actor.yaw=d.yaw;actor.alive=true;
        actor.juggernautArmor=juggernautOn()&&d.owner==pvpm.juggernautId;
        actor.juggernautIntegrity=1;
        actor.operatorId=d.skin;actor.operatorWeapon=d.weapon;actor.passive=true;actor.faceId=0;
        actor.seed=.37f+(d.owner%10);actor.presentation.flags=0;actor.muzzleFlash=0;actor.operatorPitch=0;
        enemyAnimUpdate(actor,clampf(frameTime,0,.1f),gameTime);
        const bool actorVisible=visible(d.visualPos+Vec3(0,1,0),3.f);
        if(!actorVisible&&!visible(d.origin,.35f))continue;
        const float rise=smoothstepf(0,.33f,age),scale=std::max(.025f,rise*(1-fade));
        const Mat4 effect=Mat4::translation(actor.pos)*Mat4::scaling({1.f-fade*.45f,scale,1.f-fade*.45f})*Mat4::translation(-actor.pos);
        EnemyLook look=enemyLookFor(0,actor.seed);applySkinLook(look,d.skin);
        if(actor.juggernautArmor)look=enemyLookForEnemy(actor);
        // Opaque, textured operator geometry supplies the actual deception.
        // Only the launch and break expose the cyan projector material.
        const float hologram=std::max(1-rise,fade);
        sceneShader.set1f("uHeat",.72f*(1-fade));
        int lastSlot=-1,lastSurface=-1;GLuint lastTexture=0;bool lastWhite=false;
        if(actorVisible)drawEnemyParts(actor,[&](const Mat4& matrix,int id) {
            if(id==ENEMY_FLASH_ID)return;
            const Mat4 model=effect*matrix;
            if(drawHeldWeaponPart(model,id,actor.presentation,0)){lastSlot=-1;return;}
            const int slot=enemyMeshSlot(id);if(slot<0||slot>=SL_COUNT)return;
            const GLuint head=operatorHeadTextureForMesh(id);
            const bool cloth=slot==SL_UNI||slot==SL_UNI2||slot==SL_VEST||slot==SL_HELM;
            const GLuint texture=head?head:cloth?texCamo.id:0;
            const bool signature=id>=SIGNATURE_WORLD_ID&&id<SIGNATURE_WORLD_ID+SIGNATURE_COUNT*3;
            sceneShader.setMat4("uModel",model);
            const int surfaceKind=signature?0:head&&slot==SL_HELM?3:slot==SL_SKIN?1:2;const bool white=head||signature;
            if(lastSlot!=slot||lastTexture!=texture||lastSurface!=surfaceKind||lastWhite!=white) {
                lastSlot=slot;lastTexture=texture;lastSurface=surfaceKind;lastWhite=white;
                sceneShader.set1i("uUseTex",texture?1:0);if(texture){glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);}
                sceneShader.set1i("uUseNormal",cloth&&matMaps[MAT_SAND].normal.id?1:0);
                if(cloth){glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,matMaps[MAT_SAND].normal.id);}
                sceneShader.set1i("uOperatorSurface",surfaceKind);const auto surface=enemySurfaceForSlot(slot);
                sceneShader.set1f("uRoughness",surface.roughness);sceneShader.set1f("uSpecular",surface.specular);
                sceneShader.set3f("uBaseColor",lerp(white?Vec3(1):look.col[slot],Vec3(.28f,1.25f,1.65f),hologram*.80f));
                sceneShader.set1f("uEmissive",hologram*.25f);
            }
            enemyDrawMesh(id);
        });
        sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uOperatorSurface",0);sceneShader.set1f("uHeat",0);
        sceneShader.set1f("uEmissive",0);sceneShader.set1f("uRoughness",.4f);sceneShader.set1f("uSpecular",.12f);
        // Physical projector puck stays at its release point. The low signal
        // strips make the gadget legible to its owner without an enemy marker.
        sceneShader.set3f("uBaseColor",.075f,.095f,.11f);
        sceneShader.setMat4("uModel",Mat4::translation(d.origin+Vec3(0,.045f,0))*Mat4::rotationY(d.yaw)*Mat4::scaling({.21f,.065f,.16f}));cubeMesh.draw();
        sceneShader.set1f("uEmissive",.8f);sceneShader.set3f("uBaseColor",.10f,.8f,1.2f);
        sceneShader.setMat4("uModel",Mat4::translation(d.origin+Vec3(0,.082f,0))*Mat4::scaling({.11f,.007f,.035f}));cubeMesh.draw();
        if(age<.48f||fade>0||d.owner==pvpLocalId()) {
            const float strength=fade>0?1-fade:age<.48f?1-age/.48f:.16f;
            for(int i=0;i<12;i++) {
                const float a=i*PI/6.f+age*.8f,r=.46f+(fade>0?fade*.85f:0);
                const Vec3 point=d.visualPos+Vec3(std::sin(a)*r,.035f+fade*(.3f+hashf(i+d.serial)*1.7f),std::cos(a)*r);
                sceneShader.set3f("uBaseColor",.13f*strength,1.3f*strength,1.8f*strength);
                sceneShader.setMat4("uModel",Mat4::translation(point)*Mat4::rotationY(a)*Mat4::scaling({.095f,.015f,.025f}));cubeMesh.draw();
            }
        }
        if(fade>0)for(int i=0;i<22;i++) {
            const float seed=(float)i+.2f*d.serial,a=seed*2.39996f;
            const Vec3 point=d.visualPos+Vec3(std::sin(a)*fade*(.5f+hashf(i+123)),.15f+hashf(i+321)*1.8f+fade*.5f,std::cos(a)*fade*(.5f+hashf(i+654)));
            const float size=(.035f+hashf(i+19)*.05f)*(1-fade);
            sceneShader.set3f("uBaseColor",.3f*(1-fade),1.5f*(1-fade),2.f*(1-fade));
            sceneShader.setMat4("uModel",Mat4::translation(point)*Mat4::rotationY(a+fade*4)*Mat4::rotationZ(a)*Mat4::scaling({size,size*.4f,size}));cubeMesh.draw();
        }
    }
    sceneShader.set1i("uOperatorSurface",0);sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);
    sceneShader.set1f("uEmissive",0);sceneShader.set1f("uHeat",0);sceneShader.set3f("uBaseColor",1,1,1);
    sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);glActiveTexture(GL_TEXTURE0);
}

void Game::evoDecoyDrawHud() {
    if(!(pvpEvolutionOn()||juggernautOn())||pvpm.over||state!=ST_PLAY)return;
    const bool broke=evoDecoy.disruptedUntil>pvpm.t;
    const float left=(broke?evoDecoy.disruptedUntil:evoDecoy.bannerUntil)-pvpm.t;
    if(left<=0)return;
    const float ui=hudUi((float)width,(float)height),cx=width*.5f,y=height*.69f;
    const float alpha=clampf(left/.3f,0,1),arrival=1-std::exp(-(broke?1.4f-left:1.8f-left)*13.f);
    const float half=(150.f+25.f*arrival)*ui;
    const std::string title=broke?"DECOY DISRUPTED":"DECOY DEPLOYED";
    const std::string detail=broke?"PROJECTION ONLY / KEEP HUNTING":"BREAK SIGHT / CHANGE YOUR ANGLE";
    const float titleScale=hudFit(.43f*ui,fontBig.measure(title,.43f*ui),half*2-22*ui);
    const float detailScale=hudFit(.27f*ui,fontSmall.measure(detail,.27f*ui),half*2-22*ui);
    auto textHeight=[](const Font& font,const std::string& text,float scale) {
        float result=0;for(unsigned char c:text)if(c>=32&&c<=126)result=std::max(result,font.glyphs[c-32].h*scale);return result;
    };
    const float titleY=y+3*ui,detailY=titleY+textHeight(fontBig,title,titleScale)+7*ui;
    const float bottom=detailY+textHeight(fontSmall,detail,detailScale)+8*ui;
    hud.rect(cx-half,y-4*ui,half*2,bottom-y+4*ui,{.025f,.07f,.10f,.87f*alpha});
    hud.line(cx-half,y-4*ui,cx+half,y-4*ui,2*ui,{.20f,.85f,1,alpha});
    for(int side:{-1,1})for(int i=0;i<3;i++) {
        const float x=cx+side*(half+(6+i*7)*ui);
        hud.line(x,y+5*ui,x+side*7*ui,y+15*ui,1.5f*ui,{.3f,.9f,1,alpha*(1-i*.2f)});
        hud.line(x+side*7*ui,y+15*ui,x,y+25*ui,1.5f*ui,{.3f,.9f,1,alpha*(1-i*.2f)});
    }
    hud.centered(fontBig,cx,titleY,titleScale,{.65f,.96f,1,alpha},title);
    hud.centered(fontSmall,cx,detailY,detailScale,{.56f,.76f,.83f,alpha},detail);
}
