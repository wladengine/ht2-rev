// Adjacent road objects share the closest hit across successive bounded queries.
#include <stdio.h>

struct Point { double x, y, z; };
struct Road {
    Point centre;
    double radius;
    Point* begin;
    Point* end;
    Point* capacity;
};
extern "C" int __fastcall Road_NearestOn(Road*, void*, const Point*, double*, double*, int*,
                                          double, int, double, int);

int main()
{
    Point line[] = {{0, 0, 0}, {10, 0, 0}};
    Road road = {{5, 0, 0}, 5, line, line + 2, line + 2};
    const Point query = {8, 2, 0};
    double best = 100, t = -1;
    int segment = -1;
    if (!Road_NearestOn(&road, nullptr, &query, &best, &t, &segment, 0, 0, 1, 0))
        return 1;
    double first = t;
    if (segment != 0 || best != 4 || first < 0.79999 || first > 0.80001)
        return 1;
    int hit = Road_NearestOn(&road, nullptr, &query, &best, &t, &segment, 0, 0, 0.1, 0);
    if (hit || best != 4 || segment != 0 || t != first) {
        printf("Miss changed previous closest result from %.6f to %.6f\n", first, t);
        return 1;
    }
    return 0;
}
