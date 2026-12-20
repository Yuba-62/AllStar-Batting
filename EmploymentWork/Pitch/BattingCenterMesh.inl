// BaseballField.cppのメッシュ生成ヘルパーを利用する。外部写真は参考のみで、形状は自作。
#include "TargetSignGlyph.inl"
struct SignFace
{
    size_t begin, end;
    FieldColor color;
};

// 印刷面を奥ネットの三角形で切り分ける。色の境界と文字も下地と同じ平面内で曲がる。
using SignPolygon = std::vector<Vector3>;
SignPolygon ClipSignPolygon(const SignPolygon& polygon,float nx,float ny,float limit)
{
    SignPolygon out;
    if (polygon.empty()) return out;
    Vector3 a=polygon.back();
    float da=a.x*nx+a.y*ny-limit;
    for (auto b : polygon)
    {
        const float db=b.x*nx+b.y*ny-limit;
        if ((da<0)!=(db<0)) out.push_back(a+(b-a)*(da/(da-db)));
        if (db>=0) out.push_back(b);
        a=b; da=db;
    }
    return out;
}

void AddSignPolygon(std::vector<Renderer::MeshVertex>& mesh,const SignPolygon& polygon,FieldColor color)
{
    const float w=BattingCenter::HALF_WIDTH, h=BattingCenter::HEIGHT;
    const float dx=2*w/std::ceil(2*w/FacilityCloth::SPACING), dy=h/std::ceil(h/FacilityCloth::SPACING);
    const auto xs=std::minmax_element(polygon.begin(),polygon.end(),[](auto a,auto b){return a.x<b.x;});
    for (int i=int((xs.first->x+w)/dx);i<=int((xs.second->x+w)/dx);++i)
    {
        const float x=i*dx-w;
        const auto strip=ClipSignPolygon(ClipSignPolygon(polygon,1,0,x),-1,0,-x-dx);
        if (strip.empty()) continue;
        const auto ys=std::minmax_element(strip.begin(),strip.end(),[](auto a,auto b){return a.y<b.y;});
        for (int j=int(ys.first->y/dy);j<=int(ys.second->y/dy);++j)
        {
            const float y=j*dy;
            const auto cell=ClipSignPolygon(ClipSignPolygon(strip,0,1,y),0,-1,-y-dy);
            for (float side : {-1.f,1.f})
            {
                const auto tri=ClipSignPolygon(cell,side*dy,-side*dx,side*(x*dy-y*dx));
                for (size_t k=2;k<tri.size();++k) AddTriangle(mesh,tri[0],tri[k-1],tri[k],color);
            }
        }
    }
}

std::vector<Renderer::MeshVertex> BuildBattingCenterMesh(bool shadowPass, std::array<SignFace, 4>* faces = nullptr,
    size_t* signBegin = nullptr)
{
    std::vector<Renderer::MeshVertex> mesh;
    constexpr FieldColor steel{0.17f, 0.23f, 0.25f, 1};
    constexpr FieldColor pale{0.73f, 0.77f, 0.73f, 1};
    constexpr FieldColor red{0.47f, 0.16f, 0.12f, 1};
    constexpr FieldColor yellow{0.95f, 0.66f, 0.15f, 1};
    constexpr FieldColor dark{0.06f, 0.10f, 0.12f, 1};
    const auto box = [&](float x, float f, float w, float d, float bottom, float top, FieldColor c) {
        AddRectangularPrism(mesh, x, f, w, d, 0, bottom, top, c, c);
    };
    const auto floor = [&](float x0, float x1, float f0, float f1, float y, FieldColor c) {
        AddQuad(mesh, ToWorld(x0,y,f0), ToWorld(x1,y,f0), ToWorld(x1,y,f1), ToWorld(x0,y,f1), c);
    };
    // 開放的な練習場。外周は舗装、内部は人工芝、打席後方は通路。
    floor(-70,70,-55,75,-0.07f,{0.29f,0.34f,0.34f,1});
    floor(-14,14,-7,BattingCenter::FRONT+2,-0.03f,{0.49f,0.52f,0.48f,1});
    for (int row=0; row<static_cast<int>(BattingCenter::FRONT-BattingCenter::BACK); ++row)
        floor(-12.5f,12.5f,-4.0f+row,-3.0f+row,0,
            row%2 ? FieldColor{0.13f,0.34f,0.26f,1} : FieldColor{0.15f,0.37f,0.28f,1});
    floor(-12.5f,12.5f,-6.5f,-2.8f,0.01f,{0.33f,0.36f,0.36f,1});
    AddStrip(mesh,{-12.5f,-2.7f},{12.5f,-2.7f},0.10f,0.022f,yellow);

    constexpr float w=BattingCenter::HALF_WIDTH, b=BattingCenter::BACK;
    constexpr float f=BattingCenter::FRONT, h=BattingCenter::HEIGHT;
    for(float x : {-w,w}) {
        for(float z=b;z<f;z+=6) box(x,z,0.18f,0.18f,0,h+0.15f,steel);
        box(x,f,0.18f,0.18f,0,h+0.15f,steel);
        box(x,(b+f)*.5f,0.14f,f-b,h-.15f,h+.02f,steel);
        box(x,(b+f)*.5f,0.12f,f-b,h*.5f,h*.5f+.12f,steel);
    }
    for(float z : {b,(b+f)*.5f,f}) box(0,z,w*2+.2f,.14f,h-.15f,h+.02f,steel);
    // 5打席。中央がプレイヤー、隣の打席もマット・白線・操作盤・バットを配置。
    for(int bay=-2;bay<=2;++bay) {
        const float x=bay*5.0f;
        floor(x-2.15f,x+2.15f,-1.9f,1.5f,0.012f,red);
        for(float side : {-0.93f,0.93f})
            AddRectangleOutline(mesh,x+side,0.35f,1.22f,1.83f,0.055f,0.024f,CHALK_WHITE);
        // 各打席の本塁（中央は既存の公式形状）。
        if(bay!=0) floor(x-0.215f,x+0.215f,0,0.43f,0.025f,CHALK_WHITE);
        box(x+1.9f,-1.75f,0.35f,0.30f,0,1.08f,steel);
        box(x+1.9f,-1.75f,0.48f,0.35f,1.08f,1.48f,pale);
        box(x+1.9f,-1.56f,0.31f,0.015f,1.22f,1.39f,dark);
        box(x+1.77f,-1.55f,0.06f,0.02f,1.13f,1.19f,yellow);
        box(x-1.95f,-2.0f,0.45f,0.32f,0,0.25f,steel);
        for(float offset : {-0.12f,0.12f}) box(x-1.95f+offset,-2,0.045f,0.045f,0.2f,1.03f,yellow);
        // マシン室の台座と投球機。中央はプレイ側の可変リリース対応マシンを使う。
        box(x,18.5f,3.6f,4.0f,0,0.254f,pale);
        if(bay!=0) {
            box(x,18.2f,1.9f,1.9f,0.254f,2.35f,dark);
            box(x,17.23f,1.7f,0.04f,0.4f,2.2f,steel);
            box(x,17.19f,0.34f,0.05f,1.38f,1.72f,dark);
        }
        // 打席番号のランプ（1～5本の発光色バー）。
        box(x,20.6f,2.5f,0.14f,2.8f,3.48f,dark);
        for(int n=0;n<bay+3;++n) box(x+(n-(bay+2)*0.5f)*0.23f,20.51f,0.10f,0.025f,2.98f,3.30f,yellow);
    }
    AddHomePlate(mesh);
    for(int divider=-2;divider<=1;++divider) {
        const float x=(divider+0.5f)*BattingCenter::BAY_WIDTH;
        for(float f : {-4.0f,4.0f}) {
            box(x,f,0.12f,0.12f,0,3.7f,steel);
            box(x,f,0.21f,0.21f,0,1.5f,{0.15f,0.37f,0.29f,1});
        }
        box(x,0,0.12f,8,3.5f,3.65f,steel);
    }
    // 打席上の庇・梁・照明、後方のベンチ。投球軌道の上はネット天井。
    box(0,-3.2f,26,6.8f,3.85f,4.05f,steel);
    for(float f : {-6.3f,-0.1f}) box(0,f,25.4f,0.16f,3.6f,3.85f,pale);
    for(int bay=-2;bay<=2;++bay) {
        const float x=bay*5.0f;
        box(x,-0.8f,2.1f,0.2f,3.62f,3.69f,{0.98f,0.96f,0.80f,1});
        box(x,-5.3f,3.1f,0.48f,0.42f,0.54f,yellow);
        for(float dx : {-1.15f,1.15f}) box(x+dx,-5.3f,0.12f,0.4f,0,0.42f,steel);
    }
    // 遠端に機械室の低い建屋。白球の背景となる落ち着いた濃色壁。
    box(0,BattingCenter::FRONT+1.1f,26,1.8f,0,4.0f,{0.18f,0.26f,0.27f,1});
    box(0,BattingCenter::FRONT+1.1f,26.6f,2.2f,4,4.18f,pale);
    for(float x=-12;x<12;x+=1.0f) box(x,BattingCenter::FRONT+.18f,0.035f,0.025f,0.3f,3.7f,steel);
    // 看板の位置・大きさ・種類は当たり判定と同じ定義を使用。
    constexpr float signLayerSeparation = .01f;
    if (signBegin) *signBegin=mesh.size();
    constexpr float signFrontOffset = 4 * signLayerSeparation;
    for(int index=3;index>=0;--index) {
        const auto& target=BattingCenter::Targets()[index];
        const float brightness=BattingCenter::SIGN_BRIGHTNESS;
        const FieldColor color{target.r*brightness,target.g*brightness,target.b*brightness,1};
        const size_t faceBegin = mesh.size();
        const float depth = f - (shadowPass ? signFrontOffset : (4 - index) * signLayerSeparation);
        SignPolygon ellipse;
        for(int segment=0;segment<128;++segment) {
            const float a=segment*6.2831853f/128;
            ellipse.push_back(ToWorld(target.x+std::cos(a)*target.width*.5f,target.y+std::sin(a)*target.height*.5f,depth));
        }
        AddSignPolygon(mesh,ellipse,color);
        // 看板の色と文字は一枚の面に印刷されたものとして扱い、最外周の形だけで影を作る。
        if (shadowPass) break;
        if (faces) (*faces)[index] = {faceBegin, mesh.size(), color};
        // 名称と点数を2行で表示。字形も3Dメッシュなので遠近・遮蔽に従う。
        const auto text = [&](const std::wstring& value, float centerY, float letterSize) {
            const float left=target.x+value.size()*letterSize*.5f;
            for(size_t letter=0;letter<value.size();++letter) {
                // 字形は正規化済みなので、促音は小さく描いて下端をそろえる。
                const float glyphSize=letterSize*(value[letter]==L'ッ' ? .7f : 1.0f);
                const float pixel=glyphSize/32.0f;
                const float glyphLeft=left-letter*letterSize-(letterSize-glyphSize)*.5f;
                const float glyphTop=centerY-letterSize*.5f+glyphSize;
                const auto rows=TargetSignGlyph(value[letter]);
                for(int row=0;row<32;++row) for(int col=0;col<32;) {
                    if(!(rows[row] & (1u<<col))) { ++col; continue; }
                    const int first=col;
                    while(col<32 && (rows[row] & (1u<<col))) ++col;
                    const float x0=glyphLeft-first*pixel;
                    const float x1=glyphLeft-col*pixel;
                    const float y=glyphTop-row*pixel;
                    AddSignPolygon(mesh,{ToWorld(x0,y,f-.08f),ToWorld(x1,y,f-.08f),
                        ToWorld(x1,y-pixel,f-.08f),ToWorld(x0,y-pixel,f-.08f)},CHALK_WHITE);
                }
            }
        };
        const std::wstring name=target.label;
        // 内側の看板との間の空き領域へ配置。サイズ変更にも追従する。
        const float bottom=target.y-target.height*.5f;
        const float innerBottom=index==0 ? target.y+target.height*.5f :
            BattingCenter::Targets()[index-1].y-BattingCenter::Targets()[index-1].height*.5f;
        const float labelY=(bottom+innerBottom)*.5f;
        const float space=innerBottom-bottom;
        const float nameSize=(std::min)(target.width/(name.size()+1),space*.30f);
        text(name,labelY+space*.18f,nameSize);
        text(std::to_wstring(BattingCenter::Points(target.result))+L"点",labelY-space*.22f,space*.23f);    }    return mesh;
}
