#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright 2026 Nuand LLC.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#

import warnings


class SharedClock:
    """Switch two independent bladeRF micros with provider CLKOUT wired to follower CLKIN."""

    def __init__(self, top_block, provider, follower):
        self.tb = top_block
        self.provider = provider
        self.follower = follower
        self.shared = False
        self.disconnected = False

    def _apply(self, shared):
        try:
            if shared:
                self.provider.set_clock_output(True)
                self.follower.set_clock_select("EXTERNAL")
            else:
                self.follower.set_clock_select("ONBOARD")
                self.provider.set_clock_output(False)
        except RuntimeError as error:
            # BLADERF_THROW_STATUS exposes BLADERF_ERR_NODEV as a numeric suffix.
            if not str(error).endswith("(-7)"):
                raise
            self.disconnected = True
            self.shared = None
            raise RuntimeError(
                f"USB radio disconnected. Flowgraph stopped. {error}\n"
                "Clock state is unknown. CLKOUT may still be enabled. "
                "Check the radio assignments and clock cable before restarting."
            ) from error

    def _restart(self, shared):
        self._apply(shared)
        self.tb.start()
        if not self.provider.stream_running or not self.follower.stream_running:
            raise RuntimeError("A bladeRF stream failed to start.")

    def select(self, shared):
        if self.shared is None:
            raise RuntimeError("Clock state is unknown. Reopen both radios.")
        if shared == self.shared:
            return
        self.tb.stop()
        self.tb.wait()
        try:
            self._restart(shared)
        except RuntimeError as error:
            if self.disconnected:
                raise
            try:
                self.tb.stop()
                self.tb.wait()
                self._restart(self.shared)
            except RuntimeError as recovery:
                self.shared = None
                self.tb.stop()
                self.tb.wait()
                raise RuntimeError(f"{error}. Recovery failed ({recovery}). Flowgraph stopped.") from recovery
            raise
        self.shared = shared

    def restore(self):
        """Return to independent clocks after the flowgraph has stopped."""
        if self.shared is not False and not self.disconnected:
            try:
                self._apply(False)
            except RuntimeError as error:
                warnings.warn(f"Could not restore independent clocks. {error}", RuntimeWarning)
                return
            self.shared = False

    def bind(self, name="shared_clock"):
        """Connect a QT GUI Chooser with Independent (0) and Shared (1) buttons."""
        from PyQt5 import Qt

        buttons = getattr(self.tb, f"_{name}_button_group")
        setter = getattr(self.tb, f"set_{name}")
        buttons.button(1).setToolTip("Connect provider CLKOUT to follower CLKIN before sharing.")

        def switch(index):
            try:
                self.select(bool(index))
            except RuntimeError as error:
                if self.shared is None:
                    for button in buttons.buttons():
                        button.setEnabled(False)
                else:
                    setter(int(self.shared))
                Qt.QMessageBox.warning(self.tb, "Clock switch failed", str(error))

        buttons.buttonClicked[int].connect(switch)
