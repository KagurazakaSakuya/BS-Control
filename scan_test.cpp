#include <winrt/base.h>
#include <cstdio>
#include <map>
#include "radio.h"
int wmain(int argc, wchar_t** argv) {
    winrt::init_apartment();
    std::map<Address,Station> hits;
    auto err = radio::scan(7500, [&](const Station& s) { hits[s.mac] = s; return false; }, []{ return false; });
    for (auto& [_,s] : hits) {
        printf("%ls %d dBm %s CH %d state %d\n",s.name.c_str(),s.signal,s.random ? "random" : "public",s.channel,s.advertised);
        for(int i=1;i<argc;i++) if(s.name == argv[i]) {
            int state = -1;
            auto error = radio::accessPower(s, std::nullopt, []{ return false; }, &state);
            printf("  Power characteristic: %s, read: %d\n",error.empty()?"writable":winrt::to_string(error).c_str(),state);
            if(s.kind==Kind::Lighthouse) {
                int ch=-1;
                error=radio::channel(s,0,[]{ return false; },&ch);
                printf("  Channel characteristic: %s, read: %d\n",error.empty()?"writable":winrt::to_string(error).c_str(),ch);
            }
        }
    }
    printf("Found %zu; error: %s\n", hits.size(), winrt::to_string(err).c_str());
    return err.empty() ? 0 : 1;
}
