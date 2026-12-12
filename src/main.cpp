#include "backtest.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

int main(int argc,char** argv) {
    const bool timings=argc>1 && std::string_view(argv[1])=="--timings";
    if(timings) { --argc; ++argv; }
    if(argc==2 && std::string_view(argv[1])=="--help") {
        std::cout<<"btc_backtest [--timings] INPUT.csv NEW_OUTPUT_DIR [FAST SLOW INITIAL_USDT FEE_BPS SLIPPAGE_BPS]\n"; return 0;
    }
    try {
        if(argc!=3 && argc!=8) error("usage: btc_backtest [--timings] INPUT.csv NEW_OUTPUT_DIR [FAST SLOW INITIAL_USDT FEE_BPS SLIPPAGE_BPS]");
        Config c;
        if(argc==8) {
            auto f=integer(argv[3]),s=integer(argv[4]);
            if(f<1 || s<=f || s>1000000) error("windows must satisfy 1 <= fast < slow <= 1000000");
            c={static_cast<std::size_t>(f),static_cast<std::size_t>(s),number(argv[5]),number(argv[6]),number(argv[7])};
        }
        if(c.cash<1e-3 || c.cash>1e12 || c.fee<0 || c.fee>=10000 || c.slip<0 || c.slip>=10000) error("invalid capital or costs");
        using clock=std::chrono::steady_clock;
        const auto begin=clock::now();
        auto bars=read_bars(argv[1]);
        const auto loaded=clock::now();
        run(bars,c,argv[2]);
        const auto ended=clock::now();
        if(timings) {
            using us=std::chrono::microseconds;
            std::cerr<<"timing_us load_validate="
                     <<std::chrono::duration_cast<us>(loaded-begin).count()
                     <<" simulation_csv="
                     <<std::chrono::duration_cast<us>(ended-loaded).count()<<'\n';
        }
        std::cout<<"Processed "<<bars.size()<<" candles. See summary.csv, trades.csv, equity.csv.\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"Error: "<<e.what()<<'\n'; return 1;
    }
}

