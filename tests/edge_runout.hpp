#pragma once

// Included beside the junction fixture to exercise the full sequence of
// level correction, clipping and edge stripe geometry as a single mesh.
TEST_CASE("junction layout: both outer edge lines reach the tip of a shallow split") {
    struct Strip {
        P centre,along,side;
        double s=0.,median=0.;
        std::vector<double> offsets{-4.,0.,4.};
        P at(double t,double w) const { return centre+t*along+w*side; }
    };
    for (double hand:{-1.,1.}) {
        Fixture f({4100096.,-3999744.});
        const P centre(128.,128.),turn(12.*hand,100.);
        f.ribbon(K::Arterial,{128,28},{128,228},8.,deck,true,true);
        f.ribbon(K::Arterial,centre,centre+turn,8.,deck);
        terrain::Island land(42);
        const auto add=[&](int id,P along,double off) {
            std::vector<Vertex> mesh;
            Ctx c{land,{0,0},f.origin,0,MeshBuilder(mesh)};
            const Strip strip{centre+f.origin,along,{-along.y,along.x}};
            const auto levels=[&](double t) {
                std::vector<double> h;
                for (auto v:strip.offsets) h.push_back(deck(strip.at(t,v)-f.origin));
                return h;
            };
            const auto first=id ? 0. : -8.;
            emitMarkings(c,strip,first,8.,levels(first),levels(8.),
                         {{off,&kWhite,1.,1.,&f.near,&f.net.roads[id]}});
            f.vertices.insert(f.vertices.begin()+f.layout.ranges[id].end,mesh.begin(),mesh.end());
            f.layout.ranges[id].end+=mesh.size();
            if (!id) {
                f.layout.ranges[1].first+=mesh.size();
                f.layout.ranges[1].end+=mesh.size();
            }
            return strip;
        };
        const auto a=add(0,{0.,1.},3.6*hand);
        add(0,-a.along,3.6*hand);
        const auto b=add(1,glm::normalize(turn),-3.6*hand);
        f.join();
        const auto painted=[&](P world) {
            const auto p=world-f.origin;
            for (std::size_t k=0;k<f.vertices.size();k+=3) {
                if (f.vertices[k].material!=unsigned(Material::TrimPaint)) continue;
                bool inside=true;
                for (int j=0;j<3;++j) {
                    const auto v=f.vertices[k+j].pos,w=f.vertices[k+(j+1)%3].pos;
                    if ((w.x-v.x)*(p.y-v.z)-(w.z-v.z)*(p.x-v.x)>.0001) inside=false;
                }
                if (inside) return true;
            }
            return false;
        };
        for (double s=.1;s<7.9;s+=.2) {
            CAPTURE(hand); CAPTURE(s);
            CHECK(painted(a.at(-s,3.6*hand)));
            CHECK(painted(a.at(s,3.6*hand)));
            CHECK(painted(b.at(s,-3.6*hand)));
            CHECK_FALSE(painted(a.at(s,0.)));
        }
        for (const auto& v:f.vertices) if (v.material==unsigned(Material::TrimPaint))
            CHECK(std::abs(v.pos.y-deck({v.pos.x,v.pos.z})-kMarkLift)<.003);
    }
}
