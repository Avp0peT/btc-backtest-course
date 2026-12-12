"""Portable integration tests: python3 tests/regression.py ./btc_backtest."""
import csv
import math
import pathlib
import subprocess
import sys
import tempfile

exe = pathlib.Path(sys.argv[1]).resolve()
header = 'open_time_ms,open,high,low,close'
step = 900000

def write(path, closes, opens=None):
    opens = closes if opens is None else opens
    with path.open('w', newline='') as f:
        out = csv.writer(f)
        out.writerow(header.split(','))
        for i, (op, cl) in enumerate(zip(opens, closes)):
            out.writerow((i * step, op, max(op, cl), min(op, cl), cl))

def rows(p):
    with p.open(newline='') as f:
        return list(csv.DictReader(f))

def near(got, expected):
    assert math.isclose(float(got), expected, rel_tol=1e-10, abs_tol=1e-9), (got, expected)

with tempfile.TemporaryDirectory() as d:
    p = pathlib.Path(d)
    f = p/'bars.csv'
    def run(name, *args, good=True):
        out = p/name
        r = subprocess.run([exe, f, out, *(map(str,args) if args else ('1','2','1000','100','50'))],
                           capture_output=True, text=True)
        assert (r.returncode == 0) == good, r.stderr
        return out, r
    cl = [10,10,9,12,13,8,7,11,12]
    op = [10,10,9,12,30,8,7,11,40]
    write(f,cl,op)
    out,_=run('normal')
    t=rows(out/'trades.csv')
    s={a['case']:a for a in rows(out/'summary.csv')}
    fc=[a for a in t if a['case']=='strategy_cost']
    ff=[a for a in t if a['case']=='strategy_free']
    assert [a['side'] for a in fc]==['BUY','SELL','BUY']
    assert [int(a['signal_bar_open_ms']) for a in fc]==[3*step,5*step,7*step]
    assert [int(a['execution_open_ms']) for a in fc]==[4*step,6*step,8*step]
    assert all(a['decision_available_ms']==a['execution_open_ms'] for a in fc)
    assert [a['execution_open_ms'] for a in fc]==[a['execution_open_ms'] for a in ff]
    q1=1000/(1.01*30.15)
    p2=q1*6.965*.99
    q2=p2/(1.01*40.2)
    near(fc[0]['quantity_btc'],q1); near(fc[0]['fee_usdt'],1000/1.01*.01)
    near(fc[1]['cash_after_usdt'],p2); near(fc[2]['quantity_btc'],q2)
    near(s['strategy_cost']['end_equity_usdt'],q2*12)
    near(s['strategy_free']['end_equity_usdt'],1000/30*7/40*12)
    near(s['hold_cost']['end_equity_usdt'],1000/(1.01*12*1.005)*12)
    near(s['strategy_cost']['total_fees_usdt'],1000/1.01*.01+q1*6.965*.01+p2/1.01*.01)
    near(s['strategy_cost']['max_drawdown_pct'],(1-q2*12/1000)*100)
    assert s['strategy_cost']['fills']=='3'
    assert s['hold_cost']['fills']=='1'
    assert len(rows(out/'equity.csv'))==len(cl)-3
    # Change the close of the fill candle; earlier order and its fill must be unchanged.
    changed=cl.copy(); changed[4]=1
    write(f,changed,op)
    out2,_=run('future')
    assert [a for a in rows(out2/'trades.csv') if a['case']=='strategy_cost'][0]==fc[0]
    # Last candle crossing cannot create a fill. A flat signal stream never trades.
    write(f,[10,10,9,8,7,12])
    last,_=run('last')
    assert all(a['case']=='hold_cost' for a in rows(last/'trades.csv'))
    write(f,[10]*8)
    flat,_=run('flat',1,2,1000,0,0)
    near(rows(flat/'summary.csv')[0]['return_pct'],0)
    near(rows(flat/'summary.csv')[2]['return_pct'],0)
    _,r=run('flat',good=False)
    assert 'already exists' in r.stderr
    # Invalid files and settings reject with a non-zero exit status.
    for i, (lines, diagnostic) in enumerate([
        (['0,1,1,1,1', '0,1,1,1,1'], 'line 3: missing, duplicate, or out-of-order'),
        (['0,1,1,1,1', f'{2*step},1,1,1,1'], 'line 3: missing, duplicate, or out-of-order'),
        ([f'{step},1,1,1,1', '0,1,1,1,1'], 'line 3: missing, duplicate, or out-of-order'),
        (['0,1,0.5,1,1'], 'line 2: invalid OHLC'),
        (['0,NaN,1,1,1'], 'line 2: invalid number'),
        (['0,1,1,1'], 'line 2: expected five columns'),
        (['0,1,1,1,1,'], 'line 2: expected five columns'),
        (['0,1e999,1,1,1'], 'line 2: number out of range'),
        (['0,1,1,1,1e-999'], 'line 2: number out of range'),
        (['0,1,1,1,1\x00'], 'line 2: invalid number'),
        (['0,1,1,1,'+'1'*513], 'line 2: record exceeds 512 bytes'),
        (['0,1,1,1,1x'], 'line 2: invalid number'),
        (['1735689600000000,1,1,1,1'], 'line 2: timestamp'),
        (['0,1,1,1,1'], 'need at least slow+2 candles'),
    ]):
        f.write_text(header+'\n'+'\n'.join(lines)+'\n')
        target,r=run(f'invalid{i}',good=False)
        assert diagnostic in r.stderr and not target.exists(), r.stderr
    write(f,cl,op)
    f.write_bytes(bytes.fromhex('efbbbf') + f.read_bytes())
    bom,_=run('bom')
    for report in ('summary.csv', 'equity.csv', 'trades.csv'):
        assert (bom/report).read_bytes() == (out/report).read_bytes()
    write(f,[10]*10_000)
    old=f.read_bytes()
    f.write_bytes(old+f'{10_000*step},10,10,10,1e999'.encode())
    target, r=run('invalid_final_row',good=False)
    assert 'line 10002: number out of range' in r.stderr and not target.exists(), r.stderr
    f.write_bytes(old.rstrip(b'\r\n'))
    out_no_newline,_=run('no_final_newline')
    assert rows(out_no_newline/'equity.csv')[-1]['snapshot_ms']==str(10_000*step)
    write(f,[10]*8)
    run('bad_windows',2,2,1000,0,0,good=False)
    run('bad_fee',1,2,1000,-1,0,good=False)
print('PASS: next-open/no look-ahead, hand-calculated fills and equity, costs, drawdown, benchmark, last-bar signals, input validation, and no overwrite.')
