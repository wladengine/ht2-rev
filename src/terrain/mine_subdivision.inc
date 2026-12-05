    static float length2(const MineVertex &a, const MineVertex &b) {
        const float dx = a.v[0] - b.v[0], dy = a.v[1] - b.v[1];
        return dx * dx + dy * dy;
    }
    // Keep source attributes in the cache. Only the height residual fades
    // with distance, so all full-detail contact samples are world-fixed.
    struct Point { MineVertex source; float plane, height; };
    using Patch = std::vector<Point>;
    Point between(const Point& a,const Point& b) const {
        MineVertex m=midpoint(a.source,b.source);
        return {m,(a.plane+b.plane)*.5f,float(Grid_HeightAt(grid,0,m.v))};
    }
    void split(Patch& patch,const Point& a,const Point& b,const Point& c,int depth) const {
        const Point *p[]={&a,&b,&c};
        // Half the 1 cm target leaves margin between probes.
        constexpr float tolerance=.005f;
        int edge=-1;
        float longest=0;
        Point middle;
        if(depth<18 && patch.size()<12000){
            for(int i=0;i<3;++i){
                const Point &l=*p[i],&r=*p[(i+1)%3];
                float size=length2(l.source,r.source);
                if(size<=longest || size<.000016f)continue;
                Point m=between(l,r);
                float avg=(l.height+r.height)*.5f;
                if(fabs(m.height-avg)>tolerance ||
                   fabs(between(l,m).height-(l.height+avg)*.5f)>tolerance ||
                   fabs(between(m,r).height-(avg+r.height)*.5f)>tolerance){
                    longest=size;edge=i;middle=m;
                }
            }
            if(edge>=0){
                split(patch,*p[edge],middle,*p[(edge+2)%3],depth+1);
                split(patch,middle,*p[(edge+1)%3],*p[(edge+2)%3],depth+1);
                return;
            }
            Point centre;
            for(int i=0;i<10;++i)
                centre.source.v[i]=float((double(a.source.v[i])+b.source.v[i]+c.source.v[i])/3);
            centre.plane=(a.plane+b.plane+c.plane)/3;
            centre.height=float(Grid_HeightAt(grid,0,centre.source.v));
            if(fabs(centre.height-(a.height+b.height+c.height)/3)>tolerance){
                for(int i=0;i<3;++i)split(patch,*p[i],*p[(i+1)%3],centre,depth+1);
                return;
            }
        }
        patch.push_back(a);patch.push_back(b);patch.push_back(c);
    }
