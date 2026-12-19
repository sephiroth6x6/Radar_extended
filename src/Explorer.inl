    // The settings tab owns these copies. Never retain SDK pointers between refreshes.
    struct ExplorerRow {
        uint32_t id;
        int type;
        float distance;
        std::string name,subtype,path,search;
    };
    struct Explorer {
        std::vector<ExplorerRow> rows;
        std::vector<int> filtered;
        uint64_t area=0,due=0;
        int type=-1;
        bool freeze=false,reverse=false;
        char search[256]{};
        std::string message;
    } explorer;
    static const char* typeText(int type){
        switch(static_cast<T>(type)){
#define RADAR_TYPE(v) case T::v: return #v
            RADAR_TYPE(Unidentified); RADAR_TYPE(Chest); RADAR_TYPE(NPC);
            RADAR_TYPE(Player); RADAR_TYPE(Shrine); RADAR_TYPE(Monster);
            RADAR_TYPE(DeliriumBomb); RADAR_TYPE(DeliriumSpawner);
            RADAR_TYPE(OtherImportant); RADAR_TYPE(Item); RADAR_TYPE(Renderable);
            RADAR_TYPE(AreaTransition); RADAR_TYPE(ExpeditionMarker);
            RADAR_TYPE(ExpeditionRemnant); RADAR_TYPE(AzmeriWisp);
#undef RADAR_TYPE
            default:return "Unknown";
        }
    }
    static std::string subText(S kind){
        switch(kind){
#define RADAR_SUB(v) case S::v: return #v
            RADAR_SUB(Unidentified); RADAR_SUB(None); RADAR_SUB(PlayerSelf);
            RADAR_SUB(PlayerOther); RADAR_SUB(ChestMagic); RADAR_SUB(ChestRare);
            RADAR_SUB(ExpeditionChest); RADAR_SUB(BreachChest); RADAR_SUB(Strongbox);
            RADAR_SUB(JewellerStrongbox); RADAR_SUB(ResearcherStrongbox);
            RADAR_SUB(LargeStrongbox); RADAR_SUB(OmenChest); RADAR_SUB(SpecialNPC);
            RADAR_SUB(POIMonster); RADAR_SUB(PinnacleBoss); RADAR_SUB(WorldItem);
            RADAR_SUB(InventoryItem);
#undef RADAR_SUB
            default:return std::to_string(int(kind));
        }
    }
    void filterExplorer(){
        auto& x=explorer;
        x.filtered.clear();
        const auto term=lower(x.search);
        for(int i=0;i<int(x.rows.size());++i){
            const auto& r=x.rows[i];
            if((x.type<0||x.type==r.type)&&r.search.find(term)!=std::string::npos)
                x.filtered.push_back(i);
        }
        if(x.reverse)std::reverse(x.filtered.begin(),x.filtered.end());
    }
    void refreshExplorer(bool force){
        auto& x=explorer;
        const auto& game=ctx()->Game;
        const auto current=game.GetAreaChangeCounter();
        if(x.area!=current||!game.IsInGame()){
            x.rows.clear();x.filtered.clear();x.area=current;x.due=0;
            x.message.clear();
            if(!game.IsInGame())return;
        }
        if(!force&&(x.freeze||GetTickCount64()<x.due))return;
        x.due=GetTickCount64()+1000;
        auto snap=game.GetSnapshot();
        if(current!=game.GetAreaChangeCounter()||!snap.Player.IsValid){
            x.rows.clear();x.filtered.clear();return;
        }
        x.rows.clear();
        x.rows.reserve(snap.Entities.size());
        for(const auto& e:snap.Entities){
            if(!e.IsValid||e.Id==snap.Player.Id)continue;
            float d=std::hypot(e.GridPositionX-snap.Player.GridPositionX,
                               e.GridPositionY-snap.Player.GridPositionY);
            if(!std::isfinite(d))continue;
            auto path=utf(e.Path);
            auto display=utf(e.PlayerName);
            if(display.empty())display=path.substr(path.find_last_of("/\\")+1);
            if(display.empty())display=typeText(int(e.EntityType));
            auto sub=subText(e.EntitySubtype);
            auto index=lower(display+" "+path+" "+sub+" "+typeText(int(e.EntityType))+" "+category(e));
            x.rows.push_back({e.Id,int(e.EntityType),d,std::move(display),std::move(sub),std::move(path),std::move(index)});
        }
        std::sort(x.rows.begin(),x.rows.end(),[](const ExplorerRow& a,const ExplorerRow& b){
            return a.distance==b.distance?a.id<b.id:a.distance<b.distance;
        });
        filterExplorer();
        x.due=GetTickCount64()+1000;
    }
    void addExplorerTarget(const ExplorerRow& r){
        if(r.path.empty()||r.path.size()>=sizeof(pattern)){
            explorer.message="Cannot use an empty or oversized metadata path.";return;
        }
        for(const auto& s:opts.items)
            if(!s.byName&&s.exact&&lower(s.match)==lower(r.path)){
                explorer.message="Already in Custom: "+s.name;return;
            }
        Style s;s.name=r.name.size()<sizeof(title)?r.name:"Target "+std::to_string(r.id);
        s.match=r.path;s.group="Custom Icons";s.exact=true;s.overview=true;
        s.x=1;s.y=58;s.sourceType=r.type;
        opts.items.push_back(s);dirty=true;nextScan=0;
        explorer.message="Added to Icon Management > Custom: "+s.name;
    }
    void entityExplorer(){
        auto& x=explorer;
        ImGui::Checkbox("Pause",&x.freeze);ImGui::SameLine();
        bool force=ImGui::Button("Refresh");
        ImGui::SameLine();ImGui::TextUnformatted(x.freeze?"Paused":"Live (1 s)");
        refreshExplorer(force);
        ImGui::SetNextItemWidth(-1);
        bool changed=ImGui::InputTextWithHint("##find","Search name, metadata, type or subtype",x.search,sizeof x.search);
        ImGui::SetNextItemWidth(200);
        if(ImGui::BeginCombo("Type",x.type<0?"All":typeText(x.type))){
            for(int i=-1;i<=int(T::AzmeriWisp);++i){
                if(ImGui::Selectable(i<0?"All":typeText(i),i==x.type)){x.type=i;changed=true;}
            }ImGui::EndCombo();
        }
        ImGui::SameLine();
        if(ImGui::Button(x.reverse?"Distance: farthest first":"Distance: nearest first")){
            x.reverse=!x.reverse;changed=true;
        }
        if(changed)filterExplorer();
        ImGui::SameLine();ImGui::Text("%d / %d",int(x.filtered.size()),int(x.rows.size()));
        if(!x.message.empty())ImGui::TextWrapped("%s",x.message.c_str());
        ImGui::TextDisabled("Distance in grid units. + Add matches every object with the same metadata path.");
        constexpr auto flags=ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollY|ImGuiTableFlags_ScrollX|
            ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingFixedFit;
        if(!ImGui::BeginTable("Live entities",6,flags,{0,ImGui::GetTextLineHeightWithSpacing()*18}))return;
        ImGui::TableSetupColumn("Distance",0,86);
        ImGui::TableSetupColumn("Actions",0,150);
        ImGui::TableSetupColumn("Name",0,200);
        ImGui::TableSetupColumn("Type",0,162);
        ImGui::TableSetupColumn("Subtype",0,172);
        ImGui::TableSetupColumn("Metadata path",0,600);
        ImGui::TableSetupScrollFreeze(2,1);ImGui::TableHeadersRow();
        ImGuiListClipper clip;clip.Begin(int(x.filtered.size()));
        while(clip.Step())for(int n=clip.DisplayStart;n<clip.DisplayEnd;++n){
            const auto& r=x.rows[x.filtered[n]];
            ImGui::PushID(int(r.id));ImGui::TableNextRow();ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();ImGui::Text("%.1f",r.distance);
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(r.path.empty());
            if(ImGui::Button("Copy")){ImGui::SetClipboardText(r.path.c_str());x.message="Path copied";}
            ImGui::SameLine();ImGui::BeginDisabled(r.path.size()>=sizeof(pattern));
            if(ImGui::Button("+ Add"))addExplorerTarget(r);
            ImGui::EndDisabled();ImGui::EndDisabled();
            auto textCell=[](const char* value){
                ImGui::TableNextColumn();ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(value);
                if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",value);
            };
            textCell(r.name.c_str());textCell(typeText(r.type));textCell(r.subtype.c_str());
            textCell(r.path.empty()?"(no metadata)":r.path.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
