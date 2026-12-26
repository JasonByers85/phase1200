"""Run only on disposable copies, including the project save tests."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as work:
    for name in ('First Light', 'First Light - Arrangement', 'Jungle Pads'):
        shutil.copyfile(root/'demos'/(name+'.phase.json'), Path(work)/(name+'.phase.json'))
    subprocess.run([root/'build/phase1200', '--selftest'], cwd=work, check=True,
                   env=dict(os.environ, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy'))
