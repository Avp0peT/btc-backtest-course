"""Exercise the documented default CLI and the independent default-parameter oracle."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
source = root / "data" / "demo_synthetic.csv"
with tempfile.TemporaryDirectory() as directory:
    output = Path(directory) / "out-demo"
    subprocess.run([Path(sys.argv[1]).resolve(), source, output], check=True)
    subprocess.run([sys.executable, root / "tests/reference.py", source, output], check=True)
