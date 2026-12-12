#include "backtest.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>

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
