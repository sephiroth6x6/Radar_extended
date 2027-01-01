    Options opts;
    std::mutex guard;
    std::map<std::string,ComPtr<ID3D11ShaderResourceView>> textures;
    fs::path home;
    std::string notice;
    char query[96]{},title[96]{},pattern[4096]{};
    Style draft;
    int edit=-1,overviewFilter=0;
    uint64_t pathSelection=0;
    bool focusCustom=false,scrollDraft=false;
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
            s.lineStyle=std::clamp(s.lineStyle,0,3);s.source=std::clamp(s.source,0,3);if(s.source!=0)s.byName=false;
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
                if(migrated&&!opts.emptyCategories)throw std::runtime_error("Target directory is empty. Restore targets from backup before restarting.");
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
    void selector(Style& s,bool persistent=true){
        auto id=image(s);
        if(id?ImGui::ImageButton("select",id,{23,23},uv(s),uv(s,1)):ImGui::Button("Icon"))ImGui::OpenPopup("picker");
        if(ImGui::BeginPopup("picker")){
            std::error_code ec;
            for(fs::directory_iterator it(home/"assets/custom",ec),end;!ec&&it!=end;it.increment(ec)){
                Style local;local.file=utf(it->path().filename().wstring());
                if(auto tex=image(local)){
                    ImGui::Image(tex,{22,22});ImGui::SameLine();
                    if(ImGui::Selectable(local.file.c_str())){s.file=local.file;if(persistent)dirty=true;}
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
                        s.file.clear();s.x=cell.x;s.y=cell.y;if(persistent)dirty=true;ImGui::CloseCurrentPopup();}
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
    void section(const char* label){ImGui::Spacing();ImGui::SeparatorText(label);}
    void sameIf(float needed){if(ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x-ImGui::GetItemRectMax().x>needed)ImGui::SameLine();}
    void searchBar(const char* id,const char* hint,char* text,size_t size,float reserve=0){
        ImGui::PushID(id);
        const float h=ImGui::GetFrameHeight(),avail=ImGui::GetContentRegionAvail().x-reserve;
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,4.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,1.f);
        auto pos=ImGui::GetCursorScreenPos();
        auto* dl=ImGui::GetWindowDrawList();
        const auto color=ImGui::GetColorU32(ImGuiCol_TextDisabled);
        ImGui::Dummy({h,h});dl->AddCircle({pos.x+h*.43f,pos.y+h*.42f},h*.22f,color,16,1.8f);
        dl->AddLine({pos.x+h*.57f,pos.y+h*.57f},{pos.x+h*.78f,pos.y+h*.78f},color,1.8f);
        ImGui::SameLine();ImGui::SetNextItemWidth(std::max(40.f,avail-h*2-2*ImGui::GetStyle().ItemSpacing.x));ImGui::InputTextWithHint("##search",hint,text,size);
        ImGui::SameLine();if(ImGui::Button("x",{h,0}))text[0]=0;
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Clear search");
        ImGui::PopStyleVar(2);ImGui::PopID();
    }
    void overview(){
        const float h=ImGui::GetFrameHeight(),spacing=ImGui::GetStyle().ItemSpacing.x;
        const bool inlineButtons=ImGui::GetContentRegionAvail().x>430;
        searchBar("overview","Search icons...",query,sizeof query,inlineButtons?140+3*spacing+2*h:0);
        if(inlineButtons)ImGui::SameLine();
        ImGui::SetNextItemWidth(140);
        const char* filters[]={"All","Visible","Pathing"};
        ImGui::Combo("##overviewFilter",&overviewFilter,filters,3);
        ImGui::SameLine();
        auto expandButton=[&](bool open){
            const auto p=ImGui::GetCursorScreenPos();
            if(ImGui::Button(open?"##expand":"##collapse",{h,h})){for(auto& g:opts.groupOrder)opts.overviewOpen[g]=open;dirty=true;}
            if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",open?"Expand all":"Collapse all");
            const auto color=ImGui::GetColorU32(ImGuiCol_Text);
            auto* dl=ImGui::GetWindowDrawList();
            for(float yy:{h*.33f,h*.58f}){
                const float y=p.y+yy,dy=open?h*.14f:-h*.14f;
                dl->AddLine({p.x+h*.28f,y},{p.x+h*.5f,y+dy},color,1.6f);
                dl->AddLine({p.x+h*.5f,y+dy},{p.x+h*.72f,y},color,1.6f);
            }
        };
        expandButton(true);ImGui::SameLine();expandButton(false);
        const char* names[]={"Name","Icon","Size (px)","Visible","Pathing"};
        const auto term=lower(query);
        bool anyMatches=false;
        for(const auto& group:opts.groupOrder){
            auto ids=RadarTargets::members(opts,group);
            ids.erase(std::remove_if(ids.begin(),ids.end(),[&](size_t i){const auto& s=opts.items[i];return !RadarTargets::overviewMatches(s,term,overviewFilter);}),ids.end());
            if(ids.empty())continue;
            anyMatches=true;
            const std::string label=opts.groups.at(group)+"###overview_"+group;
            const bool saved=opts.overviewOpen.count(group)?opts.overviewOpen.at(group):true;
            const bool filtering=!term.empty()||overviewFilter!=0;
            ImGui::SetNextItemOpen(filtering||saved,ImGuiCond_Always);
            const bool open=ImGui::CollapsingHeader(label.c_str());
            if(!filtering&&open!=saved){opts.overviewOpen[group]=open;dirty=true;}
            if(!open)continue;
            ImGui::PushID(group.c_str());
            // Fixed shared widths; native frame-independent header handles update the same model.
            const float total=std::accumulate(opts.columnWidths.begin(),opts.columnWidths.end(),0.f)+10*ImGui::GetStyle().CellPadding.x;
            const bool narrow=total>ImGui::GetContentRegionAvail().x;
            const auto flags=ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_NoSavedSettings|ImGuiTableFlags_NoKeepColumnsVisible|
                (narrow?ImGuiTableFlags_ScrollX:ImGuiTableFlags_NoHostExtendX);
            const float rowH=std::max(ImGui::GetFrameHeight(),23.f+2*ImGui::GetStyle().FramePadding.y)+2*ImGui::GetStyle().CellPadding.y;
            const float tableH=narrow?rowH*(ids.size()+1)+ImGui::GetStyle().ScrollbarSize+6:0;
            if(ImGui::BeginTable("items",5,flags,{narrow?0.f:total,tableH},narrow?total:0.f)){
                for(int col=0;col<5;col++)ImGui::TableSetupColumn(names[col],ImGuiTableColumnFlags_WidthFixed,opts.columnWidths[col]);
                // Do not let per-category internal state retain a stale width.
                auto* table=ImGui::GetCurrentTable();
                for(int col=0;col<5;col++)table->Columns[col].WidthRequest=opts.columnWidths[col];
                ImGui::TableNextRow(ImGuiTableRowFlags_Headers,ImGui::GetFrameHeight());
                for(int col=0;col<5;col++){
                    ImGui::TableSetColumnIndex(col);ImGui::TextUnformatted(names[col]);
                    if(!opts.lockColumns){
                        auto* t=ImGui::GetCurrentTable();
                        const float edge=t->Columns[col].MaxX;
                        const float y=ImGui::GetItemRectMin().y;
                        const auto after=ImGui::GetCursorScreenPos();
                        ImGui::SetCursorScreenPos({edge-7,y});
                        ImGui::PushID(col);
                        ImGui::InvisibleButton("##resize",{7,ImGui::GetTextLineHeight()});
                        if(ImGui::IsItemHovered()||ImGui::IsItemActive()){
                            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                            ImGui::GetWindowDrawList()->AddLine({edge-2,y},{edge-2,y+ImGui::GetTextLineHeight()},ImGui::GetColorU32(ImGuiCol_SeparatorActive),2);
                        }
                        float& w=opts.columnWidths[col];
                        if(ImGui::IsItemHovered()&&ImGui::IsMouseDoubleClicked(0)){
                            float fit=RadarTargets::defaultColumnWidths[col];
                            if(col==0){fit=ImGui::CalcTextSize("Name").x+18;for(auto& item:opts.items)if(item.overview)fit=std::max(fit,ImGui::CalcTextSize(item.name.c_str()).x+18);}
                            w=std::clamp(fit,RadarTargets::minColumnWidths[col],1200.f);dirty=true;
                        }else if(ImGui::IsItemActive()&&ImGui::IsMouseDragging(0)){
                            float next=std::clamp(w+ImGui::GetIO().MouseDelta.x,RadarTargets::minColumnWidths[col],1200.f);
                            if(next!=w){w=next;dirty=true;}
                        }
                        ImGui::PopID();ImGui::SetCursorScreenPos(after);
                    }
                }
                for(size_t i:ids){
                    auto& s=opts.items[i];
                    const float frame=ImGui::GetFrameHeight();
                    const float button=23.f+2*ImGui::GetStyle().FramePadding.y;
                    const float height=std::max(frame,button);
                    ImGui::TableNextRow(ImGuiTableRowFlags_None,height+2*ImGui::GetStyle().CellPadding.y);
                    auto column=[height](float itemHeight){ImGui::TableNextColumn();ImGui::SetCursorPosY(ImGui::GetCursorPosY()+std::floor((height-itemHeight)*.5f));};
                    ImGui::PushID(&s);
                    column(ImGui::GetTextLineHeight());ImGui::TextUnformatted(s.name.c_str());
                    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",s.name.c_str());
                    column(button);selector(s);
                    column(frame);ImGui::SetNextItemWidth(std::max(1.f,std::min(115.f,ImGui::GetContentRegionAvail().x)));
                    dirty|=ImGui::SliderInt("##size",&s.size,1,128,"%d",ImGuiSliderFlags_AlwaysClamp);
                    column(frame);toggle("##visible",s.visible);column(frame);
                    if(s.originalName!="Self"||!s.match.empty())toggle("##path",s.path);ImGui::PopID();
                }ImGui::EndTable();
            }ImGui::PopID();
        }
        if(!anyMatches)ImGui::TextDisabled("No matching icons.");
    }
    void clearDraft(){
        draft=Style{};draft.overview=false;title[0]=pattern[0]=0;edit=-1;
        draft.group=opts.groups.count(selectedGroup)?selectedGroup:opts.groupOrder.empty()?"":opts.groupOrder.front();
    }
    void beginEdit(size_t i,bool copy=false){
        if(i>=opts.items.size())return;
        if(opts.items[i].name.size()>=sizeof title||opts.items[i].match.size()>=sizeof pattern){notice="Target is too long to edit in this form.";return;}
        draft=copy?RadarTargets::duplicate(opts.items[i]):opts.items[i];edit=copy?-1:int(i);
        snprintf(title,sizeof title,"%s",draft.name.c_str());snprintf(pattern,sizeof pattern,"%s",draft.match.c_str());
        scrollDraft=true;
    }
    void custom(){
        groupManager();
        section(edit<0?"Add target":"Edit target");
        if(scrollDraft){ImGui::SetScrollHereY(0.15f);scrollDraft=false;}
        ImGui::BeginGroup();ImGui::TextUnformatted("Target name");
        ImGui::SetNextItemWidth(std::min(250.f,ImGui::GetContentRegionAvail().x));ImGui::InputText("##targetName",title,sizeof title);
        ImGui::EndGroup();sameIf(250);
        ImGui::BeginGroup();ImGui::TextUnformatted("Category");ImGui::SetNextItemWidth(std::min(240.f,ImGui::GetContentRegionAvail().x));
        const auto category=opts.groups.find(draft.group);
        if(ImGui::BeginCombo("##category",category==opts.groups.end()?"Select category":category->second.c_str())){
            for(auto& g:opts.groupOrder)if(ImGui::Selectable(opts.groups.at(g).c_str(),draft.group==g))draft.group=g;
            ImGui::EndCombo();
        }
        ImGui::EndGroup();
        ImGui::TextUnformatted("Metadata path / Match");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextMultiline("##match",pattern,sizeof pattern,{0,ImGui::GetTextLineHeightWithSpacing()*3});
        ImGui::TextDisabled("Separate alternatives with ; (OR).");
        const char* sources[]={"Entity metadata / name","TGT Locations (tile centre)","Area Rooms (room centre)","Entity TGT path"};
        ImGui::TextUnformatted("Source");ImGui::SetNextItemWidth(std::min(290.f,ImGui::GetContentRegionAvail().x));
        if(ImGui::Combo("##source",&draft.source,sources,4)&&draft.source!=0)draft.byName=false;
        if(draft.source==0)ImGui::Checkbox("Name (player name or metadata basename)",&draft.byName);
        if(draft.source==1||draft.source==2)ImGui::TextWrapped("Approximate static target. Chest opening state is not known.");
        ImGui::Checkbox("Exact match",&draft.exact);sameIf(140);ImGui::Checkbox("Add to overview",&draft.overview);
        sameIf(100);ImGui::Checkbox("Visible",&draft.visible);sameIf(90);
        ImGui::BeginDisabled(draft.originalName=="Self"&&RadarTargets::terms(pattern).empty());ImGui::Checkbox("Pathing",&draft.path);ImGui::EndDisabled();
        section("Icon Settings");
        selector(draft,false);ImGui::SameLine();if(ImGui::Button("Import icon"))importIcon();
        ImGui::SetNextItemWidth(160);ImGui::SliderInt("Size",&draft.size,1,128,"%d",ImGuiSliderFlags_AlwaysClamp);
        const bool valid=title[0]&&opts.groups.count(draft.group)&&(!RadarTargets::terms(pattern).empty()||(edit>=0&&!draft.originalName.empty()));
        ImGui::BeginDisabled(!valid);
        if(ImGui::Button(edit<0?"Add target":"Save changes")){
            draft.name=title;draft.match=RadarTargets::terms(pattern).empty()?std::string{}:std::string(pattern);
            if(RadarTargets::terms(draft.match).empty()&&draft.originalName=="Self")draft.path=false;
            if(edit<0){draft.id=0;draft.displayOrder=-1;opts.items.push_back(draft);}
            else {draft.displayOrder=opts.items[edit].group==draft.group?opts.items[edit].displayOrder:-1;opts.items[edit]=draft;}
            selectedGroup=draft.group;RadarTargets::normalizeOrder(opts);clearDraft();dirty=true;
        }
        ImGui::EndDisabled();ImGui::SameLine();if(ImGui::Button("Cancel"))clearDraft();
        if(edit>=0){
            ImGui::SameLine();if(ImGui::Button("Delete"))ImGui::OpenPopup("Delete target?");
            if(ImGui::BeginPopupModal("Delete target?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
                ImGui::Text("Delete %s?",opts.items[edit].name.c_str());
                if(ImGui::Button("Confirm delete")){opts.items.erase(opts.items.begin()+edit);clearDraft();RadarTargets::normalizeOrder(opts);dirty=true;ImGui::CloseCurrentPopup();}
                ImGui::SameLine();if(ImGui::Button("Cancel"))ImGui::CloseCurrentPopup();ImGui::EndPopup();
            }
        }
    }
    void pathing(){
        section("Pathing Settings");
        bool nearOnly=!opts.all;
        if(ImGui::Checkbox("Nearest",&nearOnly)){opts.all=false;dirty=true;}sameIf(60);
        bool all=opts.all;if(ImGui::Checkbox("All",&all)){opts.all=true;dirty=true;}
        sameIf(170);toggle("Use walkable terrain",opts.walk);
        sameIf(125);toggle("Show distance",opts.showDistance);
        section("Entity Settings");
        Style* current=nullptr;
        for(auto& s:opts.items)if(s.overview&&s.path&&s.id==pathSelection)current=&s;
        if(!current)for(auto& s:opts.items)if(s.overview&&s.path){current=&s;pathSelection=s.id;break;}
        ImGui::TextUnformatted("Select entity");ImGui::SameLine(120);
        ImGui::SetNextItemWidth(280);
        if(ImGui::BeginCombo("##entity",current?current->name.c_str():"No enabled targets")){
            for(auto& g:opts.groupOrder)for(size_t i:RadarTargets::members(opts,g)){
                auto& s=opts.items[i];if(!s.overview||!s.path)continue;
                ImGui::PushID(&s);if(ImGui::Selectable(s.name.c_str(),s.id==pathSelection)){pathSelection=s.id;current=&s;}ImGui::PopID();
            }ImGui::EndCombo();
        }
        if(!current)return;
        ImGui::TextUnformatted("Line color");ImGui::SameLine(120);
        dirty|=ImGui::ColorEdit3("##lineColor",current->color.data(),ImGuiColorEditFlags_NoInputs);
        ImGui::TextUnformatted("Line width");ImGui::SameLine(120);ImGui::SetNextItemWidth(160);
        dirty|=ImGui::SliderInt("##lineWidth",&current->width,1,10,"%d px",ImGuiSliderFlags_AlwaysClamp);
        ImGui::TextUnformatted("Line style");ImGui::SameLine(120);ImGui::SetNextItemWidth(240);
        const char* styles[]={"Solid","Dashed","Dotted","Directional arrows"};
        dirty|=ImGui::Combo("##lineStyle",&current->lineStyle,styles,4);
        section("Pathing Preview");
        drawPathPreview(*current);
    }
