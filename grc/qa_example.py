#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright 2026 Nuand LLC.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from gnuradio import gr


source = Path(__file__).resolve().parents[1]
blocks = Path(sys.argv[1])
binding = Path(sys.argv[2])
example = sys.argv[3]
with tempfile.TemporaryDirectory() as tmp:
    output = Path(tmp)
    package = output / "bladeRF"
    package.mkdir()
    shutil.copy(source / "python/__init__.py", package)
    shutil.copy(source / "python/shared_clock.py", package)
    shutil.copy(binding, package)
    if not (blocks / "bladeRF_source.block.yml").is_file():
        sys.exit("Build the GRC block definitions before compiling the examples")
    env = dict(os.environ, PYTHONPATH=os.pathsep.join([tmp, *sys.path]),
               GRC_BLOCKS_PATH=str(Path(gr.prefix()) / "share/gnuradio/grc/blocks"),
               GR_CONF_GRC_LOCAL_BLOCKS_PATH="", GR_CONF_GRC_GLOBAL_BLOCKS_PATH=str(blocks),
               GRC_HIER_PATH=tmp, XDG_CACHE_HOME=tmp, XDG_STATE_HOME=tmp)
    subprocess.run(["grcc", "-o", tmp, str(source / "apps" / (example + ".grc"))],
                   cwd=tmp, env=env, check=True)
    subprocess.run([sys.executable, "-c", "import runpy, sys\nfrom bladeRF import source, sink, SharedClock\n"
                    "runpy.run_path(sys.argv[1])", example + ".py"],
                   cwd=tmp, env=env, check=True)
