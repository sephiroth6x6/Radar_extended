    // One bounded flood per refresh for all requested destinations.
    struct Marker{float x,y,z;size_t style;int cell=-1;float distance=0;};
    std::vector<Marker> marks;
    std::vector<std::pair<size_t,std::vector<ImVec2>>> routes;
    uint64_t area=0,nextScan=0;
    bool paused=false;
    void scan(const E& p){
        marks.clear();routes.clear();
        auto match=[](const Style& s,const std::string& value){
            if(s.match.empty())return false;
            const auto term=lower(s.match);
            return s.exact?value==term:value.find(term)!=std::string::npos;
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
            if(!self&&e.EntityType==T::Chest&&e.IsChestOpened&&!opts.opened)return;
            if(!self&&((e.EntityType==T::Monster&&!m_s.DrawMonsters)||(e.EntityType==T::NPC&&!m_s.DrawNpcs)||
                (e.EntityType==T::Chest&&!m_s.DrawChests)||(e.EntityType==T::AreaTransition&&!m_s.DrawTransitions)))return;
            auto cat=self?std::string("Self"):category(e);
            auto meta=lower(utf(e.Path));auto name=lower(utf(e.PlayerName));auto tgt=lower(e.TgtPath);
            if(name.empty())name=meta.substr(meta.find_last_of('/')+1);
            size_t index=opts.items.size();
            for(size_t i=0;i<opts.items.size();i++){
                auto& s=opts.items[i];
                if(s.match.empty()){if(s.originalName==cat)index=i;continue;}
                if(self||s.source==1||s.source==2)continue;
                const auto& value=s.source==3?tgt:s.byName?name:meta;
                if(match(s,value)){index=i;break;}
            }
            mark(index,e.GridPositionX,e.GridPositionY,e.TerrainHeight);
        };
        auto snap=ctx()->Game.GetSnapshot();paused=snap.IsPaused;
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
                if(s.source==source&&(s.visible||s.path)&&match(s,value)){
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
            if(rooms.Ready)for(const auto& t:rooms.Rooms)addStatic(2,t.Name,t.GridX,t.GridY);
        }
        bool needed=false;
        for(auto& m:marks)needed|=opts.items[m.style].path;
        if(!needed)return;
        auto grid=ctx()->Terrain.GetWalkableGrid();
        int w=grid.Width(),h=grid.Height();
        std::vector<int> parent,dist;
        if(opts.walk){
            if(!grid.Valid()||w<2||h<2||w%2||int64_t(w)*h>12000000)return;
            auto cell=[&](float x,float y){
                if(!(x>=0&&x<w&&y>=0&&y<h))return -1;
                for(int r=0;r<=6;r++)for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++){
                    int a=int(x)+i,b=int(y)+j;
                    if(a<0||b<0||a>=w||b>=h)continue;
                    int n=b*w+a;
                    if((grid.Data()[n/2]>>((n%2)*4))&15)return n;
                }return -1;
            };
            int start=cell(p.GridPositionX,p.GridPositionY);if(start<0)return;
            std::set<int> remaining;
            for(auto& m:marks)if(opts.items[m.style].path&&(m.cell=cell(m.x,m.y))>=0)remaining.insert(m.cell);
            if(remaining.empty())return;
            parent.assign(w*h,-1);dist.resize(w*h);
            std::vector<int> queue{start};parent[start]=start;
            for(size_t i=0;i<queue.size()&&i<900000&&!remaining.empty();++i){
                int n=queue[i];remaining.erase(n);
                for(int d:{-1,1,-w,w}){
                    int k=n+d;
                    if(k<0||k>=w*h||parent[k]!=-1||abs(n%w-k%w)>1)continue;
                    if(!((grid.Data()[k/2]>>((k%2)*4))&15))continue;
                    parent[k]=n;dist[k]=dist[n]+1;queue.push_back(k);
                }
            }
        }
        std::map<size_t,float> best;
        for(auto& m:marks)if(opts.items[m.style].path){
            if(opts.walk&&(m.cell<0||parent[m.cell]<0))continue;
            m.distance=opts.walk?float(dist[m.cell]):std::hypot(m.x-p.GridPositionX,m.y-p.GridPositionY);
            if(!best.count(m.style)||best[m.style]>m.distance)best[m.style]=m.distance;
        }
        for(auto& m:marks){
            if(!best.count(m.style)||(opts.walk&&(m.cell<0||parent[m.cell]<0)))continue;
            if(!opts.all){if(m.distance!=best[m.style])continue;best.erase(m.style);}
            std::vector<ImVec2> points{{m.x,m.y}};
            if(opts.walk)for(int n=m.cell;parent[n]!=n;n=parent[n]){
                int k=parent[n];
                if(n-k!=k-parent[k]||dist[n]%16==0)points.emplace_back(float(k%w),float(k/w));
            }
            routes.emplace_back(m.style,std::move(points));
        }
    }
    void paint(ImDrawList* dl,const E& player){
        auto now=GetTickCount64(),current=ctx()->Game.GetAreaChangeCounter();
        if(area!=current||now>=nextScan){
            scan(player);area=current;nextScan=GetTickCount64()+220;
        }
        if(paused&&opts.pause)return;
        ImVec2 origin;
        if(ctx()->Render.GridToLargeMap(player.GridPositionX,player.GridPositionY,0,origin.x,origin.y)){
            for(auto& [idx,points]:routes){
                if(idx>=opts.items.size())continue;
                auto& s=opts.items[idx];auto c=s.color;
                ImU32 color=ImGui::ColorConvertFloat4ToU32({c[0],c[1],c[2],1});
                ImVec2 last=origin;
                for(auto it=points.rbegin();it!=points.rend();++it){
                    ImVec2 pt;float height=ctx()->Terrain.GetTerrainHeight(int(it->x),int(it->y));
                    if(!ctx()->Render.GridToLargeMap(it->x,it->y,height-player.TerrainHeight,pt.x,pt.y))break;
                    dl->AddLine(last,pt,color,float(s.width));last=pt;
                }
            }
        }
        for(auto& m:marks){
            if(m.style>=opts.items.size())continue;
            auto& s=opts.items[m.style];ImVec2 pt;
            if(!s.visible||!ctx()->Render.GridToLargeMap(m.x,m.y,m.z-player.TerrainHeight,pt.x,pt.y))continue;
            float r=s.size*.5f;
            if(auto id=image(s))dl->AddImage(id,{pt.x-r,pt.y-r},{pt.x+r,pt.y+r},uv(s),uv(s,1));
            else dl->AddCircleFilled(pt,4,IM_COL32_WHITE);
        }
    }
