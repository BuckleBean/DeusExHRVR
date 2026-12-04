    {
        SettingsMenuDraw art;SettingsMenu::State ui;ui.open=ui.visible=true;
        ui.LoadTabDrafts(game);ui.tab=SettingsMenu::TabMovement;
        auto at=[](const void* p,int x,int y){return static_cast<const uint32_t*>(p)[y*SettingsMenu::Width+x];};
        assert((at(art.Draw(ui,game),200,400)>>24)==255);
        art.translucent=true;
        for(bool srgb:{false,true}){
            art.srgb=srgb;auto p=art.Draw(ui,game);assert(p);
            assert((at(p,200,400)>>24)==(srgb?245u:224u));
            assert((at(p,230,230)>>24)==255); // row remains solid
            assert((at(p,1085,400)>>24)==255); // help plate remains solid
            assert(at(p,0,0)==0x90000000u); // scrim unchanged
            for(uint32_t rgb:{0u,0x13120du,0xffffffu}){
                auto value=MenuArtwork::Premultiplied(rgb,128,srgb);
                for(unsigned shift:{0u,8u,16u}){
                    float c=float((value>>shift)&255)/255;
                    assert((srgb?MenuArtwork::Linear(c):c)<=128.f/255+.005f);
                }
            }
            ui.exitConfirm=true;assert((at(art.Draw(ui,game),200,400)>>24)==255);ui.exitConfirm=false;
            ui.pointer=true;ui.x=200;ui.y=400;assert((at(art.Draw(ui,game),195,395)>>24)==(srgb?245u:224u));ui.pointer=false;
        }
        auto cache=out/L"synthetic.cursor";MenuArtwork::Cursor cursor;
        assert(!cursor.Load((out/L"missing.cursor").c_str()));
        std::array<uint32_t,128*128> tex{};tex.fill(0x80ffffffu);
        {std::ofstream f(cache,std::ios::binary);f.write("DXHRCSR1",8);f.write(reinterpret_cast<const char*>(tex.data()),sizeof(tex));}
        assert(cursor.Load(cache.c_str()));
        for(bool srgb:{false,true}){
            std::array<uint32_t,64*64> image{};
            cursor.Draw(image.data(),64,64,6,6,srgb);
            assert(image[0]==MenuArtwork::Premultiplied(0xffffffu,128,srgb));
            assert(image[63*64+63]==0); // no writes outside artwork
            cursor.Draw(image.data(),64,64,-40,-40,srgb); // clipped on both axes
            cursor.Draw(image.data(),64,64,63,63,srgb);
        }
        {std::ofstream f(cache,std::ios::binary|std::ios::app);f.put('x');}
        assert(!cursor.Load(cache.c_str())&&!cursor.ready);
        {std::ofstream f(cache,std::ios::binary);f.write("DXHRCSR1",8);}
        assert(!cursor.Load(cache.c_str()));
        printf("PASS menu artwork: opt-in shell, opaque controls/dialogs, no moving pointer backing, linear and sRGB blending, bounded cursor cache and clipping\n");
    }
