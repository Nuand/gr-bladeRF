#!/usr/bin/env python
# -*- coding: utf-8 -*-
#
# Copyright 2021 Nuand LLC.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#

import bladeRF_python
from gnuradio import gr, gr_unittest
# from gnuradio import blocks
from bladeRF_python import source, range_t, meta_range_t, freq_range_t, gain_range_t

class qa_source(gr_unittest.TestCase):

    def setUp(self):
        self.tb = gr.top_block()

    def tearDown(self):
        self.tb = None

    def test_version(self):
        self.assertRegex(bladeRF_python.__version__,
                         r"^\d+\.\d+\.\d+\.\d+(?:-rc\d+)?$")

    def test_missing_channel_count(self):
        with self.assertRaisesRegex(RuntimeError, "Missing nchan"):
            source()

    def test_range(self):
        single = range_t(4)
        self.assertEqual((single.start(), single.stop(), single.step()), (4, 4, 0))
        stepped = range_t(2, 8, 2)
        self.assertEqual((stepped.start(), stepped.stop(), stepped.step()), (2, 8, 2))
        self.assertEqual(stepped.to_pp_string(), "(2, 8, 2)")
        with self.assertRaises(RuntimeError):
            range_t(8, 2)

    def test_range_progress(self):
        with self.assertRaisesRegex(RuntimeError, "step"):
            range_t(0, 1, -1)
        with self.assertRaisesRegex(RuntimeError, "step"):
            meta_range_t(2**53 - 1, 2**53 + 2, 1).values()
        self.assertEqual(meta_range_t(2**53 - 1, 2**53, 1).values(), [2**53 - 1, 2**53])
        self.assertEqual(meta_range_t(0, 1, 0).values(), [0, 1])

    def test_meta_range(self):
        ranges = meta_range_t(2, 8, 2)
        ranges.append(range_t(12, 14, 2))
        self.assertEqual((ranges.start(), ranges.stop(), ranges.step()), (2, 14, 2))
        self.assertEqual(ranges.values(), [2, 4, 6, 8, 12, 14])
        self.assertEqual(ranges.clip(3.1, clip_step=True), 4)
        self.assertEqual(ranges.clip(10.5), 12)
        self.assertEqual(ranges.clip(-1), 2)
        self.assertEqual(ranges.clip(20), 14)
        self.assertEqual(len(ranges), 2)
        self.assertEqual(ranges[1].start(), 12)
        self.assertEqual(list(ranges)[0].stop(), 8)
        self.assertIs(freq_range_t, meta_range_t)
        self.assertIs(gain_range_t, meta_range_t)

    def test_clip_partial_step(self):
        ranges = meta_range_t(0, 10, 6)
        self.assertEqual(ranges.values(), [0, 6])
        self.assertEqual(ranges.clip(10, True), 6)
        self.assertEqual(ranges.clip(11, True), 6)
        self.assertEqual(ranges.clip(11), 10)
        ranges.append(range_t(13, 15, 4))
        self.assertEqual(ranges.clip(10, True), 13)
        self.assertEqual(ranges.clip(11, True), 13)
        self.assertEqual(ranges.clip(15, True), 13)
        rates = meta_range_t(6.25e6, 30.72e6, 7.68e6)
        rates.append(range_t(30.72e6, 122.88e6, 30.72e6))
        self.assertIn(30.72e6, rates.values())
        self.assertEqual(rates.clip(30.72e6, True), 30.72e6)
        self.assertEqual(rates.clip(30.5e6, True), 30.72e6)
        self.assertEqual(rates.clip(29.5e6, True), 29.29e6)
        decimal = meta_range_t(0, 0.3, 0.1)
        self.assertEqual(decimal.values(max_values=4), [0, 0.1, 0.2, 0.3])
        self.assertEqual(decimal.clip(0.3, True), decimal.values()[-1])
        with self.assertRaisesRegex(ValueError, "max_values"):
            decimal.values(max_values=3)
        decimal = meta_range_t(0, 0.7, 0.1)
        self.assertEqual(decimal.clip(0.7, True), decimal.values()[-1])
        self.assertEqual(decimal.clip(1, True), decimal.values()[-1])
        shifted = meta_range_t(0.2, 0.3, 0.1)
        self.assertEqual(shifted.clip(1, True), 0.3)
        self.assertEqual(shifted.values(max_values=2), [0.2, 0.3])
        crossing = meta_range_t(-0.7, 0.7, 0.1)
        self.assertEqual(crossing.clip(1, True), crossing.values()[-1])
        near = meta_range_t(-0.7, 0.6999999999, 0.1)
        self.assertAlmostEqual(near.clip(1, True), 0.6)
        self.assertEqual(near.clip(1, True), near.values()[-1])

    def test_large_range(self):
        ranges = meta_range_t(0, 4, 2)
        ranges.append(range_t(7, 8))
        self.assertEqual(ranges.values(max_values=5), [0, 2, 4, 7, 8])
        with self.assertRaisesRegex(ValueError, "max_values"):
            ranges.values(max_values=4)
        with self.assertRaisesRegex(ValueError, "max_values"):
            freq_range_t(70e6, 6e9, 2).values()

    def test_empty_meta_range(self):
        ranges = meta_range_t()
        self.assertEqual(ranges.values(), [])
        with self.assertRaises(RuntimeError):
            ranges.start()


if __name__ == '__main__':
    gr_unittest.run(qa_source)
