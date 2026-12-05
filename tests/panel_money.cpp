#include "../src/truck/panel_money.h"

int main()
{
    struct Example { double value; const char* expected; };
    const Example cases[] = {
        {0, "$0"}, {-0.75, "$0"}, {-1000.99, "$-1 000"},
        {999.99, "$999"}, {1000, "$1 000"}, {2147483648.0, "$2 147 483 648"},
        {4294967295.0, "$4 294 967 295"}, {4294967296.0, "$4 294 967 296"},
        {4294967297.0, "$4 294 967 297"}, {9007199254740991.0, "$9 007 199 254 740 991"}
    };
    char actual[160];
    for (const auto& example : cases) {
        panel_money::Format(actual,example.value,true);
        if (std::strcmp(actual,example.expected)) {
            std::fprintf(stderr,"Expected %s, got %s\n",example.expected,actual);
            return 1;
        }
    }
    panel_money::Format(actual,4294967297.0,false);
    return std::strcmp(actual,"$4294967297") != 0;
}
