    Options opts;
    std::mutex guard;
    std::map<std::string,ComPtr<ID3D11ShaderResourceView>> textures;
    fs::path home;
    std::string notice;
    char query[96]{},title[96]{},pattern[4096]{};
    Style draft;
    int edit=-1,bulk=30;
    bool dirty=false,loaded=false;
    SettingsFile extendedFile;
    RadarTargets::Storage targetFiles;
    void save(){
        if(!loaded)return;
        try{
            RadarTargets::normalizeOrder(opts);
            targetFiles.save(opts);
            if(!extendedFile.Save(RadarTargets::general(opts).dump(2)))throw std::runtime_error("Cannot save config/extended.json");
            dirty=false;
        }catch(const std::exception& e){notice=e.what();}
    }
    void defaultOptions(){
        opts=Options{};
        auto src=Json::parse(std::ifstream(home/"assets/icons.json"));
        for(auto& [group,items]:src.items())for(auto& [name,val]:items.items()){
            Style s;s.group=group;s.name=name;
            if(name=="-1")s.name=group=="POIMonsters"?"POI Monster":"Other Important";
            s.x=val.at("CX");s.y=val.at("CY");s.size=val.at("Scale").get<int>();
            s.visible=s.size>0;if(!s.size)s.size=16;
            if(name=="Rare Monster"){s.color={.25f,.61f,1};s.width=4;}
            s.path=name=="Rare Monster"||name=="Shrine";
            opts.items.push_back(s);
        }
        Style t;t.name="Transition";t.group="OtherImportantObjects";t.x=0;t.y=2;opts.items.push_back(t);
    }
    void normalizeOptions(){
        opts.limit=std::clamp(opts.limit,1,4096);
        for(auto& s:opts.items){
            s.source=std::clamp(s.source,0,3);if(s.source!=0)s.byName=false;
            s.size=std::clamp(s.size,1,128);s.width=std::clamp(s.width,1,10);
            s.x=std::clamp(s.x,0,13);s.y=std::clamp(s.y,0,76);
            if(s.file.find_first_of("/\\:")!=std::string::npos||s.file=="..")s.file.clear();
        }
        if(!opts.supplyPresetAdded){
            // Adopt existing room rules without changing their icon, category or path settings.
            bool existing=std::any_of(opts.items.begin(),opts.items.end(),[](const Style& s){
                if(s.source!=2||s.exact||s.match.empty())return false;
                return RadarTargets::matches(s,"metadata/terrain/gallows/leagues/conquerors/encounters/act_1/act_1_genericsupplies/act1_supplies_01.arm")&&
                       RadarTargets::matches(s,"metadata/terrain/gallows/leagues/conquerors/encounters/act_4/act_4_genericsupplies/act4_supplies_precursor_01.arm");
            });
            if(!existing){
                Style s;s.name="Supply Chest";s.group="League Mechanics";s.match="GenericSupplies/";
                s.source=2;s.path=true;s.x=1;s.y=58;opts.items.push_back(s);
            }
            opts.supplyPresetAdded=true;dirty=true;
        }
        initializeGroups();
    }
    void load(){
        home=DirectoryPath();opts=Options{};loaded=false;dirty=false;notice.clear();
        try{
            const auto state=extendedFile.Load(home/"config/extended.json",
                [this](const std::string& text){
                    try{
                        const auto json=Json::parse(text);
                        if(!json.is_object()||
                           (json.value("targetStorage",0)!=1&&(!json.contains("items")||!json.at("items").is_array())))return false;
                        opts=json.get<Options>();
                        return true;
                    }catch(...){return false;}
                }, [this]{
                    defaultOptions();normalizeOptions();
                    return RadarTargets::general(opts).dump(2);
                });
            const bool migrated=opts.targetStorage==1;
            const bool hasFiles=targetFiles.open(home,opts);
            if(!hasFiles){
                if(migrated)throw std::runtime_error("Target directory is empty. Restore targets from backup before restarting.");
                if(state==SettingsFile::State::Missing)defaultOptions();
            }
            normalizeOptions();
            if(!migrated&&state==SettingsFile::State::Loaded)targetFiles.backupLegacy();
            if(const auto problem=extendedFile.TakeProblem();!problem.empty()){
                notice=problem;
                ctx()->Log.Warn(("[Radar extended] "+problem).c_str());
            }
            loaded=true;
            // Publish the category files before replacing the old combined configuration.
            save();
        }catch(const std::exception& e){notice=std::string("Cannot load Radar targets: ")+e.what();loaded=false;}
    }
    ImTextureID image(const Style& s){
        if(!ctx()->D3DDevice)return 0;
        auto& key=s.file;
        if(!textures.count(key))textures[key]=loadTexture(ctx()->D3DDevice,key.empty()?home/"assets/icons.png":home/"assets/custom"/fs::path(std::u8string(key.begin(),key.end())));
        return reinterpret_cast<ImTextureID>(textures[key].Get());
    }
    static ImVec2 uv(const Style& s,int corner=0){
        return s.file.empty()?ImVec2((s.x+corner)/14.f,(s.y+corner)/77.f):ImVec2(float(corner),float(corner));
    }
    void selector(Style& s){
        auto id=image(s);
        if(id?ImGui::ImageButton("select",id,{23,23},uv(s),uv(s,1)):ImGui::Button("Icon"))ImGui::OpenPopup("picker");
        if(ImGui::BeginPopup("picker")){
            std::error_code ec;
            for(fs::directory_iterator it(home/"assets/custom",ec),end;!ec&&it!=end;it.increment(ec)){
                Style local;local.file=utf(it->path().filename().wstring());
                if(auto tex=image(local)){
                    ImGui::Image(tex,{22,22});ImGui::SameLine();
                    if(ImGui::Selectable(local.file.c_str())){s.file=local.file;dirty=true;}
                }
            }
            // Keep the 14 atlas columns at normal widths. Only the visual
            // wrapping changes on narrow screens, never the texture coordinates.
            const auto& style=ImGui::GetStyle();
            const float pad=std::max(1.f,std::floor(ImGui::GetFontSize()*.20f));
            constexpr float gap=2.f;
            const float side=22.f+2*pad;
            const auto screen=ImGui::GetMainViewport()->WorkSize;
            const float width=std::min(std::max(510.f,14*side+13*gap+style.ScrollbarSize+2),
                                       std::max(side+style.ScrollbarSize+2,screen.x-80.f));
            const int rows=std::clamp(int((screen.y-120.f)/(side+gap)),1,10);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(pad,pad));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(gap,gap));
            if(ImGui::BeginChild("atlas",{width,rows*(side+gap)-gap},ImGuiChildFlags_None,
                                 ImGuiWindowFlags_AlwaysVerticalScrollbar)){
                const float available=ImGui::GetContentRegionAvail().x;
                const int columns=std::clamp(int((available+gap)/(side+gap)),1,14);
                Style cell;auto atlas=image(cell);
                if(atlas)for(int j=0;j<1078;++j){
                    if(j%columns)ImGui::SameLine(0,gap);
                    cell.x=j%14;cell.y=j/14;ImGui::PushID(j);
                    if(ImGui::ImageButton("i",atlas,{22,22},uv(cell),uv(cell,1))){
                        s.file.clear();s.x=cell.x;s.y=cell.y;dirty=true;ImGui::CloseCurrentPopup();}
                    ImGui::PopID();
                }
            }ImGui::EndChild();
            ImGui::PopStyleVar(2);ImGui::EndPopup();
        }
    }
    void importIcon(){
        wchar_t file[4096]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.lpstrFile=file;dialog.nMaxFile=4096;
        dialog.lpstrFilter=L"Images\0*.png;*.jpg;*.jpeg;*.webp\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
        if(!GetOpenFileNameW(&dialog))return;
        try{
            fs::path p(file);auto dir=home/"assets/custom";fs::create_directories(dir);
            if(fs::file_size(p)>2097152)throw 1;
            auto view=loadTexture(ctx()->D3DDevice,p);if(!view)throw 1;
            auto dest=dir/p.filename();if(!fs::exists(dest)||!fs::equivalent(p,dest))fs::copy_file(p,dest);
            draft.file=utf(p.filename().wstring());textures[draft.file]=view;notice="Icon imported";
        }catch(...){notice="Import failed. Check filename, Windows image codec and 2 MB limit.";}
    }
    void toggle(const char* label,bool& b){dirty|=ImGui::Checkbox(label,&b);}
    void overview(){
        ImGui::InputTextWithHint("##filter","Search icons",query,sizeof query);
        ImGui::SetNextItemWidth(90);ImGui::InputInt("Set all size",&bulk);ImGui::SameLine();
        if(ImGui::Button("Apply")){for(auto& s:opts.items)if(s.overview)s.size=std::clamp(bulk,1,128);dirty=true;}
        for(const auto& group:opts.groupOrder){
            const auto ids=RadarTargets::members(opts,group);
            if(std::none_of(ids.begin(),ids.end(),[&](size_t i){return opts.items[i].overview;}))continue;
            const std::string label=opts.groups.at(group)+"###overview_"+group;
            if(!ImGui::CollapsingHeader(label.c_str(),ImGuiTreeNodeFlags_DefaultOpen))continue;
            ImGui::PushID(group.c_str());
            // All categories use the same fixed proportions, independent of their contents.
            if(ImGui::BeginTable("items",5,ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingStretchSame|ImGuiTableFlags_NoSavedSettings)){
                ImGui::TableSetupColumn("Name",ImGuiTableColumnFlags_WidthStretch,3.8f);
                ImGui::TableSetupColumn("Icon",ImGuiTableColumnFlags_WidthStretch,1.f);
                ImGui::TableSetupColumn("Size (px)",ImGuiTableColumnFlags_WidthStretch,2.f);
                ImGui::TableSetupColumn("Visible",ImGuiTableColumnFlags_WidthStretch,1.3f);
                ImGui::TableSetupColumn("Pathing",ImGuiTableColumnFlags_WidthStretch,1.3f);
                ImGui::TableHeadersRow();
                for(size_t i:ids){
                    auto& s=opts.items[i];
                    if(!s.overview||lower(s.name).find(lower(query))==std::string::npos)continue;
                    const float frame=ImGui::GetFrameHeight();
                    const float button=23.f+2*ImGui::GetStyle().FramePadding.y;
                    const float height=std::max(frame,button);
                    ImGui::TableNextRow(ImGuiTableRowFlags_None,height+2*ImGui::GetStyle().CellPadding.y);
                    auto column=[height](float itemHeight){
                        ImGui::TableNextColumn();
                        ImGui::SetCursorPosY(ImGui::GetCursorPosY()+std::floor((height-itemHeight)*.5f));
                    };
                    ImGui::PushID(&s);
                    column(ImGui::GetTextLineHeight());ImGui::TextUnformatted(s.name.c_str());
                    column(button);selector(s);
                    column(frame);ImGui::SetNextItemWidth(std::min(115.f,ImGui::GetContentRegionAvail().x));
                    dirty|=ImGui::SliderInt("##size",&s.size,1,128,"%d",ImGuiSliderFlags_AlwaysClamp);
                    column(frame);toggle("##visible",s.visible);column(frame);
                    if(s.originalName!="Self"||!s.match.empty())toggle("##path",s.path);ImGui::PopID();
                }ImGui::EndTable();
            }ImGui::PopID();
        }
    }
    void clearDraft(){draft=Style{};draft.overview=false;title[0]=pattern[0]=0;edit=-1;}
    void custom(){
        groupManager();
        if(!ImGui::CollapsingHeader("Custom Targets",ImGuiTreeNodeFlags_DefaultOpen))return;
        if(ImGui::Button("Import icon"))importIcon();ImGui::SameLine();selector(draft);
        ImGui::InputText("Target name",title,sizeof title);ImGui::InputTextWithHint("Match","Metadata/path;Metadata/other",pattern,sizeof pattern);
        ImGui::TextDisabled("Separate alternatives with ; (OR).");
        const char* sources[]={"Entity metadata / name","TGT Locations (tile centre)","Area Rooms (room centre)","Entity TGT path"};
        if(ImGui::Combo("Source",&draft.source,sources,4)&&draft.source!=0)draft.byName=false;
        ImGui::BeginDisabled(draft.source!=0);
        ImGui::Checkbox("Name (player name or metadata basename)",&draft.byName);
        ImGui::EndDisabled();
        if(draft.source==1||draft.source==2)ImGui::TextWrapped("Approximate static target. Chest opening state is not known.");
        ImGui::Checkbox("Exact match",&draft.exact);ImGui::SameLine();ImGui::Checkbox("add to overview",&draft.overview);
        ImGui::Checkbox("Visible",&draft.visible);ImGui::SameLine();ImGui::Checkbox("Pathing",&draft.path);
        ImGui::SliderInt("Size",&draft.size,1,128,"%d",ImGuiSliderFlags_AlwaysClamp);
        if(ImGui::Button(edit<0?"Add target":"Save target")&&title[0]&&!RadarTargets::terms(pattern).empty()){
            draft.name=title;draft.match=pattern;if(edit<0)draft.group="Custom Icons";
            if(edit<0)opts.items.push_back(draft);else {draft.displayOrder=opts.items[edit].displayOrder;opts.items[edit]=draft;}
            RadarTargets::normalizeOrder(opts);
            clearDraft();dirty=true;
        }ImGui::SameLine();if(ImGui::Button("Cancel"))clearDraft();
        for(const auto& group:opts.groupOrder)for(size_t i:RadarTargets::members(opts,group)){
            auto& s=opts.items[i];if(s.match.empty())continue;
            ImGui::PushID(int(i));ImGui::Separator();ImGui::Text("%s  |  %s  |  %s",s.name.c_str(),sourceText(s.source),s.match.c_str());
            toggle("add to overview",s.overview);ImGui::SameLine();toggle("Visible",s.visible);ImGui::SameLine();toggle("Pathing",s.path);
            ImGui::SameLine();if(ImGui::Button("Edit")){
                edit=i;draft=s;snprintf(title,sizeof title,"%s",s.name.c_str());snprintf(pattern,sizeof pattern,"%s",s.match.c_str());}
            ImGui::SameLine();bool del=ImGui::Button("Delete");ImGui::PopID();
            if(del){opts.items.erase(opts.items.begin()+i);clearDraft();RadarTargets::normalizeOrder(opts);dirty=true;return;}
        }
    }
    void pathing(){
        bool nearOnly=!opts.all;
        if(ImGui::Checkbox("nearest",&nearOnly)){opts.all=false;dirty=true;}ImGui::SameLine();
        bool all=opts.all;if(ImGui::Checkbox("all",&all)){opts.all=true;dirty=true;}
        toggle("Use walkable terrain",opts.walk);
        if(ImGui::BeginCombo("Add path","Select entity")){
            for(const auto& group:opts.groupOrder)for(size_t i:RadarTargets::members(opts,group)){
                auto& s=opts.items[i];if(s.path||(s.originalName=="Self"&&s.match.empty()))continue;
                ImGui::PushID(&s);if(ImGui::Selectable(s.name.c_str())){dirty=true;s.path=true;}ImGui::PopID();}
            ImGui::EndCombo();
        }
        for(const auto& group:opts.groupOrder)for(size_t i:RadarTargets::members(opts,group)){
            auto& s=opts.items[i];if(!s.path)continue;
            ImGui::PushID(&s);ImGui::Separator();
            if(auto id=image(s)){ImGui::Image(id,{20,20},uv(s),uv(s,1));ImGui::SameLine();}
            ImGui::TextUnformatted(s.name.c_str());ImGui::SameLine();
            dirty|=ImGui::ColorEdit3("Line color",s.color.data(),ImGuiColorEditFlags_NoInputs);
            ImGui::SameLine();ImGui::SetNextItemWidth(145);
            dirty|=ImGui::SliderInt("Line width",&s.width,1,10,"%d px",ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();if(ImGui::Button("x")){s.path=false;dirty=true;}
            ImGui::PopID();
        }
    }

