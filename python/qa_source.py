#!/usr/bin/env python
# -*- coding: utf-8 -*-
#
# Copyright 2021 Nuand LLC.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#

from gnuradio import gr, gr_unittest
# from gnuradio import blocks
from bladeRF_python import source, range_t, meta_range_t, freq_range_t, gain_range_t

class qa_source(gr_unittest.TestCase):

    def setUp(self):
        self.tb = gr.top_block()

    def tearDown(self):
        self.tb = None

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

    def test_empty_meta_range(self):
        ranges = meta_range_t()
        self.assertEqual(ranges.values(), [])
        with self.assertRaises(RuntimeError):
            ranges.start()


if __name__ == '__main__':
    gr_unittest.run(qa_source)
