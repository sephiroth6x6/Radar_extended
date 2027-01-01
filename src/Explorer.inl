    struct ExplorerRow {
        uint32_t id=0;
        int source=0, type=-1;
        float x=0,y=0,distance=0;
        bool position=false,valid=true,sleeping=false,opened=false;
        std::string key,name,subtype,path,tgt,components,search;
        Json data;
    };
    struct Explorer {
        std::vector<ExplorerRow> rows;
        std::vector<int> filtered;
        uint64_t area=0,due=0;
        bool ready=false,roomsSupported=false,roomsReady=false;
        bool freeze=false,reverse=false,includeInvalid=true,includeSleeping=true,includeUnknown=true;
        int source=0,type=-1;
        char search[256]{};
        std::string message,areaName,areaHash,selectedKey;

        Json baseline=nullptr,latest=nullptr,delta=nullptr,context=nullptr;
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
    static const char* sourceText(int source){
        switch(source){case 1:return "TGT Locations";case 2:return "Area Rooms";case 3:return "Entity TGT path";default:return "Entity metadata";}
    }
    static std::string componentNames(const E& e){
        const auto& c=e.Components;
        std::string s;
#define RADAR_COMPONENT(v) if(c.v){if(!s.empty())s+=", ";s+=#v;}
        RADAR_COMPONENT(Render) RADAR_COMPONENT(Positioned) RADAR_COMPONENT(Life)
        RADAR_COMPONENT(Targetable) RADAR_COMPONENT(Chest) RADAR_COMPONENT(Shrine)
        RADAR_COMPONENT(Player) RADAR_COMPONENT(Npc) RADAR_COMPONENT(Buffs)
        RADAR_COMPONENT(WorldItem) RADAR_COMPONENT(AreaTransition) RADAR_COMPONENT(MinimapIcon)
        RADAR_COMPONENT(Stats) RADAR_COMPONENT(Actor) RADAR_COMPONENT(Animated)
        RADAR_COMPONENT(Base) RADAR_COMPONENT(Charges) RADAR_COMPONENT(Mods)
        RADAR_COMPONENT(Stack) RADAR_COMPONENT(Transitionable) RADAR_COMPONENT(StateMachine)
        RADAR_COMPONENT(DiesAfterTime) RADAR_COMPONENT(TriggerableBlockage) RADAR_COMPONENT(OMP)
#undef RADAR_COMPONENT
        return s;
    }
    bool wideScanEffective=false;
    bool autoWideScan() const {
        if(!opts.overlay||!opts.hideCompleted||opts.opened)return false;
        return std::any_of(opts.items.begin(),opts.items.end(),[](const Style& s){
            if(s.source!=2||s.match.empty()||(!s.visible&&!s.path))return false;
            const auto terms=RadarTargets::terms(s.match);
            if(std::any_of(terms.begin(),terms.end(),[](auto& t){return t.find("suppl")!=std::string::npos;}))return true;
            const std::string example="metadata/terrain/gallows/leagues/conquerors/encounters/act_1/act_1_genericsupplies/act1_supplies_01.arm";
            return RadarTargets::matches(terms,example,s.exact);
        });
    }
    void applyWideScan(bool force=false){
        const bool requested=opts.wideScan||autoWideScan();
        if(!force&&wideScanEffective==requested)return;
        wideScanEffective=requested;
        ctx()->Overlay.SetIncludeSleepingEntities(requested);
        ctx()->Overlay.SetEntityScanFlags(requested?PluginSDK::EntityScan::IncludeSleeping:0);
    }
    void filterExplorer(){
        auto& x=explorer;
        x.filtered.clear();
        const auto term=lower(x.search);
        for(int i=0;i<int(x.rows.size());++i){
            const auto& r=x.rows[i];
            if(r.source!=x.source||r.search.find(term)==std::string::npos)continue;
            if(r.source==0&&((x.type>=0&&x.type!=r.type)||(!x.includeInvalid&&!r.valid)||
               (!x.includeSleeping&&r.sleeping)||(!x.includeUnknown&&r.type==int(T::Unidentified))))continue;
            x.filtered.push_back(i);
        }
        if(x.reverse)std::reverse(x.filtered.begin(),x.filtered.end());
    }
    void refreshExplorer(bool force){
        auto& x=explorer;
        const auto& game=ctx()->Game;
        const auto current=game.GetAreaChangeCounter();
        if(x.area!=current||!game.IsInGame()){
            x.rows.clear();x.filtered.clear();x.area=current;x.due=0;x.ready=false;
            x.roomsReady=false;x.baseline=nullptr;x.latest=nullptr;x.delta=nullptr;
            x.message.clear();x.selectedKey.clear();
            if(!game.IsInGame())return;
        }
        if(!force&&(x.freeze||GetTickCount64()<x.due))return;
        x.due=GetTickCount64()+1000;
        auto snap=game.GetSnapshot();
        if(current!=game.GetAreaChangeCounter()||!snap.Player.IsValid){
            x.rows.clear();x.filtered.clear();x.ready=false;return;
        }
        x.ready=false;x.rows.clear();x.areaName=snap.CurrentAreaName;x.areaHash=snap.CurrentAreaHash;
        PluginSDK::HeightGridHandle heights;
        if(force){
            const auto grid=ctx()->Terrain.GetWalkableGrid();
            heights=ctx()->Terrain.GetHeightGrid();
            x.context=Json{{"player",{{"grid_x",snap.Player.GridPositionX},{"grid_y",snap.Player.GridPositionY},
                {"terrain_height",snap.Player.TerrainHeight}}},
                {"walkable_grid",{{"valid",grid.Valid()},{"width",grid.Width()},{"height",grid.Height()},
                    {"cells",int64_t(grid.Width())*grid.Height()},{"bytes",grid.SizeBytes()},{"cell_limit",RadarPath::MaxCells}}},
                {"height_grid",{{"valid",heights.Valid()},{"width",heights.Width()},{"height",heights.Height()}}},
                {"pathing",{{"mode",opts.walk?"walkable":"direct"},{"status","not_run_in_current_area"}}}};
            if(!pathReport.is_null()&&pathReportArea==current){
                x.context["pathing"]["last_scan"]=pathReport;
                x.context["pathing"]["last_scan_age_ms"]=GetTickCount64()-pathReportTick;
                x.context["pathing"]["status"]="last_scan_available";
            }
        }
        auto finish=[&](ExplorerRow r){
            r.position=std::isfinite(r.x)&&std::isfinite(r.y);
            r.distance=r.position?std::hypot(r.x-snap.Player.GridPositionX,r.y-snap.Player.GridPositionY):0.f;
            r.position=r.position&&std::isfinite(r.distance);
            r.search=lower(r.name+" "+r.path+" "+r.tgt+" "+r.subtype+" "+r.components+
                (r.source==0?std::string(" ")+typeText(r.type):""));
            r.data["source"]=sourceText(r.source);r.data["path"]=r.path;
            r.data["grid_x"]=r.position?Json(r.x):Json(nullptr);
            r.data["grid_y"]=r.position?Json(r.y):Json(nullptr);
            if(force&&r.source!=0){
                r.data["terrain_height"]=nullptr;
                if(heights.Valid()&&r.position&&r.x>=0&&r.y>=0&&r.x<heights.Width()&&r.y<heights.Height()){
                    const float z=heights.Data()[size_t(int(r.y))*size_t(heights.Width())+size_t(int(r.x))];
                    if(std::isfinite(z))r.data["terrain_height"]=z;
                }
            }
            x.rows.push_back(std::move(r));
        };
        std::map<std::string,unsigned> occurrences;
        for(const auto& e:snap.Entities){
            if(e.Id==snap.Player.Id)continue;
            ExplorerRow r;r.id=e.Id;r.type=int(e.EntityType);r.x=e.GridPositionX;r.y=e.GridPositionY;
            r.valid=e.IsValid;r.sleeping=e.IsSleeping;r.opened=e.IsChestOpened;
            r.path=utf(e.Path);r.tgt=e.TgtPath;r.name=r.path.substr(r.path.find_last_of("/\\")+1);
            if(r.name.empty())r.name=typeText(r.type);
            r.subtype=subText(e.EntitySubtype);r.components=componentNames(e);
            auto key="entity:"+std::to_string(e.Id)+":"+r.path;
            r.key=key+":"+std::to_string(occurrences[key]++);
            r.data=Json{{"id",r.id},{"type",r.type},{"type_name",typeText(r.type)},
                {"subtype",r.subtype},{"state",int(e.EntityState)},{"zone",int(e.Zone)},
                {"valid",r.valid},{"sleeping",r.sleeping},{"chest_opened",r.opened},
                {"tgt_path",r.tgt},{"components",r.components},{"category",category(e)}};
            if(force){
                r.data["terrain_height"]=e.TerrainHeight;
                r.data["current_hp"]=e.Components.Life&&e.IsValid?Json(e.CurrentHP):Json(nullptr);
                r.data["max_hp"]=e.Components.Life&&e.IsValid?Json(e.MaxHP):Json(nullptr);
            }
            if(force&&e.IsValid&&e.Components.Chest){
                auto chest=ctx()->Components.ReadChest(e.Components.Chest);
                r.data["chest_component"]=Json{{"valid",chest.Valid}};
                if(chest.Valid)r.data["chest_component"].update(Json{{"opened",chest.IsOpened},{"label_visible",chest.IsLabelVisible}});
            }
            if(force&&e.IsValid&&e.Components.Targetable){
                const auto target=ctx()->Components.ReadTargetable(e.Components.Targetable);
                r.data["targetable_component"]=Json{{"valid",target.Valid}};
                if(target.Valid)r.data["targetable_component"].update(Json{{"targetable",target.IsTargetable},{"highlightable",target.IsHighlightable},
                    {"targeted_by_player",target.IsTargetedByPlayer},{"hidden",target.HiddenFromPlayer},
                    {"meets_quest_state",target.MeetsQuestState},{"meets_item_requirements",target.MeetsItemRequirements}});
            }
            // Explicit captures include component state for future mechanic-specific diagnosis.
            if(force&&e.IsValid&&e.Components.Shrine){
                const auto shrine=ctx()->Components.ReadShrine(e.Components.Shrine);
                r.data["shrine_component"]=Json{{"valid",shrine.Valid}};
                if(shrine.Valid)r.data["shrine_component"]["used"]=shrine.IsUsed;
            }
            if(force&&e.IsValid&&e.Components.StateMachine){
                const auto state=ctx()->Components.ReadStateMachine(e.Components.StateMachine);
                r.data["state_machine"]=Json{{"valid",state.Valid}};
                if(state.Valid){
                    Json values=Json::object();
                    constexpr int captureLimit=256;
                    for(int i=0;i<std::clamp(state.StatesCount,0,captureLimit);++i){
                        uint64_t value=0;
                        if(ctx()->Sekhema.GetStateMachineValue(e.Components.StateMachine,i,value))
                            values[std::to_string(i)]=value;
                    }
                    r.data["state_machine"].update(Json{{"count",state.StatesCount},{"truncated",state.StatesCount>captureLimit},{"values",std::move(values)}});
                }
            }
            finish(std::move(r));
        }
        ctx()->Terrain.EnumerateTgtLocations([&](const PluginSDK::TgtLocation& t){
            ExplorerRow r;r.source=1;r.path=t.Path;r.name=t.Path.substr(t.Path.find_last_of("/\\")+1);
            // Tile-centre estimate; SDK raw X/Y fields are preserved separately.
            r.x=float(t.TileX)*23.f+11.5f;r.y=float(t.TileY)*23.f+11.5f;
            auto key="tgt:"+t.Path+":"+std::to_string(t.TileX)+":"+std::to_string(t.TileY);
            r.key=key+":"+std::to_string(occurrences[key]++);
            r.data=Json{{"tile_x",t.TileX},{"tile_y",t.TileY},{"raw_x",t.X},{"raw_y",t.Y},{"approximate_position",true}};
            finish(std::move(r));return true;
        });
        auto rooms=ctx()->Terrain.GetAreaRooms();
        x.roomsSupported=rooms.Supported;x.roomsReady=rooms.Ready;
        for(const auto& t:rooms.Rooms){
            ExplorerRow r;r.source=2;r.path=t.Name;r.name=t.Name.substr(t.Name.find_last_of("/\\")+1);
            r.x=t.GridX;r.y=t.GridY;r.key="room:"+std::to_string(t.GraphIndex)+":"+std::to_string(t.RoomIndex);
            r.data=Json{{"graph_index",t.GraphIndex},{"room_index",t.RoomIndex},{"min_tile_x",t.MinTileX},
                {"min_tile_y",t.MinTileY},{"max_tile_x",t.MaxTileX},{"max_tile_y",t.MaxTileY},{"approximate_position",true}};
            finish(std::move(r));
        }
        if(current!=game.GetAreaChangeCounter()||!game.IsInGame()){
            x.rows.clear();x.filtered.clear();return;
        }
        std::sort(x.rows.begin(),x.rows.end(),[](const ExplorerRow& a,const ExplorerRow& b){
            if(a.position!=b.position)return a.position;
            return a.distance==b.distance?a.key<b.key:a.distance<b.distance;
        });
        x.ready=true;filterExplorer();
    }
    Json captureExplorer(){
        Json records=Json::object();
        for(const auto& r:explorer.rows)records[r.key]=r.data;
        return Json{{"schema",2},{"context",explorer.context},{"area",explorer.areaName},{"area_counter",explorer.area},{"area_hash",explorer.areaHash},
            {"wide_scan_requested",wideScanEffective},{"wide_scan_manual",opts.wideScan},{"wide_scan_auto",autoWideScan()},{"wide_scan_supported",ctx()->Overlay.HasEntityScanFlags()},
            {"rooms_supported",explorer.roomsSupported},{"rooms_ready",explorer.roomsReady},{"records",std::move(records)}};
    }
    static Json compareExplorer(const Json& before,const Json& after){
        Json added=Json::object(),removed=Json::object(),changed=Json::object();
        const auto& a=before.at("records");const auto& b=after.at("records");
        for(auto it=b.begin();it!=b.end();++it){
            if(!a.contains(it.key()))added[it.key()]=it.value();
            else if(a.at(it.key())!=it.value())changed[it.key()]=Json{{"before",a.at(it.key())},{"after",it.value()}};
        }
        for(auto it=a.begin();it!=a.end();++it)if(!b.contains(it.key()))removed[it.key()]=it.value();
        return Json{{"added",std::move(added)},{"removed",std::move(removed)},{"changed",std::move(changed)}};
    }
    void exportExplorer(){
        auto& x=explorer;
        try{
            auto dir=home/"diagnostics";fs::create_directories(dir);
            SYSTEMTIME now{};GetLocalTime(&now);
            char filename[100]{};
            snprintf(filename,sizeof filename,"data-%04u%02u%02u-%02u%02u%02u-%03u.json",
                unsigned(now.wYear),unsigned(now.wMonth),unsigned(now.wDay),unsigned(now.wHour),
                unsigned(now.wMinute),unsigned(now.wSecond),unsigned(now.wMilliseconds));
            auto path=dir/filename;
            Json doc={{"baseline",x.baseline},{"current",x.latest},{"diff",x.delta}};
            std::ofstream out(path);out<<doc.dump(2,' ',false,Json::error_handler_t::replace);out.close();
            if(!out)throw 1;
            x.message="Export: "+utf(path.wstring());
        }catch(...){x.message="JSON export failed.";}
    }
    void addExplorerTarget(const ExplorerRow& r,int source){
        auto& path=source==3?r.tgt:r.path;
        if(path.empty()||path.size()>=sizeof(pattern)){
            explorer.message="Cannot use an empty or oversized resource path.";return;
        }
        for(const auto& s:opts.items)
            if(s.source==source&&!s.byName&&s.exact&&RadarTargets::matches(s,path)){
                explorer.message="Already in Custom: "+s.name;return;
            }
        clearDraft();
        draft.name=r.name.size()<sizeof(title)&&!r.name.empty()?r.name:"Target "+std::to_string(r.id);
        draft.match=path;draft.exact=true;draft.overview=true;draft.source=source;
        draft.x=1;draft.y=58;draft.sourceType=r.type;
        snprintf(title,sizeof title,"%s",draft.name.c_str());
        snprintf(pattern,sizeof pattern,"%s",path.c_str());
        focusCustom=true;scrollDraft=true;
        explorer.message.clear();
    }
    void explorerDiagnostics(){
        auto& x=explorer;
        section("Diagnostics");
        ImGui::TextDisabled("Capture all data sources before and after a target interaction.");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Capture a baseline before approaching a target, then compare before/after opening it. All data sources are captured irrespective of display filters.");
        ImGui::Text("Area rooms: %s",!x.roomsSupported?"Unsupported":x.roomsReady?"Ready":"Not ready");
        ImGui::Text("Wide scan: %s",wideScanEffective?(autoWideScan()?"Automatic (Supply Chests)":"Manual"):"Off");
        int counts[3]{},invalid=0,sleeping=0,unknown=0;
        for(const auto& r:x.rows){++counts[r.source];if(r.source==0){invalid+=!r.valid;sleeping+=r.sleeping;unknown+=r.type==int(T::Unidentified);}}
        ImGui::Text("Entities: %d | Invalid: %d | Sleeping: %d | Unidentified: %d",counts[0],invalid,sleeping,unknown);
        ImGui::Text("TGT locations: %d | Area rooms: %d",counts[1],counts[2]);
        if(ImGui::Button("Capture baseline")){
            refreshExplorer(true);
            if(x.ready){x.baseline=captureExplorer();x.latest=x.baseline;x.delta=nullptr;x.message="Baseline captured.";}
            else x.message="No current area data.";
        }
        ImGui::SameLine();
        if(ImGui::Button("Capture / compare")){
            refreshExplorer(true);
            if(x.ready){x.latest=captureExplorer();x.delta=x.baseline.is_null()?Json(nullptr):compareExplorer(x.baseline,x.latest);x.message="Current snapshot captured.";}
            else x.message="No current area data.";
        }
        ImGui::SameLine();ImGui::BeginDisabled(x.latest.is_null());
        if(ImGui::Button("Export JSON"))exportExplorer();
        ImGui::EndDisabled();
        if(!x.delta.is_null()){
            ImGui::Text("Added: %d | Removed: %d | Changed: %d",
                int(x.delta["added"].size()),int(x.delta["removed"].size()),int(x.delta["changed"].size()));
            for(const auto* name:{"added","removed","changed"}){
                if(ImGui::TreeNode(name)){
                    const auto& list=x.delta[name];int shown=0;
                    for(auto it=list.begin();it!=list.end()&&shown<200;++it,++shown){
                        ImGui::PushID(it.key().c_str());
                        if(ImGui::TreeNode("##record","%s",it.key().c_str())){
                            auto details=it.value().dump(2,' ',false,Json::error_handler_t::replace);
                            ImGui::TextUnformatted(details.c_str());ImGui::TreePop();
                        }
                        ImGui::PopID();
                    }
                    if(list.size()>200)ImGui::TextDisabled("Full list in JSON export.");
                    ImGui::TreePop();
                }
            }
        }
    }
    void entityExplorer(){
        auto& x=explorer;
        if(ImGui::Checkbox("Request wider / sleeping entity scan",&opts.wideScan)){
            applyWideScan();dirty=true;x.due=0;
        }
        ImGui::SameLine();ImGui::TextDisabled("(?)");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Wider scan may increase CPU use. Wait for the next host update. Wide scan is also requested automatically for Supply Chest completion.");
        ImGui::Checkbox("Pause",&x.freeze);ImGui::SameLine();
        bool force=ImGui::Button("Refresh");
        ImGui::SameLine();ImGui::TextColored(x.freeze?ImVec4(1,.75f,.25f,1):ImVec4(.4f,.8f,.5f,1),"%s",x.freeze?"Paused":"Live (1 s)");
        refreshExplorer(force);
        ImGui::SameLine();if(x.ready)ImGui::Text("Area: %s",x.areaName.c_str());
        else ImGui::TextDisabled("Waiting for current area data.");
        if(autoWideScan()){ImGui::SameLine();ImGui::TextDisabled("Auto wide scan");}
        ImGui::Separator();
        if(!ImGui::BeginTabBar("Data sources"))return;
        const char* tabs[]={"Entities","TGT Locations","Area Rooms","Diagnostics"};
        for(int source=0;source<4;++source){
            if(!ImGui::BeginTabItem(tabs[source]))continue;
            if(source==3){explorerDiagnostics();}
            else{
                if(x.source!=source){x.source=source;filterExplorer();}
                auto before=std::string(x.search);searchBar("data","Search name, resource path, type or component...",x.search,sizeof x.search);bool changed=before!=x.search;
                if(source==0){
                    ImGui::TextUnformatted("Type");ImGui::SameLine();ImGui::SetNextItemWidth(140);
                    if(ImGui::BeginCombo("##type",x.type<0?"All":typeText(x.type))){
                        for(int i=-1;i<=int(T::AzmeriWisp);++i)
                            if(ImGui::Selectable(i<0?"All":typeText(i),i==x.type)){x.type=i;changed=true;}
                        ImGui::EndCombo();
                    }
                    sameIf(100);changed|=ImGui::Checkbox("Invalid",&x.includeInvalid);
                    sameIf(100);changed|=ImGui::Checkbox("Sleeping",&x.includeSleeping);
                    sameIf(130);changed|=ImGui::Checkbox("Unidentified",&x.includeUnknown);
                }else if(source==1)ImGui::TextWrapped("Tile-centre distances are estimates. Raw SDK coordinates are in the export.");
                else ImGui::TextWrapped(!x.roomsSupported?"Room API not supported.":!x.roomsReady?"Room data not ready.":"Room-centre distances are estimates.");
                if(ImGui::Button(x.reverse?"Farthest first":"Nearest first")){x.reverse=!x.reverse;changed=true;}
                if(changed)filterExplorer();
                ImGui::SameLine();ImGui::Text("%d results",int(x.filtered.size()));
                const auto flags=ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollY|ImGuiTableFlags_ScrollX|
                    ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_NoSavedSettings;
                const int cols=source==0?4:3;
                ImGui::PushID(source);
                if(ImGui::BeginTable("Live data",cols,flags,{0,ImGui::GetTextLineHeightWithSpacing()*18})){
                    ImGui::TableSetupColumn("Distance",0,opts.explorerWidths[0]);
                    ImGui::TableSetupColumn("Name / Resource path",0,opts.explorerWidths[source==0?2:source==1?3:6]);
                    if(source==0)ImGui::TableSetupColumn("Type / Flags",0,opts.explorerWidths[4]);
                    ImGui::TableSetupColumn("Actions",0,opts.explorerWidths[1]);
                    ImGui::TableSetupScrollFreeze(1,1);ImGui::TableHeadersRow();
                    auto* t=ImGui::GetCurrentTable();
                    const int mapping[]={0,source==0?2:source==1?3:6,source==0?4:1,1};
                    for(int i=0;i<cols;i++){
                        if(t->Columns[i].WidthRequest>0){
                            float next=std::clamp(t->Columns[i].WidthRequest,60.f,2400.f);
                            if(std::abs(next-opts.explorerWidths[mapping[i]])>.5f){opts.explorerWidths[mapping[i]]=next;dirty=true;}
                        }
                    }
                    ImGuiListClipper clip;clip.Begin(int(x.filtered.size()));
                    while(clip.Step())for(int n=clip.DisplayStart;n<clip.DisplayEnd;++n){
                        const auto& r=x.rows[x.filtered[n]];
                        ImGui::PushID(r.key.c_str());ImGui::TableNextRow(ImGuiTableRowFlags_None,2*ImGui::GetFrameHeightWithSpacing()+2*ImGui::GetStyle().CellPadding.y);ImGui::TableNextColumn();
                        if(r.position)ImGui::Text("%.1f",r.distance);else ImGui::TextUnformatted("-");
                        ImGui::TableNextColumn();
                        if(ImGui::Selectable((r.name+"###row").c_str(),x.selectedKey==r.key))x.selectedKey=x.selectedKey==r.key?"":r.key;
                        ImGui::TextDisabled("%s",r.path.c_str());if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",r.path.c_str());
                        if(source==0){
                            ImGui::TableNextColumn();ImGui::TextUnformatted(typeText(r.type));
                            ImGui::TextUnformatted((std::string(r.valid?"Valid":"Invalid")+(r.sleeping?" | Sleeping":"")+(r.opened?" | Opened":"")).c_str());
                        }
                        ImGui::TableNextColumn();ImGui::BeginDisabled(r.path.empty());
                        if(ImGui::Button("Copy")){ImGui::SetClipboardText(r.path.c_str());x.message="Path copied";}
                        ImGui::SameLine();if(ImGui::Button("+ Add"))addExplorerTarget(r,source);
                        ImGui::EndDisabled();
                        if(source==0&&!r.tgt.empty()){if(ImGui::Button("+ TGT"))addExplorerTarget(r,3);}
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                ImGui::PopID();
                for(int index:x.filtered){
                    const auto& r=x.rows[index];if(r.key!=x.selectedKey)continue;
                    section("Entity details");
                    ImGui::TextUnformatted(r.name.c_str());
                    ImGui::TextWrapped("Resource path: %s",r.path.c_str());
                    if(source==0){
                        ImGui::TextWrapped("Type / subtype: %s / %s",typeText(r.type),r.subtype.c_str());
                        ImGui::TextWrapped("Components: %s",r.components.c_str());
                        ImGui::TextWrapped("Entity TGT path: %s",r.tgt.c_str());
                    }
                    ImGui::BeginDisabled(r.path.empty());
                    if(ImGui::Button("Copy path")){ImGui::SetClipboardText(r.path.c_str());x.message="Path copied";}
                    ImGui::SameLine();if(ImGui::Button("Add target"))addExplorerTarget(r,source);
                    ImGui::EndDisabled();
                    if(source==0&&!r.tgt.empty()){ImGui::SameLine();if(ImGui::Button("+ TGT"))addExplorerTarget(r,3);}
                    ImGui::SameLine();if(ImGui::Button("Close"))x.selectedKey.clear();
                    break;
                }

            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
        if(!x.message.empty())ImGui::TextWrapped("%s",x.message.c_str());
    }

