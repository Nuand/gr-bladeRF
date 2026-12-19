#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright 2026 Nuand LLC.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#

from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock
import sys
import unittest

from gnuradio import gr
from gnuradio.grc.core.platform import Platform


class qa_bladerf_blocks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.platform = Platform(gr.version(), prefs=gr.prefs())
        blocks_path = Path(gr.prefix()) / "share/gnuradio/grc/blocks"
        builtins = list(blocks_path.glob("*.workflow.yml")) + list(blocks_path.glob("options.block.yml"))
        cls.platform.build_library([str(path) for path in builtins] + [str(GENERATED_PATH)])

    def test_enum_values(self):
        for kind in ("source", "sink"):
            block = self.platform.make_flow_graph().new_block("bladeRF_" + kind)
            for key, param in block.params.items():
                if param.dtype == "enum":
                    with self.subTest(kind=kind, param=key):
                        self.assertIsInstance(param.get_value(), str)
                        self.assertTrue(all(isinstance(value, str) for value in param.options))

    def test_clock_output_roundtrip(self):
        for kind in ("source", "sink"):
            for choice in ("False", "True"):
                with self.subTest(kind=kind, choice=choice):
                    graph = self.platform.make_flow_graph()
                    block = graph.new_block("bladeRF_" + kind)
                    block.params["id"].set_value("dut")
                    block.params["sample_rate"].set_value("6000000")
                    block.params["out_clk"].set_value(choice)
                    data = block.export_data()
                    block.import_data(**data)
                    graph.rewrite()
                    self.assertEqual(block.params["out_clk"].get_value(), choice)
                    constructor = Mock(return_value=Mock())
                    exec("self.dut = " + block.templates.render("make"), {
                        "self": SimpleNamespace(),
                        "bladeRF": SimpleNamespace(source=constructor, sink=constructor),
                    })
                    args = dict(item.split("=", 1) for item in constructor.call_args.kwargs["args"].split(","))
                    self.assertEqual(args["out_clk"], choice)

    def test_cross_loopback_defaults(self):
        path = Path(__file__).resolve().parents[1] / "apps/bladerf_cross_loopback.grc"
        graph = self.platform.parse_flow_graph(str(path))
        params = {b["name"]: b["parameters"] for b in graph["blocks"]}
        tx = params["bladeRF_sink_0"]
        rx = params["bladeRF_source_0"]
        self.assertNotEqual(tx["device_id"], rx["device_id"])
        for radio in (tx, rx):
            self.assertEqual(radio["nchan"], "2")
            self.assertEqual(radio["in_clk"], "ONBOARD")
            self.assertFalse(radio.get("fpga_image"))
            self.assertEqual(radio["fpga_reload"], "False")
        for i in (0, 1):
            self.assertEqual(tx[f"gain{i}"], f"tx{i+1}_gain")
            self.assertEqual(rx[f"gain{i}"], f"rx{i+1}_gain")
            gain = params[tx[f"gain{i}"]]
            self.assertEqual(float(gain["start"]), -23)
            self.assertEqual(float(gain["value"]), -23)
            self.assertEqual(float(gain["stop"]), 0)

    def test_sample_format_labels(self):
        for kind in ("source", "sink"):
            graph = self.platform.make_flow_graph()
            block = graph.new_block("bladeRF_" + kind)
            param = block.params["sample_format"]
            self.assertEqual(param.get_value(), "16bit")
            self.assertEqual(param.options, {
                "16bit": "SC16_Q11",
                "8bit": "SC8_Q7",
                "16bit_packed": "SC16_Q11_PACKED",
            })
            for key in param.options:
                param.set_value(key)
                block.import_data(**block.export_data())
                graph.rewrite()
                self.assertIn('",sample_format=" + ' + repr(key), block.templates.render("make"))

    def test_fpga_file_picker(self):
        for kind in ("source", "sink"):
            graph = self.platform.make_flow_graph()
            block = graph.new_block("bladeRF_" + kind)
            self.assertEqual(block.params["fpga_image"].dtype, "file_open")
            block.params["id"].set_value("dut")
            block.params["sample_rate"].set_value("6000000")
            for path, reload in (("", "False"), ("/tmp/FPGA images/hosted.rbf", "True")):
                block.params["fpga_image"].set_value(path)
                block.params["fpga_reload"].set_value(reload)
                block.import_data(**block.export_data())
                graph.rewrite()
                make = block.templates.render("make")
                self.assertIn('",fpga=" + str(' + repr(path) + ')', make)
                self.assertIn('",fpga-reload=" + ' + repr(reload), make)
            block.params["fpga_image"].set_value(r"/tmp/board's A, B\hosted.rbf")
            graph.rewrite()
            constructor = Mock(return_value=Mock())
            exec("self.dut = " + block.templates.render("make"), {
                "self": SimpleNamespace(),
                "bladeRF": SimpleNamespace(source=constructor, sink=constructor),
            })
            self.assertIn(r",fpga=/tmp/board\'s A\, B\\hosted.rbf,fpga-reload=True",
                          constructor.call_args.kwargs["args"])

    def test_tx_metadata_modes(self):
        graph = self.platform.make_flow_graph()
        sink = graph.new_block("bladeRF_sink")
        sink.params["id"].set_value("dut")
        sink.params["sample_rate"].set_value("6000000")
        self.assertNotIn("continuous", graph.new_block("bladeRF_source").params["metadata"].options)
        for mode in ("False", "True", "continuous"):
            self.assertIn(mode, sink.params["metadata"].options)
            sink.params["metadata"].set_value(mode)
            sink.import_data(**sink.export_data())
            graph.rewrite()
            self.assertIn('",metadata=" + ' + repr(mode), sink.templates.render("make"))

    def test_gain_calibration(self):
        for kind in ("source", "sink"):
            graph = self.platform.make_flow_graph()
            block = graph.new_block("bladeRF_" + kind)
            block.params["id"].set_value("dut")
            block.params["sample_rate"].set_value("6000000")
            dut = Mock()
            constructor = Mock(return_value=dut)
            scope = {"self": SimpleNamespace(),
                     "bladeRF": SimpleNamespace(source=constructor, sink=constructor)}
            graph.rewrite()
            exec("self.dut = " + block.templates.render("make"), scope)
            dut.load_gain_calibration.assert_not_called()
            dut.enable_gain_calibration.assert_not_called()

            path = "/tmp/radio A, calibration.tbl"
            block.params["gain_calibration_en0"].set_value("True")
            block.params["gain_calibration_file0"].set_value(path)
            block.params["gain_calibration_en1"].set_value("True")
            graph.rewrite()
            dut.reset_mock()
            exec("self.dut = " + block.templates.render("make"), scope)
            dut.load_gain_calibration.assert_called_once_with(path, 0)
            names = [call[0] for call in dut.method_calls]
            self.assertLess(names.index("set_antenna"), names.index("load_gain_calibration"))
            self.assertLess(names.index("load_gain_calibration"), names.index("set_gain"))

            block.params["nchan"].set_value("2")
            block.params["gain_calibration_en1"].set_value("calibrate")
            graph.rewrite()
            dut.reset_mock()
            scope["calibrate"] = False
            exec("self.dut = " + block.templates.render("make"), scope)
            dut.load_gain_calibration.assert_called_with("", 1)
            dut.enable_gain_calibration.assert_called_once_with(False, 1)
            callback = next(call for call in block.templates.render("callbacks")
                            if call.startswith("enable_gain_calibration(calibrate"))
            exec("dut." + callback, {"dut": dut, "calibrate": True})
            dut.enable_gain_calibration.assert_called_with(True, 1)
            self.assertEqual(dut.load_gain_calibration.call_count, 2)

    def test_automatic_gain(self):
        for automatic in (True, False):
            graph = self.platform.make_flow_graph()
            block = graph.new_block("bladeRF_source")
            block.params["id"].set_value("dut")
            block.params["sample_rate"].set_value("6000000")
            block.params["gain_mode0"].set_value(str(automatic))
            graph.rewrite()
            dut = Mock()
            exec("self.dut = " + block.templates.render("make"), {
                "self": SimpleNamespace(),
                "bladeRF": SimpleNamespace(source=Mock(return_value=dut)),
            })
            dut.set_gain_mode.assert_called_once_with(automatic, 0)
            self.assertEqual(dut.set_gain.called, not automatic)
            callback = next(call for call in block.templates.render("callbacks")
                            if call.startswith("set_gain(") and ", 0)" in call)
            dut.reset_mock()
            exec("dut." + callback, {"dut": dut})
            self.assertEqual(dut.set_gain.called, not automatic)

    def test_timeout(self):
        for kind in ("source", "sink"):
            graph = self.platform.make_flow_graph()
            block = graph.new_block("bladeRF_" + kind)
            self.assertIn("stream_timeout", block.params)
            self.assertEqual(block.params["stream_timeout"].get_value(), "3000")
            block.params["stream_timeout"].set_value("20000")
            block.params["id"].set_value("dut")
            block.params["sample_rate"].set_value("6000000")
            graph.rewrite()
            constructor = Mock(return_value=Mock())
            exec("self.dut = " + block.templates.render("make"), {
                "self": SimpleNamespace(),
                "bladeRF": SimpleNamespace(source=constructor, sink=constructor),
            })
            args = dict(item.split("=", 1) for item in constructor.call_args.kwargs["args"].split(","))
            self.assertEqual(args["stream_timeout"], "20000")
            for timeout in ("0", "-1", "4294967296", "1", "20000"):
                with self.subTest(kind=kind, timeout=timeout):
                    block.params["stream_timeout"].set_value(timeout)
                    graph.rewrite()
                    graph.validate()
                    self.assertEqual(any("stream_timeout" in message for message in
                                         block.get_error_messages()),
                                     not 0 < int(timeout) <= 4294967295)

    def test_reference_clock_default(self):
        for kind in ("source", "sink"):
            graph = self.platform.make_flow_graph()
            block = graph.new_block("bladeRF_" + kind)
            graph.rewrite()
            self.assertEqual(block.params["ref_clk"].evaluate(), 10000000)

    def test_single_channel(self):
        for kind, prefix in (("source", "RX"), ("sink", "TX")):
            graph = self.platform.make_flow_graph()
            block = graph.new_block("bladeRF_" + kind)
            block.params["id"].set_value("dut")
            block.params["sample_rate"].set_value("6000000")
            selector = block.params[prefix.lower() + "_channel"]
            self.assertEqual(selector.get_value(), prefix + "1")
            for channel in (prefix + "1", prefix + "2"):
                selector.set_value(channel)
                graph.rewrite()
                self.assertEqual(selector.hide, "none")
                dut = Mock()
                exec("self.dut = " + block.templates.render("make"), {
                    "self": SimpleNamespace(),
                    "bladeRF": SimpleNamespace(**{kind: Mock(return_value=dut)}),
                })
                dut.set_antenna.assert_called_once_with(channel, 0)
                self.assertEqual(dut.method_calls[0][0], "set_antenna")

            block.params["nchan"].set_value("2")
            graph.rewrite()
            self.assertEqual(selector.hide, "all")
            self.assertNotIn("set_antenna", block.templates.render("make"))
            self.assertEqual(set(block.params) & {"rx_channel", "tx_channel"}, {selector.key})

    def test_stream_ports(self):
        for kind in ("source", "sink"):
            for channels in ("1", "2"):
                with self.subTest(kind=kind, channels=channels):
                    graph = self.platform.make_flow_graph()
                    block = graph.new_block("bladeRF_" + kind)
                    block.params["nchan"].set_value(channels)
                    block.params["sample_rate"].set_value("6000000")
                    graph.rewrite()
                    ports = block.active_sources if kind == "source" else block.active_sinks
                    streams = [port for port in ports if port.domain == "stream"]
                    self.assertEqual(len(streams), int(channels))
                    self.assertTrue(all(port.dtype == "complex" for port in streams))

if __name__ == "__main__":
    GENERATED_PATH = Path(sys.argv.pop(1)).resolve()
    unittest.main()
