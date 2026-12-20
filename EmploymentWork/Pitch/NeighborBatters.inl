// 隣の打席用の低ポリゴンモデル。節の両端を閉じ、どのカメラからでも見えるようにする。
void AddBaySegment(std::vector<Renderer::MeshVertex>& mesh, Vector3 start, Vector3 end,
    float startRadius, float endRadius, FieldColor color)
{
    const Vector3 axis = end - start;
    const Vector3 direction = axis / std::sqrt(LengthSquared(axis));
    Vector3 u = Cross(direction, std::fabs(direction.y) < .9f ? Vector3{0,1,0} : Vector3{1,0,0});
    u = u / std::sqrt(LengthSquared(u));
    const Vector3 v = Cross(direction, u);
    constexpr int sides = 8;
    Vector3 previous = u;
    for (int i = 1; i <= sides; ++i)
    {
        const float angle = 2 * PI * i / sides;
        const Vector3 next = u * std::cos(angle) + v * std::sin(angle);
        const Vector3 a = start + previous * startRadius, b = start + next * startRadius;
        const Vector3 c = end + next * endRadius, d = end + previous * endRadius;
        AddQuad(mesh, a,b,c,d,color);
        AddTriangle(mesh,start,b,a,color);
        AddTriangle(mesh,end,d,c,color);
        previous = next;
    }
}

void DrawBayScreen(float x, float homeZ, float time, PitchAssetCache& assets)
{
    // マシン正面から見て左上寄りにある映像の手（100,95 / 360角）が発射位置。
    const int frame = time < 4.0f ? static_cast<int>(time * 30) : 0;
    const auto* texture = assets.GetPitchVideoFrame(frame);
    if (!texture) return;
    static const auto screen = [] {
        std::vector<Renderer::MeshVertex> quad(6);
        constexpr int corners[] = {0,1,2,0,2,3};
        for (int i = 0; i < 6; ++i)
        {
            auto& p = quad[i];
            p.u = corners[i] == 1 || corners[i] == 2 ? 1.f : 0.f;
            p.v = corners[i] >= 2 ? 1.f : 0.f;
            p.position = {(.5f - p.u) * 1.62f, 2.16f - p.v * 1.62f, 0};
        }
        return quad;
    }();
    Renderer::DrawTexturedTriangleMesh(screen,{x,0,homeZ-17.15f},{},{1,1,1},texture,nullptr,nullptr,nullptr);
}
