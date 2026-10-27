#pragma once
// Sculpted multiplayer heads. No face photograph or enemy face sheet is used.
// Coordinates are head-local, facing -Z; the shared skeleton supplies animation.
inline void buildOperatorHead(MeshBuilder* b, int id) {
    using namespace mp;
    const Vec3 white(1, 1, 1), hair(.035f, .024f, .017f), dark(.035f, .031f, .028f);
    auto& skin = b[SL_SKIN]; auto& cloth = b[SL_HELM]; auto& gear = b[SL_GEAR];
    // One continuous cranial / cheek / jaw silhouette, narrower on Farah.
    float w = id == 3 ? .88f : (id == 1 ? 1.04f : 1.0f);
    // Smooth facial surface with recessed sockets and integrated nose / cheek planes.
    // Catmull-Rom rings avoid the stacked primitive silhouette of the enemy heads.
    struct HeadRing { float y, x, z, offset; };
    const HeadRing rings[] = {{.020f,.047f,.055f,-.044f},{.043f,.082f,.090f,-.035f},
        {.085f,.112f,.108f,-.025f},{.145f,.133f,.132f,-.007f},{.205f,.140f,.143f,.002f},
        {.270f,.133f,.139f,.008f},{.325f,.111f,.119f,.012f},{.365f,.070f,.080f,.015f},{.382f,.001f,.001f,.015f}};
    auto cubic=[](float a,float b,float c,float d,float t){return .5f*((2*b)+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t);};
    auto bump=[](float x,float y,float cx,float cy,float sx,float sy){float a=(x-cx)/sx,b=(y-cy)/sy;return std::exp(-.5f*(a*a+b*b));};
    const int rows=80, cols=96;
    uint32_t base=(uint32_t)skin.vertices.size();
    for(int row=0;row<=rows;row++) {
        float u=(float)row/rows*8; int k=std::min(7,(int)u); float t=u-k;
        const auto &a=rings[std::max(0,k-1)], &b=rings[k], &c=rings[k+1], &d=rings[std::min(8,k+2)];
        float y=cubic(a.y,b.y,c.y,d.y,t), rx=cubic(a.x,b.x,c.x,d.x,t)*w;
        float rz=cubic(a.z,b.z,c.z,d.z,t), off=cubic(a.offset,b.offset,c.offset,d.offset,t);
        for(int col=0;col<=cols;col++) {
            float angle=2*PI*col/cols;
            float x=std::cos(angle)*rx, z=std::sin(angle)*rz+off;
            float front=std::pow(std::max(0.f,-std::sin(angle)),8.f);
            float shape=.038f*bump(x,y,0,.167f,.021f,.027f)+.013f*bump(x,y,0,.209f,.014f,.040f)
                +.007f*bump(x,y,.077f*w,.154f,.035f,.025f)+.007f*bump(x,y,-.077f*w,.154f,.035f,.025f)
                -.012f*bump(x,y,.057f*w,.211f,.028f,.017f)-.012f*bump(x,y,-.057f*w,.211f,.028f,.017f)
                +.006f*bump(x,y,0,.078f,.045f,.023f);
            z-=shape*front;
            Vertex v; v.pos=Vec3(x,y,z); v.uv=Vec2((float)col/cols,(float)row/rows);
            float warmth=.96f+.04f*std::sin(y*51.f+x*17.f);
            v.color=Vec3(1,warmth,warmth*.97f); skin.vertices.push_back(v);
        }
    }
    for(int row=0;row<=rows;row++) for(int col=0;col<=cols;col++) {
        auto pos=[&](int r,int c){return skin.vertices[base+r*(cols+1)+c].pos;};
        Vec3 tangent=pos(row,(col+1)%cols)-pos(row,(col+cols-1)%cols);
        Vec3 vertical=pos(std::min(rows,row+1),col)-pos(std::max(0,row-1),col);
        skin.vertices[base+row*(cols+1)+col].normal=normalize(cross(vertical,tangent));
    }
    for(int row=0;row<rows;row++) for(int col=0;col<cols;col++) {
        uint32_t a=base+row*(cols+1)+col,b=a+1,c=a+cols+2,d=a+cols+1;
        addTriFix(skin,a,b,c); addTriFix(skin,a,c,d);
    }
    for (int s : {-1,1}) {
        ellipsoid(skin, T(s*.138f*w,.171f,.006f), Vec3(.024f,.046f,.020f), white, 18, 12);

        // Eyelids surround inset almond eyes, with modeled irises and pupils.

        ellipsoid(b[SL_ACCENT], T(s*.057f*w,.211f,-.133f), Vec3(.021f,.0070f,.004f), Vec3(.62f,.60f,.53f), 24, 12);
        ellipsoid(b[SL_ACCENT], T(s*.056f*w,.211f,-.137f), Vec3(.007f,.007f,.0025f), Vec3(.11f,.14f,.10f), 16, 12);
        ellipsoid(b[SL_ACCENT], T(s*.056f*w,.211f,-.139f), Vec3(.003f,.0045f,.0015f), dark, 12, 10);
        tube(b[SL_ACCENT], {Vec3(s*.027f*w,.234f,-.140f),Vec3(s*.059f*w,.239f,-.141f),Vec3(s*.090f*w,.233f,-.124f)},
             {.0035f,.0045f,.002f}, hair, 10);
        ellipsoid(skin, T(s*.019f,.153f,-.156f), Vec3(.016f,.012f,.016f), white*.92f, 18, 12);
        ellipsoid(b[SL_ACCENT], T(s*.016f,.146f,-.166f), Vec3(.006f,.0035f,.003f), Vec3(.15f,.09f,.07f), 12, 8);
    }
    // Thin upper and lower lips follow the sculpted muzzle.
    tube(b[SL_ACCENT],{Vec3(-.037f,.113f,-.127f),Vec3(-.014f,.117f,-.140f),Vec3(0,.113f,-.143f),Vec3(.014f,.117f,-.140f),Vec3(.037f,.113f,-.127f)},
         {.0015f,.0025f,.002f,.0025f,.0015f},Vec3(.15f,.065f,.048f),12);
    tube(b[SL_ACCENT],{Vec3(-.030f,.105f,-.130f),Vec3(0,.102f,-.144f),Vec3(.030f,.105f,-.130f)},
         {.0015f,.003f,.0015f},Vec3(.20f,.09f,.065f),12);

    // Folded scarf, hanging headset lead, fabric seam detail.
    for (int i=0;i<4;i++) {
        float y = -.004f + i*.016f;
        tube(cloth,{Vec3(-.118f,y,.035f),Vec3(-.115f,y-.018f,-.065f),Vec3(0,y-.044f,-.104f),Vec3(.115f,y-.018f,-.065f),Vec3(.118f,y,.035f)},
             {.023f,.028f,.028f,.028f,.023f},white*(.76f+i*.055f),14);
    }
    if (id == 0) {
        // Ghost: fitted balaclava and a contoured skull mask, with open eye sockets.
        ellipsoid(cloth,T(0,.275f,.026f),Vec3(.146f,.123f,.144f),white*.65f,32,20);
        ellipsoid(cloth,T(0,.091f,-.063f),Vec3(.119f,.081f,.103f),white*.70f,28,18);
        auto& mask = b[SL_ACCENT]; const Vec3 bone(.68f,.66f,.58f);
        ellipsoid(mask,T(0,.282f,-.119f),Vec3(.115f,.059f,.032f),bone,32,18);
        for(int s:{-1,1}) {
            tube(mask,{Vec3(s*.018f,.244f,-.159f),Vec3(s*.052f,.258f,-.162f),Vec3(s*.100f,.244f,-.141f),Vec3(s*.118f,.205f,-.113f),Vec3(s*.091f,.174f,-.145f)},
                 {.011f,.016f,.014f,.013f,.023f},bone,14);
            ellipsoid(mask,T(s*.074f,.149f,-.139f),Vec3(.038f,.024f,.020f),bone,24,14);
        }
        for(int i=-3;i<=3;i++)
            capsule(mask,Vec3(i*.014f,.128f,-.154f),Vec3(i*.013f,.073f,-.137f),.0055f,.0045f,bone,10);
        // Over-ear comms and a curved padded headband, actual geometry.
        tube(gear,{Vec3(-.157f,.207f,.015f),Vec3(-.153f,.330f,.015f),Vec3(-.080f,.405f,.018f),Vec3(.080f,.405f,.018f),Vec3(.153f,.330f,.015f),Vec3(.157f,.207f,.015f)},
             {.013f,.013f,.015f,.015f,.013f,.013f},white,14);
        for(int s:{-1,1}) pillow(gear,T(s*.164f,.205f,.015f),Vec3(.052f,.112f,.084f),white,.016f,3);
        tube(gear,{Vec3(-.173f,.185f,-.010f),Vec3(-.145f,.115f,-.132f),Vec3(-.064f,.100f,-.181f)}, {.004f,.004f,.004f},white,10);
    } else if (id == 1) {
        // Price: full shaped beard, moustache, sideburns, boonie crown and wide soft brim.
        for(int s:{-1,1}) {
            tube(b[SL_ACCENT],{Vec3(s*.118f,.202f,-.045f),Vec3(s*.112f,.133f,-.095f),Vec3(s*.078f,.074f,-.120f),Vec3(s*.035f,.047f,-.117f)},
                 {.018f,.026f,.029f,.024f},hair,18);
            tube(b[SL_ACCENT],{Vec3(0,.137f,-.166f),Vec3(s*.025f,.137f,-.158f),Vec3(s*.052f,.123f,-.143f)},
                 {.010f,.013f,.009f},hair,14);
        }
        ellipsoid(b[SL_ACCENT],T(0,.049f,-.108f),Vec3(.061f,.035f,.037f),hair,24,16);
        extrudeAxis(cloth,Vec3(),Vec3(0,1,0),Vec3(1,0,0),Vec3(0,0,1),{
            Sec(.298f,.144f,.153f,0,.012f),Sec(.327f,.148f,.155f,0,.012f),
            Sec(.389f,.128f,.132f,0,.016f),Sec(.401f,.085f,.091f,0,.016f)},32,white,.3f,true,true);
        extrudeAxis(cloth,Vec3(),Vec3(0,1,0),Vec3(1,0,0),Vec3(0,0,1),{
            Sec(.289f,.219f,.232f,0,-.007f),Sec(.305f,.224f,.237f,0,-.007f),Sec(.314f,.143f,.151f,0,.012f)},40,white*.85f,.3f,true,true);
        for(int i=0;i<8;i++) { float a=i*PI/4;
            pillow(gear,T(std::cos(a)*.144f,.333f,std::sin(a)*.153f+.012f)*RY(-a),Vec3(.016f,.029f,.010f),white,.003f,3);
        }
    } else if(id == 2) {
        // Soap: close-cropped scalp and a raised, tapering mohawk ridge.
        ellipsoid(b[SL_ACCENT],T(0,.297f,.025f),Vec3(.132f,.080f,.128f),hair*.65f,32,18);
        for(int i=0;i<15;i++) {
            float z=-.092f+i*.014f, top=.386f+.040f*std::sin((i+1)*PI/16);
            capsule(b[SL_ACCENT],Vec3(0,.322f,z),Vec3(0,top,z+.008f),.022f,.005f,hair,12);
        }
        // Stubble follows the jaw rather than covering the face with a picture.
        for(int s:{-1,1}) tube(b[SL_ACCENT],{Vec3(s*.106f,.125f,-.075f),Vec3(s*.082f,.079f,-.112f),Vec3(s*.035f,.056f,-.123f)},
                                              {.005f,.006f,.005f},hair*.8f,12);
    } else {
        // Farah: close-fitting patterned head wrap, visible hairline and a tied tail.
        ellipsoid(cloth,T(0,.292f,.029f),Vec3(.128f,.104f,.139f),white,32,20);
        for(int j=0;j<6;j++) {
            float y=.271f+j*.015f;
            tube(gear,{Vec3(-.115f,y,-.039f),Vec3(-.075f,y+.014f,-.110f),Vec3(0,y+.022f,-.128f),Vec3(.075f,y+.014f,-.110f),Vec3(.115f,y,-.039f)},
                 {.0025f,.0025f,.0025f,.0025f,.0025f},white*.75f,8);
        }
        tube(b[SL_ACCENT],{Vec3(-.106f,.266f,-.080f),Vec3(-.075f,.282f,-.120f),Vec3(0,.291f,-.139f),Vec3(.075f,.280f,-.120f),Vec3(.106f,.260f,-.080f)},
             {.009f,.010f,.010f,.010f,.009f},hair,14);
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
    auto loft=[&](const std::vector<Sec>& rings){extrudeAxis(cloth,Vec3(),Y,X,Z,rings,32,W,.3f,true,true);};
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
