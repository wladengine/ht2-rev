#include "mine_toes.h"
int main() {
    ht2::MineToes toes;
    auto height=[](int i,int j){return i==4 && j==4 ? 20. : 0.;};
    toes.prepare(height);
    auto f=[&](double x,double y){return toes.correction(x,y,height);};
    double sharp=toes.correction(.07,.07,height,false);
    if (!(0<f(.07,.07) && f(.07,.07)<sharp)) return 1;
    if (f(.01,.01)!=0 || f(1,1)!=5 || f(4,4)!=0) return 2;
    if (std::fabs(f(1-1e-7,.9)-f(1+1e-7,.9))>1e-5) return 3;
    if (std::fabs(f(.070001,.07)+f(.069999,.07)-2*f(.07,.07))>1e-8) return 4;
    toes.clear();
    return f(1,1)!=0;
}