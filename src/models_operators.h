#pragma once
// Headgear and clothing detail for anatomical, texture-mapped multiplayer meshes.
// Coordinates are bone-local; the shared skeleton supplies animation.
inline void buildOperatorHead(MeshBuilder* b, int id) {
    using namespace mp;
    const Vec3 white(1, 1, 1), hair(.035f, .024f, .017f), dark(.035f, .031f, .028f);
    auto& skin = b[SL_SKIN]; auto& cloth = b[SL_HELM]; auto& gear = b[SL_GEAR];
    // Facial anatomy comes from the imported operator head mesh. Only clothing
    // and equipment are authored here; all facial features share a continuous surface.
    // Folded scarf, hanging headset lead, fabric seam detail.
    for (int i=0;i<4;i++) {
        float y = -.004f + i*.016f;
        tube(cloth,{Vec3(-.118f,y,.035f),Vec3(-.115f,y-.018f,-.065f),Vec3(0,y-.044f,-.104f),Vec3(.115f,y-.018f,-.065f),Vec3(.118f,y,.035f)},
             {.023f,.028f,.028f,.028f,.023f},white*(.76f+i*.055f),14);
    }
    if (id == 0) {
        // Over-ear comms and a curved padded headband, actual geometry.
        std::vector<Vec3> band; std::vector<float> padding;
        for(int i=0;i<=24;i++) {
            float angle=PI*i/24.f;
            band.push_back(Vec3(-std::cos(angle)*.157f,.207f+std::sin(angle)*.202f,.015f));
            padding.push_back(.012f);
        }
        tube(gear,band,padding,white,16);
        for(int s:{-1,1}) pillow(gear,T(s*.164f,.205f,.015f),Vec3(.052f,.112f,.084f),white,.016f,3);
        tube(gear,{Vec3(-.173f,.185f,-.010f),Vec3(-.145f,.115f,-.132f),Vec3(-.064f,.100f,-.181f)}, {.004f,.004f,.004f},white,10);
    } else if (id == 1) {
        // Price: fitted boonie crown and stitched brim; beard follows the anatomical jaw.
        extrudeAxis(cloth,Vec3(),Vec3(0,1,0),Vec3(1,0,0),Vec3(0,0,1),{
            Sec(.298f,.156f,.185f,0,-.010f),Sec(.337f,.160f,.185f,0,-.010f),
            Sec(.402f,.146f,.172f,0,-.004f),Sec(.432f,.107f,.130f,0,-.004f)},32,white,.3f,true,true);
        extrudeAxis(cloth,Vec3(),Vec3(0,1,0),Vec3(1,0,0),Vec3(0,0,1),{
            Sec(.289f,.219f,.232f,0,-.007f),Sec(.305f,.224f,.237f,0,-.007f),Sec(.314f,.143f,.151f,0,.012f)},40,white*.85f,.3f,true,true);
        for(int i=0;i<8;i++) { float a=i*PI/4;
            pillow(gear,T(std::cos(a)*.144f,.333f,std::sin(a)*.153f+.012f)*RY(-a),Vec3(.016f,.029f,.010f),white,.003f,3);
        }
    } else if(id == 2) {
        // Fine overlapping strands form a short central mohawk, with a buzzed scalp
        // carried by the authored surface texture instead of an oversized hair blob.
        for(int i=0;i<40;i++) {
            float z=-.085f+i*.0045f;
            for(int side : {-1,1}) {
                float x=side*(.008f+.012f*std::sin(i*1.7f));
                float top=.404f+.036f*std::sin((i+1)*PI/41.f);
                tube(b[SL_ACCENT],{Vec3(x,.375f,z),Vec3(x*.7f,top-.008f,z+.004f),Vec3(x*.35f,top,z+.009f)},
                     {.0025f,.0018f,.0004f},hair*(.75f+.25f*std::sin(i*2.1f)),8);
            }
        }
    } else {
        // Farah: close-fitting patterned head wrap, visible hairline and a tied tail.
        MeshBuilder wrap;
        if(loadOperatorUniformLimb(wrap,6)) {
            uint32_t base=(uint32_t)cloth.vertices.size();
            cloth.vertices.insert(cloth.vertices.end(),wrap.vertices.begin(),wrap.vertices.end());
            for(uint32_t i:wrap.indices) cloth.indices.push_back(base+i);
        } else ellipsoid(cloth,T(0,.315f,.010f),Vec3(.135f,.092f,.150f),white,32,20);
        ellipsoid(cloth,T(0,.160f,.152f),Vec3(.058f,.050f,.033f),white,20,14);
        capsule(cloth,Vec3(-.015f,.143f,.163f),Vec3(-.042f,-.132f,.138f),.027f,.018f,white,16);
        capsule(cloth,Vec3(.020f,.143f,.163f),Vec3(.050f,-.086f,.155f),.024f,.015f,white*.8f,16);
    }
}

// Separate operator clothing / equipment, fitted to the existing articulated bones.
// 0 pelvis, 1 torso, 2 upper arm, 3 forearm, 4 thigh, 5 shin, 6 boot.
inline void buildOperatorBody(MeshBuilder* b, int part) {
    using namespace mp;
    const Vec3 W(1,1,1), X(1,0,0), Y(0,1,0), Z(0,0,1);
    auto& cloth=b[part==0 || part==4 || part==5 ? SL_UNI2 : SL_UNI];
    auto& web=b[SL_GEAR]; auto& vest=b[SL_VEST];
    auto loft=[&](const std::vector<Sec>& rings){
        if(part>=2 && part<=5 && loadOperatorUniformLimb(cloth,part)) return;
        extrudeAxis(cloth,Vec3(),Y,X,Z,rings,32,W,.3f,true,true);
    };
    if(part==1) {
        loft({Sec(-.03f,.160f,.105f),Sec(.04f,.166f,.110f),Sec(.16f,.184f,.118f),
            Sec(.29f,.218f,.123f),Sec(.37f,.227f,.121f),Sec(.405f,.218f,.112f),
            Sec(.438f,.155f,.088f),Sec(.462f,.079f,.065f)});
        capsule(b[SL_SKIN],Vec3(0,.435f,0),Vec3(0,.530f,-.006f),.052f,.048f,W,24);
        pillow(vest,T(0,.240f,-.137f),Vec3(.322f,.310f,.053f),W,.022f,3.5f);
        pillow(vest,T(0,.240f,.142f),Vec3(.304f,.320f,.050f),W,.023f,3.5f);
        for(int side:{-1,1}) {
            tube(vest,{Vec3(side*.127f,.322f,-.139f),Vec3(side*.153f,.410f,-.080f),Vec3(side*.161f,.431f,.003f),Vec3(side*.139f,.350f,.140f)},
                 {.020f,.019f,.019f,.020f},W,16);
            pillow(web,T(side*.130f,.347f,-.158f),Vec3(.035f,.035f,.010f),W,.004f,4);
            // Side cummerbund and adjustment webbing.
            pillow(vest,T(side*.190f,.178f,.005f),Vec3(.035f,.125f,.233f),W,.012f,4);
        }
        // Woven MOLLE rows and visible sewn edges, instead of a smooth balloon vest.
        for(int row=0;row<5;row++) for(int col=-2;col<=2;col++) {
            float x=col*.055f,y=.135f+row*.037f;
            pillow(vest,T(x,y,-.169f),Vec3(.048f,.014f,.005f),W*.75f,.002f,4);
            for(int side:{-1,1}) capsule(web,Vec3(x+side*.024f,y-.006f,-.172f),Vec3(x+side*.024f,y+.006f,-.172f),.0012f,.0012f,W*.65f,6);
        }
        for(int i=-1;i<=1;i++) {
            float x=i*.077f;
            pillow(web,T(x,.105f,-.189f),Vec3(.067f,.139f,.040f),W,.009f,3.8f);
            pillow(vest,T(x,.173f,-.196f),Vec3(.055f,.021f,.034f),W,.005f,4);
            capsule(vest,Vec3(x-.022f,.063f,-.211f),Vec3(x+.022f,.063f,-.211f),.002f,.002f,W*.65f,8);
        }
        // Radio, antenna, routed cable, medical pouch and upper chest admin panel.
        pillow(web,T(-.168f,.275f,-.152f),Vec3(.043f,.088f,.039f),W,.007f,4);
        capsule(web,Vec3(-.168f,.310f,-.150f),Vec3(-.165f,.462f,-.130f),.003f,.0016f,W,10);
        tube(web,{Vec3(-.163f,.309f,-.165f),Vec3(-.145f,.373f,-.130f),Vec3(-.100f,.430f,-.032f)}, {.003f,.003f,.003f},W,10);
        pillow(vest,T(.145f,.291f,-.159f),Vec3(.073f,.071f,.027f),W,.008f,4);
        pillow(web,T(0,.340f,-.170f),Vec3(.091f,.038f,.008f),W,.004f,4);
        // Collar seam and shirt zipper.
        tube(cloth,{Vec3(-.086f,.434f,-.054f),Vec3(-.063f,.463f,-.070f),Vec3(0,.452f,-.080f),Vec3(.063f,.463f,-.070f),Vec3(.086f,.434f,-.054f)},
             {.007f,.007f,.006f,.007f,.007f},W*.75f,12);
    } else if(part==0) {
        loft({Sec(-.142f,.126f,.097f),Sec(-.080f,.167f,.111f),Sec(-.015f,.177f,.118f),Sec(.045f,.173f,.112f)});
        extrudeAxis(web,Vec3(),Y,X,Z,{Sec(.004f,.181f,.121f),Sec(.044f,.181f,.121f)},32,W,.3f,true,true);
        pillow(b[SL_METAL],T(0,.025f,-.125f),Vec3(.040f,.027f,.010f),W,.004f,4);
        for(int side:{-1,1}) {
            pillow(web,T(side*.178f,-.065f,.008f),Vec3(.042f,.135f,.083f),W,.008f,4);
            pillow(vest,T(side*.177f,-.002f,.007f),Vec3(.046f,.022f,.086f),W,.004f,4);
        }
    } else if(part==2 || part==3) {
        float len=part==2?.29f:.265f;
        float top=part==2?.071f:.053f, bot=part==2?.054f:.039f;
        loft({Sec(.010f,top*.77f,top*.78f),Sec(-.030f,top,top*.92f),Sec(-len*.32f,top*.97f,top*.91f),
            Sec(-len*.65f,(top+bot)*.50f,(top+bot)*.47f),Sec(-len*.86f,bot*1.05f,bot),Sec(-len,bot,bot*.92f)});
        // Small cloth folds terminate at the elbow / cuff, keeping the bone silhouette intact.
        for(int i=0;i<3;i++) {
            float y=-len*.70f-i*.022f;
            tube(cloth,{Vec3(-bot*.82f,y,-bot*.35f),Vec3(0,y-.006f,-bot*1.02f),Vec3(bot*.82f,y,-bot*.35f)},
                 {.002f,.004f,.002f},W*.85f,10);
        }
        if(part==2) {
            pillow(vest,T(.056f,-.110f,.004f),Vec3(.015f,.076f,.069f),W,.008f,4);
            pillow(web,T(.065f,-.110f,.004f),Vec3(.005f,.039f,.050f),W*.70f,.002f,4);
        } else {
            pillow(web,T(0,-.030f,.042f),Vec3(.058f,.052f,.018f),W,.008f,4);
            tube(cloth,{Vec3(-.033f,-.239f,-.017f),Vec3(0,-.242f,-.039f),Vec3(.033f,-.239f,-.017f)}, {.005f,.005f,.005f},W*.7f,12);
        }
    } else if(part==4 || part==5) {
        float len=part==4?.43f:.415f, top=part==4?.090f:.067f, bot=part==4?.068f:.047f;
        loft({Sec(.008f,top*.85f,top*.85f),Sec(-.035f,top,top*.97f),Sec(-len*.40f,top*.94f,top*.87f),
            Sec(-len*.72f,(top+bot)*.5f,(top+bot)*.48f),Sec(-len*.94f,bot*1.08f,bot),Sec(-len,bot,bot*.95f)});
        tube(cloth,{Vec3(top*.94f,-.035f,0),Vec3(top*.88f,-len*.4f,0),Vec3(bot,-len*.9f,0)}, {.002f,.002f,.002f},W*.68f,10);
        if(part==4) {
            pillow(cloth,T(.060f,-.194f,.010f),Vec3(.049f,.129f,.096f),W*.9f,.009f,4);
            pillow(cloth,T(.065f,-.139f,.010f),Vec3(.051f,.025f,.098f),W*.8f,.004f,4);
        } else {
            pillow(web,T(0,-.010f,-.060f),Vec3(.096f,.091f,.025f),W,.015f,3);
            pillow(vest,T(0,-.009f,-.077f),Vec3(.060f,.062f,.009f),W,.009f,3);
        }
    } else if(part==6) {
        auto& boot=b[SL_BOOT];
        extrudeAxis(boot,Vec3(),Y,X,Z,{Sec(-.030f,.056f,.067f),Sec(.025f,.054f,.059f),Sec(.115f,.050f,.051f),Sec(.157f,.049f,.049f)},28,W,.3f,true,true);
        extrude(boot,Mat4(),{Sec(.066f,.039f,.039f,0,-.035f),Sec(0,.054f,.041f,0,-.039f),Sec(-.100f,.055f,.035f,0,-.047f),Sec(-.182f,.043f,.027f,0,-.052f),Sec(-.201f,.015f,.013f,0,-.052f)},28,W,.3f,true,true);
        pillow(web,T(0,-.078f,-.050f),Vec3(.110f,.022f,.307f),W,.008f,4);
        for(int i=0;i<6;i++) {
            float y=.025f+i*.017f;
            tube(web,{Vec3(-.035f,y,-.048f),Vec3(.035f,y+.012f,-.050f)}, {.002f,.002f},W*.6f,8);
        }
        for(int i=0;i<7;i++) pillow(web,T(0,-.090f,-.175f+i*.038f),Vec3(.099f,.005f,.017f),W*.75f,.002f,4);
    }
}
