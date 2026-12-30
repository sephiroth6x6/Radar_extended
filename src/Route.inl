    // One bounded flood per refresh for all requested destinations.
    struct Marker{float x,y,z;size_t style;int cell=-1;float distance=0;};
    std::vector<Marker> marks;
    std::vector<std::pair<size_t,std::vector<ImVec2>>> routes;
    uint64_t area=0,nextScan=0;
    bool paused=false;
    RadarCompletion::InstanceCache completion;
    uint64_t nextCompletion=0;
    void bindCompletion(const PluginSDK::Snapshot& snap,uint64_t current){
        completion.activate(current);
        if(!completion.active.empty()||snap.IsTown||snap.IsHideout)return;
        auto rooms=ctx()->Terrain.GetAreaRooms();
        if(!rooms.Ready||rooms.Rooms.empty()||ctx()->Game.GetAreaChangeCounter()!=current)return;
        std::vector<std::string> layout;
        layout.reserve(rooms.Rooms.size());
        for(const auto& room:rooms.Rooms){
            layout.push_back(room.Name+"|"+std::to_string(room.MinTileX)+"|"+std::to_string(room.MinTileY)+"|"+
                std::to_string(room.MaxTileX)+"|"+std::to_string(room.MaxTileY));
        }
        completion.activate(current,RadarCompletion::InstanceKey(
            snap.ProcessId,snap.CurrentAreaName,snap.CurrentAreaHash,std::move(layout)));
    }
    void observeCompletion(const std::vector<E>& entities,uint64_t current){
        completion.activate(current);
        // Observe completion independently of visible styles and the entity limit.
        for(const auto& e:entities){
            if(!e.IsValid)continue;
            if(e.EntityType==T::Chest){
                auto path=lower(utf(e.Path));
                if(e.IsChestOpened)completion.complete(e.Id,path);
                if(RadarCompletion::SupplyChest(path))
                    completion.observeSupply(e.Id,e.GridPositionX,e.GridPositionY,e.IsChestOpened);
            }else if(e.EntityType==T::Shrine&&e.Components.Shrine){
                const auto shrine=ctx()->Components.ReadShrine(e.Components.Shrine);
                if(shrine.Valid&&shrine.IsUsed)completion.complete(e.Id,lower(utf(e.Path)));
            }
        }
    }
    void pollCompletion(){
        const auto current=ctx()->Game.GetAreaChangeCounter();
        const auto now=GetTickCount64();
        if(completion.area==current&&now<nextCompletion)return;
        auto chests=ctx()->Game.GetSnapshot(T::Chest);
        auto shrines=ctx()->Game.GetSnapshot(T::Shrine);
        if(ctx()->Game.GetAreaChangeCounter()!=current)return;
        bindCompletion(chests,current);
        observeCompletion(chests.Entities,current);
        observeCompletion(shrines.Entities,current);
        nextCompletion=GetTickCount64()+500;
        nextScan=0;
    }
    void scan(const E& p,uint64_t current){
        completion.activate(current);
        marks.clear();routes.clear();
        std::vector<std::vector<std::string>> patterns;
        patterns.reserve(opts.items.size());
        for(const auto& s:opts.items)patterns.push_back(RadarTargets::terms(s.match));
        auto match=[&](size_t i,const std::string& value){
            return RadarTargets::matches(patterns[i],value,opts.items[i].exact);
        };
        auto mark=[&](size_t index,float x,float y,float z){
            if(index>=opts.items.size()||marks.size()>=size_t(opts.limit)||
               !std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return;
            auto& style=opts.items[index];
            if(style.visible||style.path)marks.push_back({x,y,z,index});
        };
        auto add=[&](const E& e){
            if(!e.IsValid||marks.size()>=size_t(opts.limit))return;
            if(e.EntityType==T::Monster&&e.CurrentHP<=0)return;
            bool self=e.Id==p.Id;
            const auto meta=lower(utf(e.Path));
            if(!self&&e.EntityType==T::Chest&&!opts.opened&&(e.IsChestOpened||completion.isComplete(e.Id,meta)))return;
            if(!self&&opts.hideCompleted&&e.EntityType==T::Shrine&&completion.isComplete(e.Id,meta))return;
            if(!self&&((e.EntityType==T::Monster&&!m_s.DrawMonsters)||(e.EntityType==T::NPC&&!m_s.DrawNpcs)||
                (e.EntityType==T::Chest&&!m_s.DrawChests)||(e.EntityType==T::AreaTransition&&!m_s.DrawTransitions)))return;
            auto cat=self?std::string("Self"):category(e);
            auto name=lower(utf(e.PlayerName));auto tgt=lower(e.TgtPath);
            if(name.empty())name=meta.substr(meta.find_last_of('/')+1);
            size_t index=opts.items.size();
            for(size_t i=0;i<opts.items.size();i++){
                auto& s=opts.items[i];
                if(s.match.empty()){if(s.originalName==cat)index=i;continue;}
                if(self||s.source==1||s.source==2)continue;
                const auto& value=s.source==3?tgt:s.byName?name:meta;
                if(match(i,value)){index=i;break;}
            }
            mark(index,e.GridPositionX,e.GridPositionY,e.TerrainHeight);
        };
        auto snap=ctx()->Game.GetSnapshot();paused=snap.IsPaused;
        if(ctx()->Game.GetAreaChangeCounter()!=current)return;
        bindCompletion(snap,current);
        observeCompletion(snap.Entities,current);
        nextCompletion=GetTickCount64()+500;
        add(p);
        // Keep the established type priority when Max entities is reached.
        for(T type:{T::Monster,T::NPC,T::Chest,T::AreaTransition,T::Player,T::Shrine,T::OtherImportant,
                    T::DeliriumBomb,T::DeliriumSpawner,T::ExpeditionMarker,T::ExpeditionRemnant,
                    T::Unidentified,T::Renderable,T::Item,T::AzmeriWisp})
            for(const auto& e:snap.Entities)if(e.Id!=p.Id&&e.EntityType==type)add(e);
        // Static terrain/room rules are independent from live entity state.
        auto neededSource=[&](int source){
            return std::any_of(opts.items.begin(),opts.items.end(),[source](const Style& s){
                return s.source==source&&!s.match.empty()&&(s.visible||s.path);
            });
        };
        auto addStatic=[&](int source,const std::string& path,float x,float y){
            if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>1000000||y>1000000)return;
            auto value=lower(path);
            for(size_t i=0;i<opts.items.size();++i){
                auto& s=opts.items[i];
                if(s.source==source&&(s.visible||s.path)&&match(i,value)){
                    mark(i,x,y,ctx()->Terrain.GetTerrainHeight(int(x),int(y)));break;
                }
            }
        };
        if(neededSource(1))ctx()->Terrain.EnumerateTgtLocations([&](const PluginSDK::TgtLocation& t){
            addStatic(1,t.Path,float(t.TileX)*23.f+11.5f,float(t.TileY)*23.f+11.5f);
            return marks.size()<size_t(opts.limit);
        });
        if(neededSource(2)){
            auto rooms=ctx()->Terrain.GetAreaRooms();
            if(rooms.Ready)for(const auto& t:rooms.Rooms){
                if(opts.hideCompleted&&!opts.opened&&RadarCompletion::SupplyRoom(lower(t.Name))&&
                   completion.roomOpened(float(t.MinTileX)*23.f,float(t.MinTileY)*23.f,
                                         float(t.MaxTileX)*23.f,float(t.MaxTileY)*23.f))continue;
                addStatic(2,t.Name,t.GridX,t.GridY);
            }
        }
        std::vector<size_t> indices;
        std::vector<RadarPath::Target> targets;
        for(size_t i=0;i<marks.size();++i){
            auto& m=marks[i];auto& s=opts.items[m.style];
            if(!s.path)continue;
            indices.push_back(i);targets.push_back({m.x,m.y,s.source==2?46:24});
        }
        if(indices.empty())return;
        std::vector<RadarPath::Result> solved;
        if(opts.walk){
            auto grid=ctx()->Terrain.GetWalkableGrid();
            if(!grid.Valid())return;
            solved=RadarPath::Solve(grid.Data(),grid.SizeBytes(),grid.Width(),grid.Height(),
                                    p.GridPositionX,p.GridPositionY,targets);
        }
        std::map<size_t,float> best;
        for(size_t i=0;i<indices.size();++i){
            auto& m=marks[indices[i]];
            if(opts.walk&&solved[i].cell<0)continue;
            m.distance=opts.walk?float(solved[i].distance):std::hypot(m.x-p.GridPositionX,m.y-p.GridPositionY);
            if(!best.count(m.style)||best[m.style]>m.distance)best[m.style]=m.distance;
        }
        for(size_t i=0;i<indices.size();++i){
            auto& m=marks[indices[i]];
            if(!best.count(m.style)||(opts.walk&&solved[i].cell<0))continue;
            if(!opts.all){if(m.distance!=best[m.style])continue;best.erase(m.style);}
            std::vector<ImVec2> points;
            if(opts.walk){
                for(auto [x,y]:solved[i].points)points.emplace_back(float(x),float(y));
            }else points.emplace_back(m.x,m.y);
            routes.emplace_back(m.style,std::move(points));
        }
    }
    void paint(ImDrawList* dl,const E& player,const MapView& view){
        auto now=GetTickCount64(),current=ctx()->Game.GetAreaChangeCounter();
        if(area!=current||now>=nextScan){
            scan(player,current);area=current;nextScan=GetTickCount64()+(opts.walk?500:220);
        }
        if(paused&&opts.pause)return;
        ImVec2 origin;
        if(projectTarget(view,player.GridPositionX,player.GridPositionY,player.TerrainHeight,origin)){
            for(auto& [idx,points]:routes){
                if(idx>=opts.items.size())continue;
                auto& s=opts.items[idx];auto c=s.color;
                ImU32 color=ImGui::ColorConvertFloat4ToU32({c[0],c[1],c[2],1});
                ImVec2 last=origin;
                for(auto it=points.rbegin();it!=points.rend();++it){
                    const float height=ctx()->Terrain.GetTerrainHeight(int(it->x),int(it->y));
                    ImVec2 pt;
                    if(!projectTarget(view,it->x,it->y,height,pt))break;
                    dl->AddLine(last,pt,color,float(s.width));last=pt;
                }
            }
        }
        for(auto& m:marks){
            if(m.style>=opts.items.size())continue;
            auto& s=opts.items[m.style];
            if(!s.visible)continue;
            ImVec2 pt;
            if(!projectTarget(view,m.x,m.y,m.z,pt))continue;
            float r=s.size*.5f;
            if(!view.Shows(pt,std::max(r,4.f)))continue;
            if(auto id=image(s))dl->AddImage(id,{pt.x-r,pt.y-r},{pt.x+r,pt.y+r},uv(s),uv(s,1));
            else dl->AddCircleFilled(pt,4,IM_COL32_WHITE);
        }
    }

