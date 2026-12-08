#!/usr/bin/env python3
"""Prove the bootstrap isolation test rejects a real 440 Hz microphone leak.

Each negative control uses actual paired runtime processes, real transport and
synthetic device callbacks. Only the fake output backend injects the fault.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

harness = Path(__file__).with_name('engine_bootstrap_test.py')
for sink in ('win-mic-sink', 'mac-mic-sink'):
    with tempfile.TemporaryDirectory(prefix='san-audisco-tone-leak-') as tmp:
        marker = Path(tmp) / 'tone-requested'
        env = dict(os.environ, BRIDGE_FAKE_TONE_LEAK_MARKER=str(marker),
                   BRIDGE_FAKE_TONE_LEAK_SINK=sink)
        result = subprocess.run([sys.executable, str(harness), sys.argv[1]],
            env=env, capture_output=True, text=True, timeout=25)
        assert marker.exists(), ('Fault injection never reached tone request', result.stdout, result.stderr)
        assert result.returncode != 0, ('Isolation test accepted a microphone leak', sink)
        assert 'Diagnostic tone leaked into microphone' in result.stderr and repr(sink) in result.stderr, (sink, result.stdout, result.stderr)
        print('PASS isolation test rejects injected 440 Hz leakage into', sink, flush=True)
