#include "backtest.hpp"
#include <algorithm>
#include <array>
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
    std::size_t n=0; double v=0;
    try { v=std::stod(s,&n); }
    catch(const std::invalid_argument&) { error("invalid number"); }
    catch(const std::out_of_range&) { error("number out of range"); }
    if(n!=s.size() || !std::isfinite(v)) error("invalid finite number");
    return v;
}
namespace {
constexpr std::size_t max_record_bytes=512; // schema is plain ASCII; BOM allowed on header
std::array<std::string,5> split(const std::string& s) {
    std::array<std::string,5> fields;
    std::size_t p=0;
    for(std::size_t i=0; i<fields.size(); ++i) {
        auto q=s.find(',',p);
        if((q==std::string::npos)!=(i==fields.size()-1)) error("expected five columns");
        fields[i]=s.substr(p,q==std::string::npos?q:q-p);
        if(q!=std::string::npos) p=q+1;
    }
    return fields;
}
}

std::vector<Bar> read_bars(const fs::path& path) {
    std::ifstream f(path,std::ios::binary); if(!f) error("cannot read input: "+path.string());
    std::string s; std::vector<Bar> b;
    if(!std::getline(f,s)) error("empty file");
    auto clean=[](std::string& line) { if(!line.empty() && line.back()=='\r') line.pop_back(); };
    clean(s);
    if(s.size()>max_record_bytes) error("input line 1: record exceeds 512 bytes");
    if(s.compare(0, 3, "\xEF\xBB\xBF")==0) s.erase(0, 3); // UTF-8 BOM from spreadsheet exports
    if(s!="open_time_ms,open,high,low,close") error("input line 1: expected header open_time_ms,open,high,low,close");
    for(std::size_t ln=2; std::getline(f,s); ++ln) {
        clean(s);
        try {
            if(s.size()>max_record_bytes) error("record exceeds 512 bytes");
            auto a=split(s);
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
