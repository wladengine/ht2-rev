#pragma once
#include <cmath>
#include <vector>

namespace ht2 {
// Lifts are computed once from the loaded contact surface, including any
// existing barrier. No world coordinates or material labels enter detection.
class MineToes {
    static constexpr int side=769;
    std::vector<float> lift;
    static double ease(double x) {
        return x<=0?0:x>=1?1:x*x*(3-2*x);
    }
public:
    void clear(){ lift.clear(); }
    template<class At> void prepare(At h) {
        lift.assign(side*side,0);
        for(int x=0;x<768;x+=4) for(int y=0;y<768;y+=4){
            bool flip=((x^y)&4)!=0;
            auto ix=[&](int u){return x+(flip?4-u:u);};
            auto z=[&](int u,int v)->double{return h(ix(u),y+v);};
            for(int upper=0;upper<2;++upper){
                double a=z(0,0), b=z(4,4);
                double dx=(upper?b-z(0,4):z(4,0)-a)/4, dy=(b-a)/4-dx;
                if(std::hypot(dx,dy)<3.90625*0.7002075382) continue; // 35 deg
                bool lost=false;
                for(int i=0;i<4&&!lost;++i) for(int j=0;j<4&&!lost;++j)
                    for(int k=0;k<2;++k){
                        double u=i+(2-k)/3.,v=j+(1+k)/3.;
                        if((v>u)!=upper)continue;
                        double p=z(i,j),q=z(i+1,j+1),r=z(i+1-k,j+k);
                        if(std::hypot(q-r,r-p)<=3.90625*0.2679491924 && // 15 deg
                           a+dx*u+dy*v-(p+q+r)/3>=2)lost=true;
                    }
                if(lost) for(int i=0;i<=4;++i) for(int j=0;j<=4;++j){
                    if(upper?j<i:j>i)continue;
                    float& value=lift[ix(i)*side+y+j];
                    double delta=a+dx*i+dy*j-z(i,j);
                    if(delta>value)value=float(delta);
                }
            }
        }
    }
    template<class At> double correction(double gx,double gy,At h,bool round=true) const {
        if(lift.empty()||gx<0||gy<0||gx>=768||gy>=768)return 0;
        int i=int(gx),j=int(gy),flip=((i^j)&4)!=0,L=i+flip,R=i+1-flip;
        double u=flip?1-(gx-i):gx-i,v=gy-j;
        double a=lift[L*side+j],b=lift[R*side+j+1],
               c=lift[L*side+j+1],e=lift[R*side+j];
        if(a+b+c+e==0)return 0;
        double delta=v>u?a*(1-v)+b*u+c*(v-u):a*(1-u)+b*v+e*(u-v);
        double bend=a+b-c-e;
        if(round && bend>0 && (a==0||b==0) &&
           h(L,j)==h(R,j+1)&&h(L,j)==h(L,j+1)&&h(L,j)==h(R,j)){
            double along=(u+v)*.5, toe=(a==0?along:1-along)*3.90625*std::sqrt(2.);
            constexpr double pi=3.141592653589793;
            double cap=.75*std::sqrt(2.)/3.90625;
            double width=cap*std::tanh(1.9/pi*std::sin(pi*along)/cap)*ease((1.5-toe)/.9);
            double inside=width-std::fabs(u-v);
            if(inside>0)delta-=bend*inside*inside/(4*width);
        }
        if(delta<=.1)return 0;
        if(delta<.2){
            double w=(delta-.1)*10;
            return .1*w*w*w*(1-.5*w);
        }
        return delta-.15+.15*ease((delta-.2)/2.8);
    }
};
}
