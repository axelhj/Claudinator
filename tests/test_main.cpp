#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

#include <string_view>

namespace {
bool compact=false;
}

bool compactFeatureRun() { return compact; }

int main(int argc,char** argv) {
    // Limit automatic downsizing to explicit case filters. CTest groups,
    // source-file sweeps and unfiltered verification share the full world.
    bool focused=false,full=false;
    int count=1;
    for (int i=1;i<argc;++i) {
        const std::string_view arg(argv[i]);
        if (arg=="--full-world") {
            full=true;
            continue;
        }
        if (arg=="--test-suite=full" || arg=="-ts=full") full=true;
        if (arg.starts_with("-tc=") || arg.starts_with("--test-case=")) {
            const auto pattern=arg.substr(arg.find('=')+1);
            if (!pattern.empty() && pattern!="*") focused=true;
        }
        argv[count++]=argv[i];
    }
    argv[count]=nullptr;
    compact=focused && !full;
    return doctest::Context(count,argv).run();
}
