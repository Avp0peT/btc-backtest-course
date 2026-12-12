#include "backtest.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>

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
