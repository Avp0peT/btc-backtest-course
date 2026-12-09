#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

using I64 = std::int64_t;
namespace fs = std::filesystem;
constexpr I64 step = 900000; // 15 minutes in milliseconds
struct Bar { I64 time; double open, close; };
struct Config { std::size_t fast=5, slow=20; double cash=10000, fee=10, slip=2; };
struct Account {
    double cash, qty=0, fees=0, peak, mdd=0;
    std::size_t fills=0;
    explicit Account(double initial) : cash(initial), peak(initial) {}
    double equity(double mark) const { return cash + qty*mark; }
    void mark(double price) {
        double value=equity(price); peak=std::max(peak,value);
        mdd=std::max(mdd,1-value/peak);
    }
};
[[noreturn]] void error(std::string msg) { throw std::runtime_error(std::move(msg)); }
I64 integer(std::string_view s) {
    I64 n=0; auto [p,e]=std::from_chars(s.data(),s.data()+s.size(),n);
    if(e!=std::errc{} || p!=s.data()+s.size()) error("invalid integer");
    return n;
}
double number(const std::string& s) {
    if(s.empty() || s.find_first_not_of("0123456789.+-eE")!=std::string::npos) error("invalid number");
    std::size_t n=0; double v=std::stod(s,&n);
    if(n!=s.size() || !std::isfinite(v)) error("invalid finite number");
    return v;
}
std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> v; std::size_t p=0;
    while(true) {
        auto q=s.find(',',p); v.push_back(s.substr(p,q==std::string::npos?q:q-p));
        if(q==std::string::npos) return v;
        p=q+1;
    }
}
std::vector<Bar> read_bars(const fs::path& path) {
    std::ifstream f(path); if(!f) error("cannot read input: "+path.string());
    std::string s; std::vector<Bar> b;
    if(!std::getline(f,s)) error("empty file");
    auto clean=[](std::string& line) { if(!line.empty() && line.back()=='\r') line.pop_back(); };
    clean(s);
    if(s.compare(0, 3, "\xEF\xBB\xBF")==0) s.erase(0, 3); // UTF-8 BOM from spreadsheet exports
    if(s!="open_time_ms,open,high,low,close") error("input line 1: expected header open_time_ms,open,high,low,close");
    for(std::size_t ln=2; std::getline(f,s); ++ln) {
        clean(s);
        try {
            auto a=split(s); if(a.size()!=5) error("expected five columns");
            I64 t=integer(a[0]); double o=number(a[1]), h=number(a[2]), l=number(a[3]), c=number(a[4]);
            if(t<0 || t>253402300799999LL || t%step) error("timestamp must be an aligned UTC epoch millisecond");
            if(!b.empty() && t-b.back().time!=step) error("missing, duplicate, or out-of-order candle");
            if(l<1e-8 || h>1e9 || l>std::min(o,c) || h<std::max(o,c)) error("invalid OHLC range");
            b.push_back({t,o,c});
        } catch(const std::exception& e) { error("input line "+std::to_string(ln)+": "+e.what()); }
    }
    if(f.bad()) error("input read failed");
    return b;
}
struct Outputs {
    std::ofstream trades, equity, summary;
    explicit Outputs(const fs::path& out) {
        fs::create_directories(out);
        for(const auto* name:{"trades.csv","equity.csv","summary.csv"})
            if(fs::exists(out/name)) error("output already exists: "+(out/name).string());
        trades.open(out/"trades.csv"); equity.open(out/"equity.csv"); summary.open(out/"summary.csv");
        if(!trades || !equity || !summary) error("cannot open output files");
        trades<<std::setprecision(17)<<"case,side,signal_bar_open_ms,decision_available_ms,execution_open_ms,reference_open,fill_price,quantity_btc,fee_usdt,cash_after_usdt\n";
        equity<<std::setprecision(17)<<"snapshot_ms,close,strategy_free,strategy_cost,hold_cost\n";
        summary<<std::setprecision(17)<<"case,start_open_ms,end_snapshot_ms,end_equity_usdt,return_pct,max_drawdown_pct,fills,total_fees_usdt,remaining_btc\n";
    }
    void finish() {
        trades.close(); equity.close(); summary.close();
        if(!trades || !equity || !summary) error("output write failed");
    }
};
void trade(Account& a, bool buy, const Bar& bar, I64 signal, std::string_view name, double fee, double slip, std::ostream& out) {
    if(buy==(a.qty>0)) return;
    double px=bar.open*(buy ? 1+slip : 1-slip);
    double q=buy ? (a.cash/(1+fee))/px : a.qty; double notional=q*px;
    double commission=notional*fee;
    if(buy) { a.qty=q; a.cash=0; } else { a.qty=0; a.cash=notional-commission; }
    a.fees+=commission; ++a.fills;
    out<<name<<','<<(buy?"BUY":"SELL")<<',';
    if(signal>=0) out<<signal<<','<<signal+step;
    else out<<',';
    out<<','<<bar.time<<','<<bar.open<<','<<px<<','<<q<<','<<commission<<','<<a.cash<<'\n';
}
void report(Outputs& o, const char* name, const Account& a, I64 start, const Bar& last, double initial) {
    double value=a.equity(last.close);
    o.summary<<name<<','<<start<<','<<last.time+step<<','<<value<<','<<(value/initial-1)*100<<','<<a.mdd*100<<','<<a.fills<<','<<a.fees<<','<<a.qty<<'\n';
}
void run(const std::vector<Bar>& b, const Config& cfg, const fs::path& out) {
    if(b.size()<cfg.slow+2) error("need at least slow+2 candles");
    const auto start=cfg.slow+1;
    double fee=cfg.fee/10000, slip=cfg.slip/10000;
    Account free(cfg.cash), cost(cfg.cash), hold(cfg.cash); Outputs o(out);
    long double sf=0, ss=0, prev=0; int pending=0;
    for(std::size_t i=0;i<b.size();++i) {
        const auto& bar=b[i];
        if(i==start) trade(hold,true,bar,-1,"hold_cost",fee,slip,o.trades);
        if(pending) {
            trade(free,pending>0,bar,b[i-1].time,"strategy_free",0,0,o.trades);
            trade(cost,pending>0,bar,b[i-1].time,"strategy_cost",fee,slip,o.trades);
        }
        pending=0;
        if(i>=start) {
            free.mark(bar.close); cost.mark(bar.close); hold.mark(bar.close);
            o.equity<<bar.time+step<<','<<bar.close<<','<<free.equity(bar.close)<<','<<cost.equity(bar.close)<<','<<hold.equity(bar.close)<<'\n';
        }
        sf+=bar.close; ss+=bar.close;
        if(i>=cfg.fast) sf-=b[i-cfg.fast].close;
        if(i>=cfg.slow) ss-=b[i-cfg.slow].close;
        if(i+1>=cfg.slow) {
            long double now=sf*cfg.slow-ss*cfg.fast;
            if(i>=cfg.slow) {
                if(prev<=0 && now>0) pending=1;
                if(prev>=0 && now<0) pending=-1;
            }
            prev=now;
        }
    }
    report(o,"strategy_free",free,b[start].time,b.back(),cfg.cash);
    report(o,"strategy_cost",cost,b[start].time,b.back(),cfg.cash);
    report(o,"hold_cost",hold,b[start].time,b.back(),cfg.cash);
    o.finish();
}
int main(int argc,char** argv) {
    if(argc==2 && std::string_view(argv[1])=="--help") {
        std::cout<<"btc_backtest INPUT.csv NEW_OUTPUT_DIR [FAST SLOW INITIAL_USDT FEE_BPS SLIPPAGE_BPS]\n"; return 0;
    }
    try {
        if(argc!=3 && argc!=8) error("usage: btc_backtest INPUT.csv NEW_OUTPUT_DIR [FAST SLOW INITIAL_USDT FEE_BPS SLIPPAGE_BPS]");
        Config c;
        if(argc==8) {
            auto f=integer(argv[3]),s=integer(argv[4]);
            if(f<1 || s<=f || s>1000000) error("windows must satisfy 1 <= fast < slow <= 1000000");
            c={static_cast<std::size_t>(f),static_cast<std::size_t>(s),number(argv[5]),number(argv[6]),number(argv[7])};
        }
        if(c.cash<1e-3 || c.cash>1e12 || c.fee<0 || c.fee>=10000 || c.slip<0 || c.slip>=10000) error("invalid capital or costs");
        auto bars=read_bars(argv[1]); run(bars,c,argv[2]);
        std::cout<<"Processed "<<bars.size()<<" candles. See summary.csv, trades.csv, equity.csv.\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"Error: "<<e.what()<<'\n'; return 1;
    }
}

