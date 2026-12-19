#
# Copyright 2008,2009 Free Software Foundation, Inc.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#

# The presence of this file turns this directory into a Python package

'''
This is the GNU Radio BLADERF module. Place your Python package
description here (python/__init__.py).
'''
import os

# import pybind11 generated symbols into the bladeRF namespace
try:
    # this might fail if the module is python-only
    from .bladeRF_python import *
    from .bladeRF_python import __version__
except ModuleNotFoundError:
    pass

from .shared_clock import SharedClock
