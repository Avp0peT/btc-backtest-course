"""Optional online data preparation. C++ execution itself stays offline."""
import argparse
import csv
import hashlib
import io
import pathlib
import urllib.request
import zipfile

BASE = 'https://data.binance.vision/data/spot/monthly/klines/BTCUSDT/15m/'
ARCHIVES = {
    '2025-01': ('e2070d7dfd1ad7ade38589fdaa44366f9bd686fa750259a56b39111f7f49ae73', 1735689600000, 2976),
    '2025-02': ('75b92f4005f40dc8f9bb6ac2f48edef0e1fbd3d9603709b25355d11a76bde949', 1738368000000, 2688),
}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('month', choices=ARCHIVES)
    p.add_argument('output', type=pathlib.Path)
    p.add_argument('--archive', type=pathlib.Path, help='Use an already saved source zip; never contact the network')
    args = p.parse_args()
    digest, start, count = ARCHIVES[args.month]
    name = f'BTCUSDT-15m-{args.month}'
    if args.archive:
        buf = args.archive.read_bytes()
    else:
        with urllib.request.urlopen(BASE+name+'.zip', timeout=20) as f:
            buf = f.read(2_000_001)
    if len(buf)>2_000_000 or hashlib.sha256(buf).hexdigest()!=digest:
        raise SystemExit('Archive differs from the pinned SHA-256; no output written.')
    out = []
    with zipfile.ZipFile(io.BytesIO(buf)) as z, z.open(name+'.csv') as member:
        for i, row in enumerate(csv.reader(io.TextIOWrapper(member, encoding='utf-8'))):
            if len(row)!=12 or i>=count:
                raise SystemExit('Unexpected source layout.')
            stamp = int(row[0])
            expected = start+900000*i
            if stamp!=1000*expected or int(row[6])!=1000*(expected+900000)-1:
                raise SystemExit('Unexpected timestamp or interval.')
            out.append((expected,*row[1:5]))
    if len(out)!=count:
        raise SystemExit('Incomplete source month.')
    with args.output.open('x', newline='', encoding='utf-8') as f:
        writer=csv.writer(f)
        writer.writerow(('open_time_ms','open','high','low','close'))
        writer.writerows(out)
    print(f'{args.output}: {count} candles; verified archive {digest}')

if __name__=='__main__':
    main()
