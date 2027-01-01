    std::string selectedGroup="BaseIcons",renameGroup,groupError;
    int renameIndex=-1;
    char newLabel[96]{};
    bool requestRename=false;

    static std::string defaultGroupName(const std::string& id){
        std::string label;
        for(char c:id){
            if(c>='A'&&c<='Z'&&!label.empty()&&label.back()>='a'&&label.back()<='z')label+=' ';
            label+=c;
        }
        return label;
    }
    void initializeGroups(){
        for(auto& s:opts.items){
            if(s.match.empty()&&s.originalName.empty())s.originalName=s.name;
            opts.groups.try_emplace(s.group,defaultGroupName(s.group));
        }
        RadarTargets::normalizeOrder(opts);
        selectedGroup=opts.groups.count("BaseIcons")?"BaseIcons":opts.groupOrder.empty()?"":opts.groupOrder.front();
        renameIndex=-1;requestRename=false;
    }
    bool moveEntity(int i,const std::string& target){
        if(i<0||!RadarTargets::moveMember(opts,size_t(i),target))return false;
        if(edit==i)draft.group=target;
        dirty=true;return true;
    }
    void startRename(int i,const std::string& key){
        renameIndex=i;renameGroup=key;groupError.clear();
        const auto text=i>=0?opts.items[i].name:key.empty()?std::string{}:opts.groups.at(key);
        snprintf(newLabel,sizeof newLabel,"%s",text.c_str());requestRename=true;
    }
    bool commitRename(){
        std::string value=newLabel;
        auto first=value.find_first_not_of(" \t\r\n");
        if(first==std::string::npos||value.find("##")!=std::string::npos){
            groupError="Enter a name without ##.";return false;
        }
        value=value.substr(first,value.find_last_not_of(" \t\r\n")-first+1);
        if(renameIndex>=0){
            if(renameIndex>=int(opts.items.size()))return false;
            auto& item=opts.items[renameIndex];
            item.name=value;
            if(edit==renameIndex){draft.name=value;snprintf(title,sizeof title,"%s",value.c_str());}
        }else{
            for(auto& [key,label]:opts.groups)if(key!=renameGroup&&lower(label)==lower(value)){
                groupError="Category already exists.";return false;
            }
            if(renameGroup.empty()){
                int n=1;
                do{renameGroup="user_"+std::to_string(n++);}while(opts.groups.count(renameGroup));
            }
            opts.groups[renameGroup]=value;selectedGroup=renameGroup;if(edit<0)draft.group=selectedGroup;RadarTargets::normalizeOrder(opts);
        }
        dirty=true;return true;
    }
    void groupManager(){
        if(!ImGui::CollapsingHeader("Categories & Entities",ImGuiTreeNodeFlags_DefaultOpen))return;
        ImGui::TextWrapped("Drag categories or targets above/below rows to reorder. Drop a target on another category to move it. Detection priority stays unchanged.");
        if(ImGui::Button("+ Category"))startRename(-1,"");
        ImGui::SameLine();
        ImGui::BeginDisabled(!opts.groups.count(selectedGroup));
        if(ImGui::Button("Rename category"))startRename(-1,selectedGroup);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!opts.groups.count(selectedGroup)||!RadarTargets::members(opts,selectedGroup).empty());
        if(ImGui::Button("Delete category")){
            if(RadarTargets::deleteEmptyGroup(opts,selectedGroup)){
                selectedGroup=opts.groupOrder.empty()?"":opts.groupOrder.front();
                if(!opts.groups.count(draft.group))draft.group=selectedGroup;
                dirty=true;
            }
        }
        ImGui::EndDisabled();
        const float h=ImGui::GetFrameHeightWithSpacing()*8;
        if(ImGui::BeginChild("categories",{ImGui::GetContentRegionAvail().x*.38f,h},ImGuiChildFlags_Borders)){
            const auto order=opts.groupOrder;
            for(const auto& key:order){
                const auto& label=opts.groups.at(key);
                int count=0;for(auto& s:opts.items)count+=s.group==key;
                ImGui::PushID(key.c_str());
                std::string caption=label+" ("+std::to_string(count)+")###category";
                if(ImGui::Selectable(caption.c_str(),selectedGroup==key,0,{0,ImGui::GetFrameHeight()})){selectedGroup=key;if(edit<0)draft.group=key;}
                const bool after=ImGui::GetMousePos().y>(ImGui::GetItemRectMin().y+ImGui::GetItemRectMax().y)*.5f;
                if(ImGui::BeginDragDropSource()){
                    ImGui::SetDragDropPayload("RADAR_CATEGORY",key.c_str(),key.size()+1);
                    ImGui::TextUnformatted(label.c_str());ImGui::EndDragDropSource();
                }
                if(ImGui::BeginDragDropTarget()){
                    if(auto payload=ImGui::AcceptDragDropPayload("RADAR_CATEGORY")){
                        const std::string moving(static_cast<const char*>(payload->Data),size_t(payload->DataSize-1));
                        if(RadarTargets::reorder(opts.groupOrder,moving,key,after))dirty=true;
                    }
                    if(auto payload=ImGui::AcceptDragDropPayload("RADAR_ENTITY")){
                        if(payload->DataSize==sizeof(int)&&moveEntity(*static_cast<const int*>(payload->Data),key))
                            selectedGroup=key;
                    }
                    ImGui::EndDragDropTarget();
                }
                ImGui::PopID();
            }
        }ImGui::EndChild();ImGui::SameLine();
        if(ImGui::BeginChild("members",{0,h},ImGuiChildFlags_Borders)){
            bool empty=true;
            for(size_t index:RadarTargets::members(opts,selectedGroup)){
                const int i=int(index);auto& s=opts.items[index];
                empty=false;ImGui::PushID(i);
                if(auto tex=image(s)){ImGui::Image(tex,{20,20},uv(s),uv(s,1));ImGui::SameLine();}
                const float width=std::max(32.f,ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize("Edit").x-ImGui::CalcTextSize("Duplicate").x-4*ImGui::GetStyle().FramePadding.x-2*ImGui::GetStyle().ItemSpacing.x);
                ImGui::Selectable((s.name+"###member").c_str(),false,0,{width,ImGui::GetFrameHeight()});
                const bool after=ImGui::GetMousePos().y>(ImGui::GetItemRectMin().y+ImGui::GetItemRectMax().y)*.5f;
                if(ImGui::BeginDragDropSource()){
                    ImGui::SetDragDropPayload("RADAR_ENTITY",&i,sizeof i);
                    ImGui::TextUnformatted(s.name.c_str());ImGui::EndDragDropSource();
                }
                if(ImGui::BeginDragDropTarget()){
                    if(auto payload=ImGui::AcceptDragDropPayload("RADAR_ENTITY")){
                        if(payload->DataSize==sizeof(int)){
                            const int moving=*static_cast<const int*>(payload->Data);
                            if(moving>=0&&RadarTargets::reorderMember(opts,size_t(moving),index,after))dirty=true;
                        }
                    }
                    ImGui::EndDragDropTarget();
                }
                ImGui::SameLine();if(ImGui::Button("Edit"))beginEdit(index);
                ImGui::SameLine();if(ImGui::Button("Duplicate"))beginEdit(index,true);
                ImGui::PopID();
            }
            if(empty)ImGui::TextDisabled("Empty category");
        }ImGui::EndChild();
        if(requestRename){ImGui::OpenPopup("Name###RadarRename");requestRename=false;}
        if(ImGui::BeginPopupModal("Name###RadarRename",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
            bool submit=ImGui::InputText("Name",newLabel,sizeof newLabel,ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_AutoSelectAll);
            if(!groupError.empty())ImGui::TextUnformatted(groupError.c_str());
            if((ImGui::Button("Save")||submit)&&commitRename())ImGui::CloseCurrentPopup();
            ImGui::SameLine();if(ImGui::Button("Cancel")||ImGui::IsKeyPressed(ImGuiKey_Escape))ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

