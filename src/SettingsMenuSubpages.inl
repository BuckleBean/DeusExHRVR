// Secondary pages share the main panel's flat controls, gold primary action,
// spacing and footer. Hit rectangles and input/save behavior remain unchanged.
void Subpage(const SettingsMenu::State& s,const Transport::MenuState& game){
    using namespace SettingsMenu;
    auto hover=[&](Rect r){return s.pointer&&r.Has(s.x,s.y);};
    auto control=[&](Rect r,const wchar_t* label,bool enabled=true,bool primary=false){
        enabled=enabled&&!s.saving;Flat(r,label,enabled&&hover(r),enabled);
        if(primary&&enabled)Accent(r,label);
    };
    auto heading=[&](const wchar_t* name,const wchar_t* context){
        Text(name,240,60,1120,55,true,true);
        Paragraph(context,240,126,780,58,RGB(180,177,155));
    };
    // The back button names the tab it returns to (Claude, December 5).
    auto footer=[&](const wchar_t* hint,const wchar_t* back){
        const wchar_t* status=s.saving?L"Saving...":s.committed&&game.result==3?
            L"Applied; save failed. Select Save to retry.":s.committed&&game.result==2?
            L"Change refused. Select Save to retry.":hint;
        Text(status,240,StatusY,1120,40,false,true);
        control(ListBack,back);
        control(ListDiscard,L"DISCARD CHANGES",s.Dirty());
        control(ListSave,s.saving?L"SAVING...":L"SAVE & BACK",s.Dirty(),s.Dirty());
    };
    if(s.recenterAt){
        heading(L"RECENTER VIEW",L"MOVEMENT / RECENTER");
        Fill(340,236,920,410,RGB(25,29,22));
        Paragraph(L"Face forward and get comfortable.",400,280,800,65);
        wchar_t seconds[8];swprintf_s(seconds,L"%d",s.recenterSeconds);
        Text(seconds,560,375,480,90,true);
        Paragraph(L"Your settings will not change.",400,545,800,65);
        control(Back,L"CANCEL");
    }else if(s.scalePage){
        heading(L"SCALE & EYE HEIGHT",L"MOVEMENT");
        Fill(240,184,1120,166,RGB(25,29,22));
        Paragraph(L"WORLD SCALE",280,198,340,44,RGB(233,185,79));
        Paragraph(L"Lower values make the world look larger.",620,198,708,48);
        wchar_t value[90];swprintf_s(value,L"%.6g",double(s.draftScale));
        Text(value,560,260,480,62,true);
        control(ScaleMinus,L"-",s.draftScale>10);control(ScalePlus,L"+",s.draftScale<1000);
        swprintf_s(value,L"RESET %.6g",double(LiveWorldScale::Default));
        control(ScaleReset,value,s.draftScale!=LiveWorldScale::Default);
        Fill(240,372,1120,318,RGB(25,29,22));
        Paragraph(L"STANDING EYE HEIGHT",280,392,470,48,RGB(233,185,79));
        Paragraph(L"Measure from the floor to your eyes.",760,392,580,54);
        const int cm=s.draftPages.eyeCm;
        const bool available=s.draftPages.valid();
        const int inches=int(std::round(cm/2.54));
        if(cm)swprintf_s(value,L"%d cm   /   %d ft %d in",cm,inches/12,inches%12);
        else swprintf_s(value,L"GAME  (~%.0f cm)",StandingEye::native*100./s.draftScale);
        Text(value,524,464,552,62,true);
        control(EyeDown5,L"-5",available&&cm!=StandingEye::minimum);
        control(EyeMinus,L"-1",available&&cm!=StandingEye::minimum);
        control(EyePlus,L"+1",available&&cm!=StandingEye::maximum);
        control(EyeUp5,L"+5",available&&cm!=StandingEye::maximum);
        const bool unsupported=cm&&!StandingEye::supported(cm,s.draftScale);
        Paragraph(unsupported?L"Outside the supported range at this scale. Game height will be used.":
            L"Adjust in centimetres. Smaller values bring you closer to the floor.",282,548,1050,52);
        control(EyeReset,L"USE GAME HEIGHT",available&&cm);
        footer(L"Save and resume play to apply both settings.",L"MOVEMENT");
    }else if(s.holdPage){
        heading(L"HOLD DELAYS",L"CONTROLS / TAP AND HOLD");
        Paragraph(L"BUTTON",240,177,470,36,RGB(233,185,79));
        Paragraph(L"HOLD BEFORE IT ACTS",760,177,530,36,RGB(233,185,79));
        for(int i=0;i<HoldRows;++i){
            int y=220+i*57;auto v=s.draftHold[size_t(i)];
            Fill(220,y,1070,49,RGB(24,28,22));
            if(v!=s.originalHold[size_t(i)])Fill(221,y+17,4,14,RGB(233,185,79));
            Text(ButtonBindings::SourceLabel(size_t(i)),240,y,470,49,false,true);
            wchar_t value[32];if(v)swprintf_s(value,L"%u ms",v);else wcscpy_s(value,L"OFF");
            Text(value,870,y,310,49,true);
            control(HoldMinus(i),L"-",v>0);control(HoldPlus(i),L"+",v<uint32_t(HoldMenuMax));
        }
        footer(L"Set a delay here; assign the tap action in Button Mapping.",L"CONTROLS");
    }else if(s.remapping){
        heading(L"BUTTON MAPPING",L"CONTROLS / GAMEPLAY ACTIONS");
        control(ResetBindings,L"RESTORE DEFAULTS",!s.listening&&!s.confirming&&!s.resetConfirm);
        Paragraph(L"ACTION",240,177,470,36,RGB(233,185,79));
        Paragraph(L"ASSIGNED CONTROL",760,177,530,36,RGB(233,185,79));
        for(int row=0;row<Rows;++row){
            int y=220+row*57;auto target=ButtonBindings::Targets[s.page+row];
            auto label=Assigned(target.value,s.draftBindings,game);
            Fill(220,y,1070,49,RGB(24,28,22));
            if(label!=Assigned(target.value,s.originalBindings,game))Fill(221,y+17,4,14,RGB(233,185,79));
            Text(target.label,240,y,470,49,false,true);
            control(Row(row),label.c_str(),!s.listening&&!s.confirming&&!s.resetConfirm);
        }
        control(PageUp,L"^",s.page>0);control(PageDown,L"v",s.page<Actions-Rows);
        footer(L"Select an action, then press and release its new control.",L"CONTROLS");
        if(s.listening||s.confirming||s.resetConfirm){
            Fill(220,170,1160,680,RGB(19,23,17));
            Fill(220,170,1160,4,RGB(233,185,79));
            if(s.resetConfirm){
                Text(L"RESTORE DEFAULT BINDINGS?",280,250,1040,65,true,true);
                Paragraph(L"Replaces gameplay assignments and clears custom tap / hold bindings.",280,365,1040,90);
                Paragraph(L"Choose Save & Back afterward to apply, or Discard Changes to keep your setup.",280,490,1040,90);
                control(Confirm,L"RESTORE DEFAULTS",true,true);
            }else{
                Text(ButtonBindings::Targets[s.selected].label,280,250,1040,65,true,true);
                if(s.listening){
                    Paragraph(s.captureReady?L"Press and release a button or trigger.":L"Release controls to begin.",280,355,1040,80,RGB(233,185,79));
                    Paragraph(L"For an existing tap / hold control, use the gesture you want.",280,465,1040,80);
                    Paragraph(L"Left menu button cancels. Right stick up / down also supported.",280,575,1040,80);
                }else{
                    auto assign=std::wstring(L"Assign to ")+ControlName(size_t(s.candidate),game)+L"?";
                    Paragraph(assign.c_str(),280,350,1040,80,RGB(233,185,79));
                    auto displaced=std::wstring(L"Replaces: ")+ButtonBindings::Label(s.draftBindings[size_t(s.candidate)]);
                    Paragraph(displaced.c_str(),280,455,1040,60);
                    auto previous=std::wstring(L"Previous: ")+Assigned(ButtonBindings::Targets[s.selected].value,s.draftBindings,game);
                    Paragraph(previous.c_str(),280,530,1040,80);
                    Paragraph(L"Other custom assignments for this action will be replaced.",280,635,1040,65);
                    control(Confirm,L"ASSIGN",true,true);
                }
            }
            control(Cancel,L"CANCEL");
        }
    }
}
