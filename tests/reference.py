"""Independent Decimal + direct-window oracle for checked historical runs."""
import csv
from decimal import Decimal as D
from pathlib import Path
import math
import sys
def load(path):
    with open(path, newline='', encoding='utf-8') as f:
        return list(csv.DictReader(f))
bars=load(sys.argv[1])
out=Path(sys.argv[2])
close=[D(r['close']) for r in bars]
op=[D(r['open']) for r in bars]
times=[int(r['open_time_ms']) for r in bars]
d=[sum(close[i-4:i+1])*20-sum(close[i-19:i+1])*5 for i in range(19,len(bars))]
base=[(21,None,True)]
orders=[]
long=False
for i in range(20,len(bars)-1):
    p,n=d[i-20],d[i-19]
    if not long and p<=0<n:
        orders.append((i+1,i,True));long=True
    elif long and p>=0>n:
        orders.append((i+1,i,False));long=False
T=load(out/'trades.csv')
S={r['case']:r for r in load(out/'summary.csv')}
E=load(out/'equity.csv')
assert len(E)==len(bars)-21
for case,seq,fee,slip in (
    ('strategy_cost',orders,D('.001'),D('.0002')),('strategy_free',orders,D(0),D(0)),
    ('hold_cost',base,D('.001'),D('.0002'))):
    expected=[(times[i],None if j is None else times[j],('BUY' if buy else 'SELL')) for i,j,buy in seq]
    actual=[r for r in T if r['case']==case]
    assert [(int(r['execution_open_ms']), int(r['signal_bar_open_ms']) if r['signal_bar_open_ms'] else None, r['side']) for r in actual]==expected
    cash, qty, peak, mdd, fees=D(10000),D(0),D(10000),D(0),D(0)
    lookup={i:buy for i,_,buy in seq}
    def near(a,b):
        assert math.isclose(float(a),float(b),rel_tol=1e-10,abs_tol=1e-8),(case,a,b)
    for i in range(21,len(bars)):
        if i in lookup:
            if lookup[i]:
                px=op[i]*(1+slip); cost=cash/(1+fee); qty=cost/px
                fees+=cost*fee; cash=D(0)
            else:
                px=op[i]*(1-slip); gross=qty*px; fees+=gross*fee; cash=gross*(1-fee); qty=D(0)
        value=cash+qty*close[i]
        near(E[i-21][case],value)
        peak=max(peak,value);mdd=max(mdd,1-value/peak)
    near(S[case]['end_equity_usdt'],value)
    near(S[case]['total_fees_usdt'],fees)
    near(S[case]['max_drawdown_pct'],mdd*100)
print('PASS: independent Decimal oracle matched every trade and close-equity snapshot.')
