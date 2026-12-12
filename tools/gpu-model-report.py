#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Unified Adreno & Mali GPU bring-up reporter; delegates to tools/adreno-model-report.py."""

import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = importlib.util.spec_from_file_location("adreno_model_report", os.path.join(HERE, "adreno-model-report.py"))
_mod = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(_mod)

if __name__ == "__main__":
    sys.exit(_mod.main())
