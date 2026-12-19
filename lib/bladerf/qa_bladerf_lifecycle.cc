/* -*- c++ -*- */
/*
 * Copyright 2026 Nuand LLC
 *
 * GNU Radio is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 *
 * GNU Radio is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with GNU Radio; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */

#include "bladerf_common.h"
#include "bladerf_sink_c.h"
#include "bladerf_source_c.h"
#include <bladeRF/source.h>
#include <bladeRF/sink.h>
#include <gnuradio/blocks/message_debug.h>
#include <gnuradio/blocks/message_strobe.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <future>
#include <thread>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <gnuradio/blocks/null_sink.h>
#include <gnuradio/blocks/null_source.h>
#include <gnuradio/blocks/vector_source.h>
#include <gnuradio/top_block.h>
#include <iostream>
#include <map>
#include <stdexcept>

struct bladerf {
  bladerf_feature feature;
  unsigned int instance;
};
static unsigned int opens, closes, disable_calls, sync_calls;
static unsigned int allocation_failure;
static bool fail_allocations;
static unsigned int allocations, arm_calls, fire_calls, disarm_calls;
static std::atomic<unsigned int> armed;
static unsigned int driving;
static bool reject_disarm;
static bool slave_fired, slave_released, reject_tx_disable, signal_query;
static std::promise<void> queried;
static std::atomic<bool> slave_queued;
static int trigger_query_status;
static bool wait_for_trigger, gated_rate;
static std::promise<void> rx_admitted, rate_waiting, pin_fired, rx_finished;
static unsigned int tx1_samples, tx2_samples;
static int trigger_init_status, trigger_arm_status, trigger_fire_status,
    trigger_disarm_status, bandwidth_read_status;
static bladerf_channel trigger_fail_channel = BLADERF_CHANNEL_INVALID;
static bool sample_pattern;
static unsigned int sample_errors, transmitted_samples;
static int feature_status, sync_status, receive_status, transmit_status,
    disable_status;
static int receive_count = -1;
static bool remove_on_work, removed, fail_disable_once;
static std::atomic<unsigned int> enabled, stream_calls, channel_count_delay_ms;
static int bandwidth_status;
static bladerf_bandwidth bandwidth = 56000000;
static bladerf_channel fail_channel = BLADERF_CHANNEL_INVALID;
static bool pause_enable, pause_tagged;
static std::promise<void> tagged_started, resume_tagged;
static std::promise<void> enabling, resume_enable;
static bladerf_channel reject_disable = BLADERF_CHANNEL_INVALID;
static bladerf_format configured_format;
static unsigned packed_count;
static bladerf_channel_layout configured_layout;
static bool capture_samples, capture_tagged;
static unsigned int burst_starts, burst_ends;
static std::vector<uint32_t> tx_flags;
static std::chrono::steady_clock::time_point tx_delivery;
static bool tx_truncated, fail_rate_read;
static bool measure_drain, pace_bursts, fail_after_rate, missing_rate;
static unsigned drain_rate = 1000000, rate_writes;
static bool pause_rate_transfer, await_stop, at_maximum;
static std::promise<void> draining;
static std::promise<void> transfer_admitted, resume_rate_transfer;
static unsigned int raw_pending, tagged_pending;
static unsigned int error_rate_reads;
static bladerf_sink_c *switch_sink;
static bool refused_switch;
static unsigned fail_tx_at, feature_calls;
static std::vector<int16_t> captured_samples;
static unsigned int trigger_init_calls;
static struct bladerf_version runtime_version = {2, 6, 1, "fixture"};
static bladerf_tuning_mode tuning = BLADERF_TUNING_MODE_HOST;
int bladerf_get_tuning_mode(struct bladerf *, bladerf_tuning_mode *mode) {
  *mode = tuning;
  return 0;
}
static struct bladerf_version fpga_version = {0, 16, 1, "fixture"};
static std::string fpga_path;
static int fpga_status;
static unsigned int configured_timeout, transfer_timeout;

extern "C" {
static gr::sync_block *standby;
static bool standby_started;
size_t volk_get_alignment() {
  if (standby) {
    auto *block = standby;
    standby = nullptr;
    standby_started = block->start();
  }
  return 64;
}
void *volk_malloc(size_t size, size_t alignment) {
  if (fail_allocations || (allocation_failure != 0 && --allocation_failure == 0)) {
    return NULL;
  }
  void *memory = NULL;
  if (posix_memalign(&memory, alignment, size) != 0) {
    return NULL;
  }
  ++allocations;
  return memory;
}
void volk_free(void *memory) {
  if (memory != NULL) {
    --allocations;
  }
  std::free(memory);
}
int bladerf_get_device_list(struct bladerf_devinfo **devices) {
  static bladerf_devinfo info{};
  *devices = &info;
  return 1;
}
void bladerf_free_device_list(struct bladerf_devinfo *) {}
int bladerf_open_with_devinfo(struct bladerf **dev, struct bladerf_devinfo *info) {
  *dev = new bladerf{BLADERF_FEATURE_DEFAULT, info->instance};
  ++opens;
  return 0;
}
void bladerf_close(struct bladerf *dev) {
  delete dev;
  ++closes;
}
static const char *board_name = "bladerf2";
const char *bladerf_get_board_name(struct bladerf *) { return board_name; }
size_t bladerf_get_channel_count(struct bladerf *, bladerf_direction) {
  std::this_thread::sleep_for(std::chrono::milliseconds(channel_count_delay_ms.load()));
  return 2;
}
int bladerf_get_devinfo(struct bladerf *dev, struct bladerf_devinfo *info) {
  bladerf_init_devinfo(info);
  info->instance = dev->instance;
  return 0;
}
int bladerf_get_serial(struct bladerf *, char *serial) {
  std::strcpy(serial, "00000000000000000000000000000001");
  return 0;
}
bladerf_dev_speed bladerf_device_speed(struct bladerf *) { return BLADERF_DEVICE_SPEED_SUPER; }
int bladerf_fw_version(struct bladerf *, struct bladerf_version *version) {
  *version = {2, 6, 1, "fixture"};
  return 0;
}
void bladerf_version(struct bladerf_version *version) {
  *version = runtime_version;
}
int bladerf_fpga_version(struct bladerf *, struct bladerf_version *version) {
  *version = fpga_version;
  return 0;
}
int bladerf_is_fpga_configured(struct bladerf *) { return 1; }
static std::map<unsigned, bladerf_clock_select> inputs;
static std::map<unsigned, bool> outputs;
static bool clock_stuck;
static bool clock_read_error;
static unsigned external_selections;
static std::chrono::steady_clock::time_point output_enabled, external_selected;
int bladerf_set_clock_select(struct bladerf *dev, bladerf_clock_select input) {
  if (input == CLOCK_SELECT_EXTERNAL) {
    ++external_selections;
    external_selected = std::chrono::steady_clock::now();
  }
  if (!clock_stuck) inputs[dev->instance] = input;
  return 0;
}
int bladerf_get_clock_select(struct bladerf *dev, bladerf_clock_select *input) {
  if (clock_read_error && inputs[dev->instance] == CLOCK_SELECT_EXTERNAL) return BLADERF_ERR_IO;
  *input = inputs[dev->instance];
  return 0;
}
int bladerf_set_clock_output(struct bladerf *dev, bool enable) {
  if (clock_stuck) return BLADERF_ERR_IO;
  if (enable) output_enabled = std::chrono::steady_clock::now();
  outputs[dev->instance] = enable;
  return 0;
}
int bladerf_get_clock_output(struct bladerf *dev, bool *enable) {
  *enable = outputs[dev->instance];
  return 0;
}
int bladerf_load_fpga(struct bladerf *, const char *path) {
  fpga_path = path;
  if (fpga_status) return fpga_status;
  drain_rate = 30720000;
  return 0;
}
int bladerf_set_loopback(struct bladerf *, bladerf_loopback) { return 0; }
static unsigned int mux_writes;
static gr::sync_block *prepared_rx;
static bool started_during_init;
int bladerf_set_rx_mux(struct bladerf *, bladerf_rx_mux) {
  if (prepared_rx) {
    started_during_init = prepared_rx->start();
    prepared_rx = nullptr;
  }
  ++mux_writes;
  return 0;
}
static bool pause_trigger_init;
static std::promise<void> trigger_started, resume_trigger;
int bladerf_trigger_init(struct bladerf *, bladerf_channel channel,
                         bladerf_trigger_signal signal,
                         struct bladerf_trigger *trigger) {
  ++trigger_init_calls;
  if (channel != BLADERF_CHANNEL_RX(0) && channel != BLADERF_CHANNEL_TX(0)) {
    return BLADERF_ERR_INVAL;
  }
  *trigger = {};
  trigger->channel = channel;
  trigger->signal = signal;
  if (pause_trigger_init) {
    trigger_started.set_value();
    resume_trigger.get_future().wait();
  }
  if (driving & (1u << channel)) trigger->role = BLADERF_TRIGGER_ROLE_MASTER;
  return trigger_init_status;
}
int bladerf_trigger_arm(struct bladerf *, const struct bladerf_trigger *trigger,
                        bool arm, uint64_t, uint64_t) {
  if (!arm && reject_disarm) return BLADERF_ERR_IO;
  if (!arm && (driving & (1u << trigger->channel)) && BLADERF_CHANNEL_IS_TX(trigger->channel) &&
      std::chrono::steady_clock::now() < tx_delivery)
    tx_truncated = true;
  if (!arm && slave_queued && !slave_fired && enabled && !driving) slave_released = true;
  if (!arm && (driving & (1u << trigger->channel)) &&
      (armed & (1u << BLADERF_CHANNEL_TX(0))) && std::chrono::steady_clock::now() < tx_delivery)
    tx_truncated = true;
  if (trigger->role == BLADERF_TRIGGER_ROLE_MASTER) {
    driving |= 1u << trigger->channel;
  } else {
    driving &= ~(1u << trigger->channel);
  }
  if (arm) {
    ++arm_calls;
    armed |= 1u << trigger->channel;
    if (trigger->channel == trigger_fail_channel) {
      return trigger_arm_status;
    }
  } else {
    ++disarm_calls;
    armed &= ~(1u << trigger->channel);
    if (trigger_disarm_status == BLADERF_ERR_NODEV) {
      armed = enabled = 0;
    }
    return trigger_disarm_status;
  }
  return 0;
}
int bladerf_trigger_state(struct bladerf *, const struct bladerf_trigger *trigger, bool *is_armed,
                          bool *fired, bool *requested, uint64_t *, uint64_t *) {
  if (!is_armed || !fired || !requested) return BLADERF_ERR_INVAL;
  *is_armed = armed & (1u << trigger->channel);
  *requested = false;
  *fired = slave_fired || driving;
  if (signal_query) {
    signal_query = false;
    queried.set_value();
  }
  return trigger_query_status;
}
int bladerf_trigger_fire(struct bladerf *, const struct bladerf_trigger *) {
  ++fire_calls;
  if (gated_rate) pin_fired.set_value();
  return trigger_fire_status;
}
int bladerf_enable_feature(struct bladerf *dev, bladerf_feature feature, bool) {
  ++feature_calls;
  dev->feature = feature;
  return feature_status;
}
static std::map<bladerf_channel, std::string> calibration_files;
static std::array<bool, 4> calibrated;
static std::array<bladerf_frequency, 4> frequencies;
int bladerf_get_frequency_range(struct bladerf *, bladerf_channel, const bladerf_range **range) {
  static const bladerf_range limits{70000000, 6000000000, 1, 1};
  *range = &limits;
  return 0;
}
int bladerf_set_frequency(struct bladerf *, bladerf_channel ch, bladerf_frequency freq) {
  frequencies.at(ch) = freq;
  return 0;
}
int bladerf_get_frequency(struct bladerf *, bladerf_channel ch, bladerf_frequency *freq) {
  *freq = frequencies.at(ch);
  return 0;
}
static int gain_read_status;
static std::array<bladerf_gain_mode, 4> gain_modes;
int bladerf_get_gain_mode(struct bladerf *, bladerf_channel ch, bladerf_gain_mode *mode) {
  *mode = gain_modes.at(ch);
  return 0;
}
int bladerf_set_gain_mode(struct bladerf *, bladerf_channel ch, bladerf_gain_mode mode) {
  gain_modes.at(ch) = mode;
  return 0;
}
static std::atomic<bool> pause_gain;
static std::promise<void> reading_gain, resume_gain;
static unsigned int gain_writes;
static std::array<bladerf_gain, 4> current_gain;
static std::array<int, 4> correction_db;
static bool tx_muted, invalid_mute_cache;
static int applied_gain, unmuted_gain;
int bladerf_load_gain_calibration(struct bladerf *, bladerf_channel ch, const char *file) {
  if (file && std::strcmp(file, "missing.tbl") == 0) return BLADERF_ERR_NO_FILE;
  calibration_files[ch] = file ? file : "auto";
  calibrated.at(ch) = true;
  current_gain.at(ch) = 0;
  return 0;
}
int bladerf_get_gain_calibration(struct bladerf *, bladerf_channel ch,
                                 const bladerf_gain_cal_tbl **table) {
  static bladerf_gain_cal_tbl loaded{};
  if (!calibration_files.count(ch)) return BLADERF_ERR_UNEXPECTED;
  loaded.enabled = calibrated.at(ch);
  *table = &loaded;
  return 0;
}
int bladerf_enable_gain_calibration(struct bladerf *, bladerf_channel ch, bool enable) {
  if (!calibration_files.count(ch)) return 0;
  calibrated.at(ch) = enable;
  if (!BLADERF_CHANNEL_IS_TX(ch)) gain_modes.at(ch) = BLADERF_GAIN_MGC;
  return 0;
}
int bladerf_set_gain(struct bladerf *, bladerf_channel ch, bladerf_gain gain) {
  ++gain_writes;
  if (!BLADERF_CHANNEL_IS_TX(ch)) gain_modes.at(ch) = BLADERF_GAIN_MGC;
  current_gain.at(ch) = gain;
  if (ch == BLADERF_CHANNEL_TX(0)) {
    if (calibrated.at(ch)) gain -= correction_db.at(ch);
    if (tx_muted)
      invalid_mute_cache = runtime_version.minor < 7 && tuning != BLADERF_TUNING_MODE_FPGA && gain < -23;
    else applied_gain = gain;
  }
  return 0;
}
int bladerf_get_gain(struct bladerf *, bladerf_channel ch, bladerf_gain *gain) {
  if (gain_read_status) return gain_read_status;
  *gain = current_gain.at(ch);
  if (calibrated.at(ch)) *gain -= correction_db.at(ch);
  if (pause_gain.exchange(false)) {
    reading_gain.set_value();
    resume_gain.get_future().wait();
  }
  return 0;
}
int bladerf_set_gain_stage(struct bladerf *dev, bladerf_channel ch,
                           const char *name, bladerf_gain gain) {
  if (ch == BLADERF_CHANNEL_TX(0) && !std::strcmp(name, "dsa")) {
    applied_gain = gain + 66;
    if (!tx_muted || tuning == BLADERF_TUNING_MODE_FPGA) current_gain.at(ch) = applied_gain;
    return 0;
  }
  return bladerf_set_gain(dev, ch, gain);
}
int bladerf_get_gain_stage(struct bladerf *dev, bladerf_channel ch,
                           const char *name, bladerf_gain *gain) {
  if (ch == BLADERF_CHANNEL_TX(0) && !std::strcmp(name, "dsa")) {
    *gain = applied_gain - 66;
    return 0;
  }
  return bladerf_get_gain(dev, ch, gain);
}
int bladerf_get_gain_range(struct bladerf *, bladerf_channel ch,
                           const struct bladerf_range **range) {
  static const bladerf_range rx{-10, 62, 1, 1};
  static const bladerf_range tx{-23750, 66000, 250, 0.001f};
  *range = BLADERF_CHANNEL_IS_TX(ch) ? &tx : &rx;
  return 0;
}
int bladerf_get_gain_stage_range(struct bladerf *, bladerf_channel ch,
                                 const char *name, const struct bladerf_range **range) {
  static const bladerf_range dsa{-89750, 0, 250, 0.001f};
  if (!BLADERF_CHANNEL_IS_TX(ch) || std::strcmp(name, "dsa")) return BLADERF_ERR_INVAL;
  *range = &dsa;
  return 0;
}
int bladerf_get_bandwidth_range(struct bladerf *, bladerf_channel,
                                const struct bladerf_range **range) {
  static const bladerf_range filters{200000, 56000000, 1, 1};
  *range = &filters;
  return 0;
}
int bladerf_get_sample_rate_range(struct bladerf *, bladerf_channel, const bladerf_range **range) {
  static const bladerf_range rates{520834, 61440000, 2, 1};
  *range = &rates;
  return 0;
}
int bladerf_set_rational_sample_rate(struct bladerf *, bladerf_channel ch,
                                     struct bladerf_rational_rate *rate,
                                     struct bladerf_rational_rate *actual) {
  const auto now = std::chrono::steady_clock::now();
  ++rate_writes;
  if (missing_rate) return 0;
  if (!std::strcmp(board_name, "bladerf1") && rate->integer < BLADERF_SAMPLERATE_MIN)
    return BLADERF_ERR_INVAL;
  if (ch == BLADERF_CHANNEL_RX(0) && !std::strcmp(board_name, "bladerf1")) {
    *actual = *rate;
    return 0;
  }
  if (rate->integer == 100000000) return BLADERF_ERR_RANGE;
  if (at_maximum && rate->integer == 61440000) {
    if (runtime_version.minor >= 7 && rate->num) return BLADERF_ERR_RANGE;
    *actual = {61440000, 0, 1};
    return 0;
  }
  if ((gated_rate || pause_rate_transfer) && rate->integer == 3000000) {
    *actual = {3000000, 0, 1};
    return 0;
  }
  if (gated_rate && runtime_version.minor < 7) rx_finished.get_future().wait();
  if (tx_delivery > now)
    tx_delivery = now + (tx_delivery - now) * drain_rate / int64_t(rate->integer);
  drain_rate = rate->integer;
  if (fail_after_rate) return BLADERF_ERR_IO;
  *actual = *rate;
  return 0;
}
int bladerf_get_rational_sample_rate(struct bladerf *dev, bladerf_channel,
                                     struct bladerf_rational_rate *rate) {
  if (fail_tx_at && stream_calls == fail_tx_at) ++error_rate_reads;
  if (await_stop) {
    await_stop = false;
    draining.set_value();
  }
  if (fail_rate_read) return BLADERF_ERR_IO;
  *rate = {61440000, 0, 1};
  if (gated_rate || pause_rate_transfer) rate->integer = 3000000;
  if (at_maximum) rate->integer = 61440000;
  if (measure_drain) rate->integer = drain_rate;
  if (dev->feature == BLADERF_FEATURE_OVERSAMPLE) rate->integer *= 2;
  return 0;
}
int bladerf_set_bandwidth(struct bladerf *, bladerf_channel,
                          bladerf_bandwidth requested,
                          bladerf_bandwidth *actual) {
  if (requested > 56000000) return BLADERF_ERR_RANGE;
  if (bandwidth_status == 0) {
    bandwidth = requested;
  }
  if (actual != NULL) {
    *actual = bandwidth;
  }
  return bandwidth_status;
}
int bladerf_get_bandwidth(struct bladerf *, bladerf_channel,
                          bladerf_bandwidth *actual) {
  *actual = bandwidth;
  return bandwidth_read_status;
}
int bladerf_sync_config(struct bladerf *dev, bladerf_channel_layout layout,
                        bladerf_format format, unsigned int, unsigned int,
                        unsigned int, unsigned int timeout) {
  ++sync_calls;
  configured_timeout = timeout;
  configured_format = format;
  configured_layout = layout;
  if ((layout == BLADERF_TX_X1 || layout == BLADERF_TX_X2) &&
      dev->feature == BLADERF_FEATURE_OVERSAMPLE &&
      (format == BLADERF_FORMAT_SC16_Q11 ||
       format == BLADERF_FORMAT_SC16_Q11_META)) {
    return BLADERF_ERR_UNSUPPORTED;
  }
  return sync_status;
}
int bladerf_enable_module(struct bladerf *, bladerf_channel channel,
                          bool enable) {
  if (removed) {
    return BLADERF_ERR_NODEV;
  }
  if (enable) {
    if (channel == fail_channel) {
      if (pause_enable) {
        enabling.set_value();
        resume_enable.get_future().wait();
      }
      return BLADERF_ERR_IO;
    }
    if (channel == BLADERF_CHANNEL_TX(0) && tx_muted) tx_muted = invalid_mute_cache;
    if (channel == BLADERF_CHANNEL_TX(0) && !tx_muted) {
      applied_gain = current_gain.at(channel);
      if (calibrated.at(channel)) applied_gain -= correction_db.at(channel);
      unmuted_gain = applied_gain;
    }
    enabled |= 1u << channel;
  } else {
    if (channel == reject_disable) return BLADERF_ERR_IO;
    if (channel == BLADERF_CHANNEL_TX(0)) {
      tx_muted = true;
      applied_gain = -24;
    }
    if (BLADERF_CHANNEL_IS_TX(channel)) {
      if (reject_tx_disable) return BLADERF_ERR_IO;
      slave_queued = false;
    }
    if (BLADERF_CHANNEL_IS_TX(channel) && std::chrono::steady_clock::now() < tx_delivery)
      tx_truncated = true;
    ++disable_calls;
    enabled &= ~(1u << channel);
    if (fail_disable_once) {
      fail_disable_once = false;
      return BLADERF_ERR_IO;
    }
    return disable_status;
  }
  return 0;
}
int bladerf_sync_rx(struct bladerf *, void *samples, unsigned int count,
                    struct bladerf_metadata *metadata, unsigned int timeout) {
  ++stream_calls;
  if (pause_rate_transfer && !std::strcmp(board_name, "bladerf1")) {
    transfer_admitted.set_value();
    resume_rate_transfer.get_future().wait();
  }
  if (configured_format == BLADERF_FORMAT_SC16_Q11_PACKED) packed_count = count;
  if (gated_rate) {
    rx_admitted.set_value();
    const auto fired = pin_fired.get_future().wait_for(std::chrono::seconds(1));
    rx_finished.set_value();
    if (fired != std::future_status::ready) return BLADERF_ERR_TIMEOUT;
  }
  if (wait_for_trigger) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (armed && std::chrono::steady_clock::now() < deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (armed) return BLADERF_ERR_TIMEOUT;
  }
  transfer_timeout = timeout;
  if (remove_on_work) {
    removed = true;
    enabled = 0;
  }
  if (receive_status == 0 || (receive_status == BLADERF_ERR_TIMEOUT && receive_count > 0)) {
    if (metadata != NULL) {
      metadata->actual_count = count;
      if (receive_count >= 0) {
        metadata->actual_count = receive_count;
        metadata->status = BLADERF_META_STATUS_OVERRUN;
        count = std::min(count, static_cast<unsigned int>(receive_count));
      }
    }
    size_t sample_size = sizeof(int16_t);
    if (configured_format == BLADERF_FORMAT_SC8_Q7 ||
        configured_format == BLADERF_FORMAT_SC8_Q7_META) {
      sample_size = sizeof(int8_t);
    }
    std::memset(samples, 0, count * 2 * sample_size);
    if (capture_samples && sample_size == sizeof(int16_t) && count >= 2) {
      const int16_t lanes[] = {512, 256, -1024, 768};
      std::memcpy(samples, lanes, sizeof(lanes));
    }
    if (sample_pattern) {
      for (unsigned int sample = 0; sample < count; ++sample) {
        const bool second = sample % num_streams(configured_layout) != 0;
        if (sample_size == sizeof(int8_t)) {
          auto *data = static_cast<int8_t *>(samples);
          data[2 * sample] = second ? -64 : 32;
          data[2 * sample + 1] = second ? 48 : 16;
        } else {
          auto *data = static_cast<int16_t *>(samples);
          data[2 * sample] = second ? -1024 : 512;
          data[2 * sample + 1] = second ? 768 : 256;
        }
      }
    }
  }
  return receive_status;
}
int bladerf_sync_tx(struct bladerf *, const void *samples, unsigned int count,
                    struct bladerf_metadata *metadata, unsigned int timeout) {
  if (pause_rate_transfer) {
    transfer_admitted.set_value();
    resume_rate_transfer.get_future().wait();
  }
  if (pause_tagged && metadata) {
    pause_tagged = false;
    tagged_started.set_value();
    resume_tagged.get_future().wait();
  }
  if (armed && !driving) slave_queued = true;
  const bool tx1 = enabled & (1u << BLADERF_CHANNEL_TX(0));
  if (tx1) tx1_samples += count;
  else tx2_samples += count;
  ++stream_calls;
  if (configured_format == BLADERF_FORMAT_SC16_Q11_PACKED) packed_count = count;
  if (wait_for_trigger && tx1) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
    while (armed && std::chrono::steady_clock::now() < deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (armed) return BLADERF_ERR_TIMEOUT;
  }
  transfer_timeout = timeout;
  if (measure_drain) {
    if (transmit_status == BLADERF_ERR_TIMEOUT) {
      if (metadata || raw_pending == 0) return transmit_status;
      count = std::min(count, 4096u - raw_pending);
    }
    if (pace_bursts && metadata && (metadata->flags & BLADERF_META_FLAG_TX_BURST_END))
      std::this_thread::sleep_until(tx_delivery);
    unsigned int transferred = count;
    if (!metadata) {
      const unsigned int size = configured_format == BLADERF_FORMAT_SC16_Q11_PACKED ? 8192 : 4096;
      raw_pending += count;
      transferred = raw_pending - raw_pending % size;
      raw_pending %= size;
    } else {
      tagged_pending += count;
      if (metadata->flags & BLADERF_META_FLAG_TX_BURST_END)
        tagged_pending = ((tagged_pending + 4087) / 4088) * 4088;
      transferred = tagged_pending - tagged_pending % 4088;
      tagged_pending %= 4088;
    }
    if (transferred)
      tx_delivery = std::max(tx_delivery, std::chrono::steady_clock::now()) +
                    std::chrono::nanoseconds(1000000000LL * transferred / drain_rate);
  }
  if (sample_pattern && metadata) tx_flags.push_back(metadata->flags);
  if (capture_tagged && metadata && (metadata->flags & BLADERF_META_FLAG_TX_BURST_START))
    ++burst_starts;
  if (capture_tagged && metadata && (metadata->flags & BLADERF_META_FLAG_TX_BURST_END)) {
    ++burst_ends;
    tx_delivery = std::chrono::steady_clock::now() + std::chrono::milliseconds(1);
  }
  if (capture_tagged && metadata && !(metadata->flags & BLADERF_META_FLAG_TX_BURST_END)) {
    if (configured_format == BLADERF_FORMAT_SC8_Q7_META) {
      const auto *data = static_cast<const int8_t *>(samples);
      captured_samples.insert(captured_samples.end(), data, data + 2 * count);
    } else {
      const auto *data = static_cast<const int16_t *>(samples);
      captured_samples.insert(captured_samples.end(), data, data + 2 * count);
    }
  }
  if (fail_tx_at && stream_calls == fail_tx_at) return BLADERF_ERR_IO;
  if (transmit_status == BLADERF_ERR_TIMEOUT && remove_on_work) {
    const auto *first = static_cast<const int16_t *>(samples);
    captured_samples.insert(captured_samples.end(), first, first + 2);
  }
  if (capture_samples &&
      (metadata == NULL || !(metadata->flags & BLADERF_META_FLAG_TX_BURST_END))) {
    const auto *data = static_cast<const int16_t *>(samples);
    captured_samples.assign(data, data + 2 * count);
  }
  if (remove_on_work) {
    removed = true;
    enabled = 0;
  }
  if (sample_pattern && transmit_status == 0 &&
      (metadata == NULL || !(metadata->flags & BLADERF_META_FLAG_TX_BURST_END))) {
    transmitted_samples += count;
    for (unsigned int sample = 0; sample < count; ++sample) {
      const bool second = sample % num_streams(configured_layout) != 0;
      if (configured_format == BLADERF_FORMAT_SC8_Q7 ||
          configured_format == BLADERF_FORMAT_SC8_Q7_META) {
        auto *data = static_cast<const int8_t *>(samples);
        const int expected_i = second ? -64 : 32;
        const int expected_q = second ? 48 : 16;
        sample_errors += data[2 * sample] != expected_i;
        sample_errors += data[2 * sample + 1] != expected_q;
      } else {
        auto *data = static_cast<const int16_t *>(samples);
        const int expected_i = second ? -1024 : 512;
        const int expected_q = second ? 768 : 256;
        sample_errors += data[2 * sample] != expected_i;
        sample_errors += data[2 * sample + 1] != expected_q;
      }
    }
  }
  if (switch_sink && metadata && (metadata->flags & BLADERF_META_FLAG_TX_BURST_START)) {
    try {
      switch_sink->set_antenna("TX2");
    } catch (const std::runtime_error &error) {
      refused_switch = std::string(error.what()).find("burst") != std::string::npos;
    }
    switch_sink = nullptr;
  }
  return transmit_status;
}
}

template<class Block>
static bool check_maximum_rate(Block &block) {
  const auto saved = runtime_version;
  at_maximum = true;
  bool ok = true;
  for (int minor : {6, 7}) {
    runtime_version.minor = minor;
    try {
      ok &= block.set_sample_rate(std::nextafter(61440000., 61440001.)) == 61440000;
    } catch (const std::runtime_error &) { ok = false; }
    try {
      ok &= block.set_sample_rate(61440000.5) == 61440000 && minor == 6;
    } catch (const std::runtime_error &) { ok &= minor == 7; }
  }
  at_maximum = false;
  runtime_version = saved;
  if (!ok) std::cerr << "micro maximum differs from the encoded rate" << std::endl;
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  const std::string test = argv[1];
  unsigned int failures = 0;
  try {
    if (test == "clock-init") {
      inputs[0] = CLOCK_SELECT_EXTERNAL;
      make_bladerf_source_c("bladerf=0,numchan=1,in_clk=auto");
      failures += inputs[0] != CLOCK_SELECT_ONBOARD;
      const std::string follower = "bladerf=0,numchan=1,in_clk=EXTERNAL,out_clk=False";
      const std::string provider = "bladerf=1,numchan=1,in_clk=ONBOARD,out_clk=True";
      {
        auto tx = make_bladerf_sink_c(follower);
        prepared_rx = tx.get();
        auto rx = make_bladerf_source_c("bladerf=0,numchan=1");
        failures += prepared_rx != nullptr || started_during_init;
        failures += !tx->start() || inputs[0] != CLOCK_SELECT_EXTERNAL;
        failures += !tx->stop() || inputs[0] != CLOCK_SELECT_ONBOARD;
      }
      {
        auto rx = make_bladerf_source_c("bladerf=0,numchan=1,in_clk=ONBOARD");
        clock_stuck = true;
        try {
          make_bladerf_sink_c(follower);
          ++failures;
        } catch (const std::runtime_error &) {}
        clock_stuck = false;
        failures += !rx->start() || inputs[0] != CLOCK_SELECT_ONBOARD;
        failures += !rx->stop();

        make_bladerf_sink_c(follower);
        failures += !rx->start() || inputs[0] != CLOCK_SELECT_ONBOARD;
        failures += !rx->stop();

        auto tx = make_bladerf_sink_c(follower);
        failures += !rx->start() || inputs[0] != CLOCK_SELECT_EXTERNAL;
        tx.reset();
        failures += !rx->stop() || inputs[0] != CLOCK_SELECT_ONBOARD;
        failures += !rx->start() || inputs[0] != CLOCK_SELECT_ONBOARD;
        failures += !rx->stop();
      }
      for (bool rx_follows : {true, false}) {
        external_selections = 0;
        auto rx = make_bladerf_source_c(rx_follows ? follower : provider);
        auto tx = make_bladerf_sink_c(rx_follows ? provider : follower);
        failures += external_selections != 0 || !outputs[1] || outputs[0];
        failures += inputs[0] != CLOCK_SELECT_ONBOARD || inputs[1] != CLOCK_SELECT_ONBOARD;
        gr::sync_block &block = rx_follows ? static_cast<gr::sync_block &>(*rx) : *tx;
        failures += !block.start();
        failures += external_selections != 1 || inputs[0] != CLOCK_SELECT_EXTERNAL;
        failures += external_selected - output_enabled < std::chrono::milliseconds(100);
        reject_disable = rx_follows ? BLADERF_CHANNEL_RX(0) : BLADERF_CHANNEL_TX(0);
        failures += block.stop() || !enabled || inputs[0] != CLOCK_SELECT_EXTERNAL;
        reject_disable = BLADERF_CHANNEL_INVALID;
        failures += !block.stop() || inputs[0] != CLOCK_SELECT_ONBOARD;
        failures += enabled != 0;
        clock_stuck = true;
        const auto before = sync_calls;
        failures += block.start() || sync_calls != before;
        clock_stuck = false;
        block.stop();
      }
      {
        auto rx = make_bladerf_source_c(follower);
        clock_read_error = true;
        failures += rx->start() || inputs[0] != CLOCK_SELECT_ONBOARD;
        clock_read_error = false;
        failures += !rx->start();
        clock_stuck = true;
        failures += rx->stop() || rx->stop();
        clock_stuck = false;
        failures += !rx->stop() || inputs[0] != CLOCK_SELECT_ONBOARD;
      }
      {
        auto rx = make_bladerf_source_c(follower);
        auto tx = make_bladerf_sink_c(follower);
        external_selections = 0;
        failures += !tx->start() || !rx->start() || external_selections != 1;
        failures += !tx->stop() || inputs[0] != CLOCK_SELECT_EXTERNAL;
        failures += !rx->stop() || inputs[0] != CLOCK_SELECT_ONBOARD;
        rx->set_clock_select("ONBOARD");
        failures += !rx->start() || inputs[0] != CLOCK_SELECT_ONBOARD;
        failures += !rx->stop();
      }
      clock_stuck = true;
      try {
        make_bladerf_sink_c(provider);
        ++failures;
      } catch (const std::runtime_error &) {}
      clock_stuck = false;
    } else if (test == "gain-calibration") {
      const std::string args = "bladerf=0,numchan=1,feature=default";
      {
        auto source = make_bladerf_source_c(args);
        double actual = 0;
        std::thread adjust([&] { actual = source->set_gain(40, "full"); });
        failures += !source->start() || !source->stop();
        adjust.join();
        failures += actual != 40;
      }
      auto rx = gr::bladeRF::source::make(args);
      auto tx = gr::bladeRF::sink::make(args);
      failures += !calibration_files.empty();
      try {
        tx->enable_gain_calibration(true);
        ++failures;
      } catch (const std::runtime_error &) {}
      const auto r = BLADERF_CHANNEL_RX(1);
      const auto t = BLADERF_CHANNEL_TX(1);
      rx->set_antenna("RX2");
      tx->set_antenna("TX2");
      try {
        rx->load_gain_calibration();
        ++failures;
      } catch (const std::runtime_error &) {}
      try {
        tx->load_gain_calibration("tx.tbl");
        ++failures;
      } catch (const std::runtime_error &) {}
      failures += !calibration_files.empty();
      runtime_version = {2, 7, 0, "fixture"};
      rx->set_gain(17);
      rx->load_gain_calibration();
      tx->load_gain_calibration("tx, test.tbl");
      failures += calibration_files.size() != 2 || calibration_files[r] != "auto" ||
                  calibration_files[t] != "tx, test.tbl";
      rx->set_gain(17);
      tx->set_gain(-15);
      rx->set_center_freq(915e6);
      tx->set_center_freq(916e6);
      failures += current_gain[r] != 17 || current_gain[t] != -15 ||
                  frequencies[r] != 915e6 || frequencies[t] != 916e6;
      correction_db[r] = correction_db[t] = 2;
      failures += rx->set_gain(20) != 18;
      failures += tx->set_gain(-12) != -14;
      failures += rx->set_gain(18) != 16;
      failures += tx->set_gain(-14) != -16;
      gain_modes[r] = BLADERF_GAIN_FASTATTACK_AGC;
      rx->enable_gain_calibration(false);
      failures += calibrated[r] || !calibrated[t] || gain_modes[r] != BLADERF_GAIN_FASTATTACK_AGC;
      tx->enable_gain_calibration(false);
      failures += rx->get_gain() != 18;
      failures += tx->get_gain() != -14;
      correction_db.fill(0);
      rx->enable_gain_calibration(true);
      failures += !calibrated[r] || calibrated[t] || gain_modes[r] != BLADERF_GAIN_FASTATTACK_AGC;
      try {
        tx->load_gain_calibration("missing.tbl");
        ++failures;
      } catch (const std::runtime_error &) {}
      try {
        rx->enable_gain_calibration(true, 1);
        ++failures;
      } catch (const std::runtime_error &) {}
      auto dual = make_bladerf_sink_c("bladerf=1,numchan=2,feature=default");
      auto standby = make_bladerf_sink_c("bladerf=1,numchan=2,feature=default");
      runtime_version = {2, 6, 1, "fixture"};
      try {
        dual->load_gain_calibration(BLADERF_TX, 0, "first.tbl");
        ++failures;
      } catch (const std::runtime_error &) {}
      failures += calibration_files.count(BLADERF_CHANNEL_TX(0));
      runtime_version = {2, 7, 0, "fixture"};
      dual->load_gain_calibration(BLADERF_TX, 0, "first.tbl");
      dual->load_gain_calibration(BLADERF_TX, 1, "second.tbl");
      correction_db[BLADERF_CHANNEL_TX(0)] = 1;
      correction_db[t] = 3;
      dual->set_center_freq(915e6, 0);
      failures += dual->get_gain(0) != -1 || dual->get_gain(1) != -3;
      correction_db.fill(0);
      failures += !dual->start();
      dual->set_gain(-20, 1);
      try {
        standby->load_gain_calibration(BLADERF_TX, 1, "standby.tbl");
        ++failures;
      } catch (const std::runtime_error &) {}
      failures += current_gain[t] != -20 || calibration_files[t] != "second.tbl";
      try {
        dual->load_gain_calibration(BLADERF_TX, 1, "replacement.tbl");
        ++failures;
      } catch (const std::runtime_error &) {}
      dual->enable_gain_calibration(BLADERF_TX, 1, false);
      failures += !calibrated[BLADERF_CHANNEL_TX(0)] || calibrated[t] ||
                  calibration_files[t] != "second.tbl";
      reject_disable = t;
      failures += dual->stop() || !(enabled & (1u << t));
      try {
        standby->load_gain_calibration(BLADERF_TX, 1, "standby.tbl");
        ++failures;
      } catch (const std::runtime_error &) {}
      try {
        dual->enable_gain_calibration(BLADERF_TX, 1, true);
        ++failures;
      } catch (const std::runtime_error &) {}
      failures += current_gain[t] != -20 || calibrated[t] || calibration_files[t] != "second.tbl";
      reject_disable = BLADERF_CHANNEL_INVALID;
      failures += !dual->stop();
      standby->load_gain_calibration(BLADERF_TX, 1, "standby.tbl");
      failures += calibration_files[t] != "standby.tbl";
    } else if (test == "clock-switch") {
      {
        auto tb = gr::make_top_block("clock restart");
        auto rx = gr::bladeRF::source::make("bladerf=0,numchan=1,feature=default");
        tb->connect(rx, 0, gr::blocks::null_sink::make(sizeof(gr_complex)), 0);
        for (bool fail : {false, true, false}) {
          fail_channel = fail ? BLADERF_CHANNEL_RX(0) : BLADERF_CHANNEL_INVALID;
          tb->start();
          failures += rx->stream_running() == fail;
          tb->stop();
          tb->wait();
          failures += rx->stream_running() || enabled != 0;
        }
      }
      auto &clock_input = inputs[0];
      auto &clock_output = outputs[0];
      const std::string args = "bladerf=0,numchan=1,feature=default";
      auto rx = gr::bladeRF::source::make(args);
      auto tx = gr::bladeRF::sink::make(args);
      rx->set_clock_output(true);
      failures += !clock_output;
      rx->set_clock_output(false);
      tx->set_clock_select("EXTERNAL");
      failures += clock_output || clock_input != CLOCK_SELECT_EXTERNAL;
      tx->set_clock_select("ONBOARD");
      failures += clock_input != CLOCK_SELECT_ONBOARD;
      try {
        rx->set_clock_select("invalid");
        ++failures;
      } catch (const std::runtime_error &) {}
      clock_stuck = true;
      try {
        tx->set_clock_output(true);
        ++failures;
      } catch (const std::runtime_error &) {}
      try {
        tx->set_clock_select("EXTERNAL");
        ++failures;
      } catch (const std::runtime_error &) {}
      clock_stuck = false;
      auto active = make_bladerf_source_c(args);
      auto peer = make_bladerf_sink_c(args);
      failures += !active->start();
      try {
        peer->set_clock_output(true);
        ++failures;
      } catch (const std::runtime_error &) {}
      failures += clock_output;
      failures += !active->stop();
      peer->set_clock_output(true);
      failures += !clock_output;
    } else if (test == "fpga-reload") {
      const std::string args = "bladerf=0,numchan=1,feature=default,fpga=";
      gr::bladeRF::source::make(args + "unused.rbf,fpga-reload=False");
      failures += !fpga_path.empty();

      fpga_status = BLADERF_ERR_NO_FILE;
      try {
        gr::bladeRF::source::make(args + "~/missing.rbf,fpga-reload=True");
        std::cerr << "continued with the old FPGA after a failed reload" << std::endl;
        ++failures;
      } catch (const std::runtime_error &error) {
        failures += std::string(error.what()).find(fpga_path) == std::string::npos;
      }
      const char *home = std::getenv("HOME");
      failures += !home || fpga_path != std::string(home) + "/missing.rbf";

      fpga_status = 0;
      gr::bladeRF::sink::make(args + "/images/hosted.rbf,fpga-reload=1");
      failures += fpga_path != "/images/hosted.rbf";
      gr::bladeRF::sink::make(args + R"(/tmp/board\'s A\, B\\hosted.rbf,fpga-reload=1)");
      failures += fpga_path != R"(/tmp/board's A, B\hosted.rbf)";
      gr::bladeRF::source::make(args + "/images/hosted.rbf\n,fpga-reload=True");
      failures += fpga_path != "/images/hosted.rbf";
      try {
        gr::bladeRF::sink::make(args + ",fpga-reload=True");
        ++failures;
      } catch (const std::runtime_error &) {}
      {
        auto tx = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default");
        failures += tx->set_sample_rate(2e6) != 2e6 || !tx->start();
        fpga_path.clear();
        try {
          make_bladerf_source_c(args + "~/other.rbf,fpga-reload=True,in_clk=ONBOARD");
          ++failures;
        } catch (const std::runtime_error &) {}
        failures += !fpga_path.empty() || drain_rate != 2000000;
        failures += !tx->stop();
      }
      for (const auto *format : {"16bit_packed", "8bit"}) {
        const std::string tx_args = "bladerf=0,numchan=1,feature=default,sample_format=";
        auto tx = make_bladerf_sink_c(tx_args + format);
        const auto before = sync_calls;
        fpga_version.minor = std::string(format) == "8bit" ? 14 : 15;
        make_bladerf_source_c(args + "~/older.rbf,fpga-reload=True");
        failures += tx->start() || sync_calls != before;
        failures += !tx->stop();
        fpga_version.minor = 16;
        make_bladerf_source_c(args + "~/newer.rbf,fpga-reload=True");
        failures += !tx->start() || !tx->stop();
      }
    } else if (test == "options") {
      const auto before = opens;
      bool incompatible = false;
      try {
        make_bladerf_source_c("bladerf=0,numchan=1,feature=oversample,sample_format=16bit");
      } catch (const std::runtime_error &error) {
        incompatible = std::string(error.what()).find("2.7") != std::string::npos;
      }
      failures += !incompatible || opens != before;
      runtime_version = {2, 7, 0, "fixture"};
      for (const char *format : {"16bit"}) {
        for (const char *metadata : {"", ",metadata=True"}) {
          for (bool tx : {false, true}) {
            const std::string args =
                std::string("bladerf=0,numchan=1,feature=oversample,sample_format=") +
                format + metadata;
            const auto opened = opens;
            bool rejected = false;
            try {
              if (tx) {
                auto sink = make_bladerf_sink_c(args);
              } else {
                auto source = make_bladerf_source_c(args);
                failures += !source->start();
                const auto expected = *metadata ? BLADERF_FORMAT_SC16_Q11_META
                                                : BLADERF_FORMAT_SC16_Q11;
                failures += configured_format != expected;
                failures += !source->stop();
              }
            } catch (const std::runtime_error &error) {
              if (!tx)
                throw;
              rejected = std::string(error.what()).find("OVERSAMPLE") !=
                         std::string::npos;
            }
            failures += rejected != tx;
            if (tx)
              failures += opens != opened;
          }
        }
      }
      for (const char *option : {"feature=invalid", "sample_format=invalid",
                                 "sample_format=16bit_packed,metadata=True"}) {
        for (bool tx : {false, true}) {
          const unsigned int opened = opens;
          bool rejected = false;
          const std::string args =
              std::string("bladerf=0,numchan=1,feature=default,") + option;
          try {
            if (tx) {
              auto sink = make_bladerf_sink_c(args);
            } else {
              auto source = make_bladerf_source_c(args);
            }
          } catch (const std::runtime_error &) {
            rejected = true;
          }
          failures += !rejected || opens != opened;
        }
      }
    } else if (test == "formats") {
      for (unsigned minor : {6, 7}) {
        runtime_version.minor = minor;
        const std::string args = "bladerf=0,numchan=1,sample_format=16bit_packed";
        gr_complex samples[3]{};
        gr_vector_const_void_star in{samples};
        gr_vector_void_star out{samples};
        const int multiple = minor == 6 ? 2 : 1;
        const int expected = minor == 6 ? 2 : 3;
        for (bool tx : {false, true}) {
          std::shared_ptr<gr::sync_block> block;
          if (tx) block = make_bladerf_sink_c(args);
          else block = make_bladerf_source_c(args);
          failures += !block->start();
          packed_count = 0;
          const auto count = block->work(3, in, out);
          if (count != expected || int(packed_count) != expected || block->output_multiple() != multiple) {
            std::cerr << "unexpected packed transfer size " << count << "/" << packed_count << std::endl;
            ++failures;
          }
          failures += !block->stop();
        }
      }
      measure_drain = true;
      {
        auto sink = make_bladerf_sink_c("bladerf=0,numchan=1,sample_format=16bit_packed,buflen=8192");
        std::vector<gr_complex> samples(8192);
        gr_vector_const_void_star in{samples.data()};
        gr_vector_void_star out;
        failures += !sink->start() || sink->work(8192, in, out) != 8192;
        failures += sink->work(1, in, out) != 1 || raw_pending != 1;
        failures += sink->work(8191, in, out) != 8191 || raw_pending || !sink->stop();
      }
      measure_drain = false;
      runtime_version.minor = 6;
      for (const char *extra : {"", ",sample_format=8bit"}) {
        const auto args = std::string("bladerf=0,numchan=1,feature=oversample,metadata=True") + extra;
        auto source = make_bladerf_source_c(args);
        failures += !source->start() || configured_format != BLADERF_FORMAT_SC8_Q7_META;
        failures += !source->stop();
        const auto before = opens;
        try {
          auto tx = make_bladerf_sink_c(args);
          ++failures;
        } catch (const std::runtime_error &error) {
          failures += std::string(error.what()).find("2.7") == std::string::npos;
        }
        failures += opens != before;
      }
      runtime_version = {2, 7, 0, "fixture"};
      for (bool classic : {false, true}) {
        board_name = classic ? "bladerf1" : "bladerf2";
        if (classic) fpga_version = {0, 16, 0, "fixture"};
        else fpga_version = {0, 15, 3, "fixture"};
        for (bool tx : {false, true}) {
          for (const char *feature : {"", ",feature=oversample"}) {
            const auto args = std::string("bladerf=0,numchan=1,sample_format=16bit_packed") + feature;
            try {
              if (tx) make_bladerf_sink_c(args);
              else make_bladerf_source_c(args);
              std::cerr << "accepted packed mode without FPGA support" << std::endl;
              ++failures;
            } catch (const std::runtime_error &error) {
              failures += std::string(error.what()).find("0.16.0") == std::string::npos;
            }
          }
        }
      }
      for (const char *model : {"bladerf1", "bladerf2"}) {
        board_name = model;
        if (std::string(model) == "bladerf1") fpga_version = {0, 16, 0, "fixture"};
        else fpga_version = {0, 14, 0, "fixture"};
        for (bool metadata : {false, true}) {
          std::string args = "bladerf=0,numchan=1,feature=oversample,sample_format=16bit";
          if (metadata) args += ",metadata=True";
          if (std::string(model) == "bladerf1") {
            try {
              make_bladerf_source_c(args);
              throw std::logic_error("oversampling accepted on Classic");
            } catch (const std::runtime_error &) {}
          } else {
            auto rx = make_bladerf_source_c(args);
            const auto format = metadata ? BLADERF_FORMAT_SC16_Q11_META : BLADERF_FORMAT_SC16_Q11;
            if (!rx->start() || configured_format != format || !rx->stop())
              throw std::runtime_error("oversampled SC16 RX on FPGA 0.14 failed");
          }
        }
        const auto before = sync_calls;
        for (bool tx : {false, true}) {
          for (const char *option : {"sample_format=8bit", "sample_format=8bit,metadata=True", "feature=oversample"}) {
            const auto args = std::string("bladerf=0,numchan=1,") + option;
            try {
              if (tx) make_bladerf_sink_c(args);
              else make_bladerf_source_c(args);
              std::cerr << "accepted unsupported SC8 on " << model << std::endl;
              ++failures;
            } catch (const std::runtime_error &error) {
              failures += std::string(error.what()).find("0.15.0") == std::string::npos;
            }
          }
        }
        failures += sync_calls != before || opens != closes;
      }
      board_name = "bladerf2";
      fpga_version = {0, 16, 0, "fixture"};
      const std::pair<const char *, bladerf_format> options[] = {
          {"sample_format=16bit_packed", BLADERF_FORMAT_SC16_Q11_PACKED},
          {"sample_format=16bit_packed,metadata=False",
           BLADERF_FORMAT_SC16_Q11_PACKED},
          {"feature=oversample,sample_format=16bit_packed",
           BLADERF_FORMAT_SC16_Q11_PACKED},
          {"feature=oversample,sample_format=8bit", BLADERF_FORMAT_SC8_Q7},
          {"sample_format=16bit", BLADERF_FORMAT_SC16_Q11},
          {"feature=oversample,sample_format=8bit,metadata=True",
           BLADERF_FORMAT_SC8_Q7_META},
          {"sample_format=16bit,metadata=True",
           BLADERF_FORMAT_SC16_Q11_META},
          {"feature=oversample", BLADERF_FORMAT_SC8_Q7}};
      for (const auto &option : options) {
        for (bool tx : {false, true}) {
          auto block = std::shared_ptr<gr::sync_block>();
          if (tx) {
            block =
                make_bladerf_sink_c(std::string("bladerf=0,numchan=1,feature=default,") + option.first);
          } else {
            block =
                make_bladerf_source_c(std::string("bladerf=0,numchan=1,feature=default,") + option.first);
          }
          failures += !block->start();
          failures += configured_format != option.second;
          const unsigned int started_calls = sync_calls;
          failures += !block->start() || sync_calls != started_calls;
          failures += !block->stop() || !block->stop() || enabled != 0;
          failures += !block->start();
          failures += !block->stop() || enabled != 0;
        }
      }
    } else if (test == "samples") {
      sample_pattern = true;
      for (const char *format : {"16bit", "16bit_packed", "8bit"}) {
        for (int channels : {1, 2}) {
          for (bool tx : {false, true}) {
            const std::string args =
                std::string("bladerf=0,feature=default,numchan=") +
                std::to_string(channels) + ",sample_format=" + format;
            std::shared_ptr<gr::sync_block> block;
            if (tx) {
              block = make_bladerf_sink_c(args);
            } else {
              block = make_bladerf_source_c(args);
            }
            std::array<gr_complex, 16> first, second, input_first, input_second;
            first.fill(gr_complex(7, 7));
            second.fill(gr_complex(7, 7));
            input_first.fill(gr_complex(0.25f, 0.125f));
            input_second.fill(gr_complex(-0.5f, 0.375f));
            gr_vector_const_void_star inputs{input_first.data(), input_second.data()};
            gr_vector_void_star outputs{first.data(), second.data()};
            failures += !block->start();
            const unsigned int sent = transmitted_samples;
            const auto frames = tx ? 8 : 8 / channels;
            failures += block->work(8, inputs, outputs) != frames;
            if (tx) {
              failures += transmitted_samples != sent + 8 * channels || sample_errors != 0;
            } else {
              gr_complex expected_first(0.25f, 0.125f);
              gr_complex expected_second(-0.5f, 0.375f);
              if (std::string(format) == "8bit") {
                expected_first = gr_complex(32.0f / 127, 16.0f / 127);
                expected_second = gr_complex(-64.0f / 127, 48.0f / 127);
              }
              failures += !std::all_of(first.begin(), first.begin() + 8 / channels,
                  [expected_first](gr_complex value) {
                    return std::abs(value - expected_first) < 1e-6f;
                  });
              if (channels == 2) {
                failures += !std::all_of(second.begin(), second.begin() + 4,
                    [expected_second](gr_complex value) {
                      return std::abs(value - expected_second) < 1e-6f;
                    });
              }
              failures += first[8 / channels] != gr_complex(7, 7);
              failures += second[8 / channels] != gr_complex(7, 7);
            }
            failures += !block->stop() || allocations != 0 || enabled != 0;
          }
        }
      }
    } else if (test == "tx-spectrum") {
      capture_samples = true;
      std::vector<gr_complex> samples(4000);
      for (size_t i = 0; i < samples.size(); ++i) {
        samples[i] = std::polar(1.0f, static_cast<float>(2 * M_PI * i / 10));
      }
      auto sink = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default");
      gr_vector_const_void_star inputs{samples.data()};
      gr_vector_void_star outputs;
      failures += !sink->start();
      failures += sink->work(samples.size(), inputs, outputs) != static_cast<int>(samples.size());
      for (int bin = 0; bin < 10; ++bin) {
        std::complex<double> power(0, 0);
        for (size_t i = 0; i < captured_samples.size() / 2; ++i) {
          int real = captured_samples[2 * i] & 0xfff;
          int imag = captured_samples[2 * i + 1] & 0xfff;
          if (real >= 2048) {
            real -= 4096;
          }
          if (imag >= 2048) {
            imag -= 4096;
          }
          power += std::complex<double>(real, imag) *
                   std::polar(1.0, -2 * M_PI * bin * i / 10);
        }
        const double level = std::abs(power) / (2048 * samples.size());
        if (bin == 1) {
          failures += level < 0.99;
        } else {
          failures += level > 0.001;
        }
      }
      failures += !sink->stop();
    } else if (test == "tx-clipping") {
      capture_samples = true;
      const std::array<gr_complex, 8> samples{{
          {1, -1}, {2, -2}, {16, -16}, {0.5f, -0.5f},
          {-1, 1}, {-2, 2}, {-16, 16}, {0, 0}}};
      const std::array<int16_t, 16> expected{{
          2047, -2048, 2047, -2048, 2047, -2048, 1024, -1024,
          -2048, 2047, -2048, 2047, -2048, 2047, 0, 0}};
      for (const char *format : {"16bit", "16bit_packed"}) {
        for (int channels : {1, 2}) {
          auto sink = make_bladerf_sink_c(
              std::string("bladerf=0,feature=default,sample_format=") + format +
              ",numchan=" + std::to_string(channels));
          gr_vector_const_void_star inputs{samples.data(), samples.data()};
          gr_vector_void_star outputs;
          failures += !sink->start();
          failures += sink->work(8, inputs, outputs) != 8;
          failures += captured_samples.size() != 16u * channels;
          for (size_t sample = 0; sample < captured_samples.size() / 2; ++sample) {
            failures += captured_samples[2 * sample] != expected[2 * (sample / channels)];
            failures += captured_samples[2 * sample + 1] != expected[2 * (sample / channels) + 1];
          }
          failures += !sink->stop() || allocations != 0 || enabled != 0;
        }
      }
    } else if (test == "tx-continuous") {
      runtime_version = {2, 7, 0, "fixture"};
      sample_pattern = true;
      const std::vector<uint32_t> expected{
          BLADERF_META_FLAG_TX_NOW | BLADERF_META_FLAG_TX_BURST_START,
          0, BLADERF_META_FLAG_TX_BURST_END};
      const std::string args = "bladerf=0,feature=default,metadata=continuous,";
      std::vector<gr_complex> first(32, {0.25f, 0.125f}), second(32, {-0.5f, 0.375f});
      gr_vector_void_star out;
      for (const std::string format : {"8bit", "16bit"}) {
        for (unsigned channels : {1u, 2u}) {
          auto sink = make_bladerf_sink_c(args + "sample_format=" + format +
                                          ",numchan=" + std::to_string(channels));
          gr_vector_const_void_star in{first.data(), second.data()};
          in.resize(channels);
          if (channels == 1) sink->set_antenna("TX2");
          for (int run = 0; run < 2; ++run) {
            tx_flags.clear();
            transmitted_samples = 0;
            failures += !sink->start();
            const auto meta = format == "8bit" ? BLADERF_FORMAT_SC8_Q7_META : BLADERF_FORMAT_SC16_Q11_META;
            failures += configured_format != meta;
            failures += sink->work(32, in, out) != 32 || sink->work(7, in, out) != 7;
            failures += !sink->stop() || !sink->stop();
            failures += tx_flags != expected || transmitted_samples != channels * 39;
            failures += sample_errors != 0 || enabled != 0;
          }
          tx_flags.clear();
          failures += !sink->start() || !sink->stop() || !tx_flags.empty();
          failures += !sink->start();
          transmit_status = BLADERF_ERR_IO;
          failures += sink->work(32, in, out) != gr::block::WORK_DONE;
          transmit_status = 0;
          failures += !sink->stop() || tx_flags.size() != 1;
        }
      }
      const auto single = args + "sample_format=8bit,numchan=1";
      {
        tx_flags.clear();
        transmitted_samples = 0;
        auto tb = gr::make_top_block("continuous metadata CW");
        auto input = gr::blocks::vector_source_c::make(
            std::vector<gr_complex>(9001, first.front()), false);
        auto sink = make_bladerf_sink_c(single);
        sink->set_antenna("TX2");
        measure_drain = true;
        failures += sink->set_sample_rate(1e6) != 1e6 || sink->set_bandwidth(1e6) != 1e6;
        tb->connect(input, 0, sink, 0);
        tb->run();
        failures += transmitted_samples != 9001 || sample_errors || enabled || tx_truncated;
        failures += tagged_pending != 0 || drain_rate != 1000000;
        measure_drain = false;
        failures += tx_flags.size() < 4 || tx_flags.front() != expected.front() ||
                    tx_flags.back() != expected.back();
      }
      gr_vector_const_void_star in{first.data()};
      {
        auto sink = make_bladerf_sink_c(single);
        sink->set_antenna("TX2");
        tx_flags.clear();
        failures += sink->set_sample_rate(2e6) != 2e6 || !sink->start();
        failures += sink->work(32, in, out) != 32;
        failures += sink->set_sample_rate(1e6) != 1e6 || sink->set_bandwidth(1e6) != 1e6;
        failures += sink->work(32, in, out) != 32 || !sink->stop();
        failures += tx_flags != expected;
      }
      {
        auto sink = make_bladerf_sink_c(single);
        failures += !sink->start() || sink->work(32, in, out) != 32;
        transmit_status = BLADERF_ERR_IO;
        failures += sink->stop() || enabled;
        transmit_status = 0;
      }
      tx_flags.clear();
      auto gated = make_bladerf_sink_c(single + ",trigger0=True,trigger_role0=slave,trigger_signal0=MINI_EXP_1");
      failures += !gated->start() || gated->work(32, in, out) != 32;
      failures += !gated->stop() || tx_flags.size() != 1 || slave_released || armed || enabled;
      gated.reset();
      gated = make_bladerf_sink_c(args + "sample_format=16bit,numchan=1,buflen=4096,"
                                         "trigger0=True,trigger_role0=slave,trigger_signal0=MINI_EXP_1");
      first.resize(4096, first.front());
      in[0] = first.data();
      tx_flags.clear();
      slave_fired = measure_drain = true;
      failures += !gated->start() || gated->work(4096, in, out) != 4096;
      failures += tagged_pending != 8;
      trigger_query_status = BLADERF_ERR_IO;
      failures += !gated->stop() || armed || enabled || tx_truncated;
      failures += tx_flags.size() != 2 || tx_flags.back() != expected.back();
      failures += tagged_pending != 0;
      if (tagged_pending) std::cerr << "lost fired slave TX tail: " << tagged_pending << std::endl;
      trigger_query_status = 0;
      tx_flags.clear();
      failures += !gated->start() || gated->work(4096, in, out) != 4096;
      failures += tagged_pending != 8;
      reject_disarm = true;
      failures += gated->stop() || !armed || enabled || tx_truncated;
      failures += tx_flags.size() != 2 || tx_flags.back() != expected.back() || tagged_pending;
      reject_disarm = false;
      failures += !gated->stop() || armed || enabled;
    } else if (test == "tx-metadata") {
      runtime_version = {2, 7, 0, "fixture"};
      sample_pattern = true;
      for (const char *format : {"16bit", "8bit"}) {
        for (bool tagged : {true, false}) {
          auto tb = gr::make_top_block("bladeRF metadata conversion");
          std::vector<gr::tag_t> tags;
          if (tagged) {
            gr::tag_t sob{}, eob{};
            sob.key = pmt::mp("tx_sob");
            sob.value = pmt::PMT_T;
            eob.key = pmt::mp("tx_eob");
            eob.value = pmt::PMT_T;
            eob.offset = 7;
            tags = {sob, eob};
          }
          auto input = gr::blocks::vector_source_c::make(
              std::vector<gr_complex>(tagged ? 8 : 9001, gr_complex(0.25f, 0.125f)), false, 1, tags);
          auto sink = make_bladerf_sink_c(
              std::string("bladerf=0,numchan=1,feature=default,metadata=True,sample_format=") + format);
          const unsigned int sent = transmitted_samples;
          tb->connect(input, 0, sink, 0);
          tb->run();
          unsigned int expected = sent;
          if (tagged) {
            expected += 8;
          }
          failures += transmitted_samples != expected || sample_errors != 0;
          failures += allocations != 0 || enabled != 0;
        }
      }
    } else if (test == "tx-tag-lanes") {
      runtime_version = {2, 7, 0, "fixture"};
      capture_tagged = true;
      pause_tagged = true;
      for (const char *format : {"16bit", "8bit"}) {
        captured_samples.clear();
        burst_starts = burst_ends = 0;
        gr::tag_t sob{}, eob{};
        sob.key = pmt::mp("tx_sob");
        eob.key = pmt::mp("tx_eob");
        sob.value = eob.value = pmt::PMT_T;
        sob.offset = eob.offset = 0;
        std::vector<gr::tag_t> tags{sob, eob};
        if (std::string(format) == "8bit") std::swap(tags[0], tags[1]);
        sob.offset = 2;
        eob.offset = 3;
        tags.push_back(sob);
        tags.push_back(eob);
        eob.offset = 4;
        tags.push_back(eob);
        sob.offset = 5;
        eob.offset = 7;
        tags.push_back(sob);
        sob.offset = 6;
        tags.push_back(sob);
        tags.push_back(eob);
        auto sink = make_bladerf_sink_c(
            std::string("bladerf=0,numchan=2,metadata=True,feature=default,sample_format=") + format);
        auto tb = gr::make_top_block("tagged TX lane order");
        for (int lane : {0, 1}) {
          std::vector<gr_complex> frames(8);
          for (int i = 0; i < 8; ++i)
            frames[i] = gr_complex((2 * i + lane) / 32.0f, 0);
          auto input = gr::blocks::vector_source_c::make(frames, false, 1, tags);
          tb->connect(input, 0, sink, lane);
        }
        switch_sink = sink.get();
        refused_switch = false;
        sink->set_max_noutput_items(2);
        tb->start();
        if (std::string(format) == "16bit") {
          tagged_started.get_future().wait();
          auto gain = std::async(std::launch::async, [&] {
            return sink->set_sample_rate(61440000) == 61440000 &&
                   sink->set_gain(10, 0) == 10 && sink->get_gain("dsa", 0) == -56 &&
                   sink->set_gain(-50, "dsa", 0) == -50;
          });
          const auto ready = gain.wait_for(std::chrono::milliseconds(200));
          resume_tagged.set_value();
          if (!gain.get() || ready != std::future_status::ready) {
            std::cerr << "rate or gain control blocked behind tagged TX" << std::endl;
            ++failures;
          }
        }
        tb->wait();
        failures += !refused_switch || switch_sink || sink->get_antenna() != "TX1";
        const int scale = configured_format == BLADERF_FORMAT_SC8_Q7_META ? 4 : 64;
        std::vector<int16_t> expected;
        for (int value : {0, 1, 4, 5, 6, 7, 10, 11, 12, 13, 14, 15}) {
          expected.push_back(value * scale);
          expected.push_back(0);
        }
        std::cout << format << " tagged samples " << captured_samples.size() / 2 << std::endl;
        failures += captured_samples != expected || burst_starts != 3 || burst_ends != 3 || enabled != 0;
        failures += tx_truncated;
      }
    } else if (test == "tx-rate") {
      auto tx = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default");
      if (!tx->start()) return 1;
      failures += !check_maximum_rate(*tx);
      std::vector<gr_complex> samples(4096);
      gr_vector_const_void_star in{samples.data()};
      gr_vector_void_star out;
      pause_rate_transfer = true;
      auto send = std::async(std::launch::async, [&] { return tx->work(4096, in, out); });
      transfer_admitted.get_future().wait();
      auto fast = std::async(std::launch::async, [&] {
        try {
          tx->set_sample_rate(100e6);
          return false;
        } catch (const std::runtime_error &) {}
        return check_maximum_rate(*tx) && tx->set_sample_rate(3000000) == 3000000 &&
               tx->set_sample_rate(3000000.5) == 3000000;
      });
      const auto ready = fast.wait_for(std::chrono::milliseconds(200));
      auto rate = std::async(std::launch::async, [&] { return tx->set_sample_rate(2000000); });
      const auto changing = rate.wait_for(std::chrono::milliseconds(50));
      resume_rate_transfer.set_value();
      if (!fast.get() || ready != std::future_status::ready) {
        std::cerr << "unchanged or invalid TX rate blocked on samples" << std::endl;
        ++failures;
      }
      failures += send.get() != 4096 || changing != std::future_status::timeout;
      failures += rate.get() != 2000000 || !tx->stop();
    } else if (test == "classic-rate") {
      board_name = "bladerf1";
      measure_drain = true;
      const std::string args = "bladerf=0,numchan=1,feature=default";
      auto tx = make_bladerf_sink_c(args);
      auto rx = make_bladerf_source_c(args);
      if (!tx->start() || !rx->start()) return 1;
      std::vector<gr_complex> samples(4096);
      gr_vector_const_void_star in{samples.data()};
      gr_vector_void_star out{samples.data()};
      for (int i = 0; i < 128; ++i) failures += tx->work(4096, in, out) != 4096;
      fail_rate_read = true;
      try {
        tx->set_sample_rate(1);
        ++failures;
      } catch (const std::runtime_error &) {}
      await_stop = true;
      auto stop = std::async(std::launch::async, [&] { return tx->stop(); });
      draining.get_future().wait();
      auto read = std::async(std::launch::async, [&] {
        return rx->set_sample_rate(2000000) == 2000000 && rx->work(8, in, out) == 8;
      });
      const auto ready = read.wait_for(std::chrono::milliseconds(200));
      if (!read.get() || ready != std::future_status::ready) {
        std::cerr << "independent Classic RX waited for TX drain" << std::endl;
        ++failures;
      }
      if (!stop.get() || tx_truncated) {
        std::cerr << "Classic TX lost its rate after a rejected request" << std::endl;
        ++failures;
      }
      fail_rate_read = false;
      pause_rate_transfer = true;
      auto receiving = std::async(std::launch::async, [&] { return rx->work(8, in, out); });
      transfer_admitted.get_future().wait();
      auto invalid = std::async(std::launch::async, [&] {
        try {
          rx->set_sample_rate(1);
          return false;
        } catch (const std::runtime_error &) {}
        return true;
      });
      const auto rejected = invalid.wait_for(std::chrono::milliseconds(200));
      resume_rate_transfer.set_value();
      if (!invalid.get() || rejected != std::future_status::ready) {
        std::cerr << "invalid Classic rate waited on RX" << std::endl;
        ++failures;
      }
      failures += receiving.get() != 8 || !rx->stop();
      tx.reset();
      rx.reset();
      transfer_admitted = std::promise<void>();
      resume_rate_transfer = std::promise<void>();
      auto sink = gr::bladeRF::sink::make(args);
      failures += sink->set_sample_rate(3e6) != 3e6;
      const auto writes = rate_writes;
      auto tb = gr::make_top_block("repeat Classic TX clock");
      auto input = gr::blocks::vector_source_c::make(samples);
      tb->connect(input, 0, sink, 0);
      tb->start();
      transfer_admitted.get_future().wait();
      auto repeat = std::async(std::launch::async, [&] { return sink->set_sample_rate(3e6); });
      const auto done = repeat.wait_for(std::chrono::milliseconds(200));
      pause_rate_transfer = false;
      resume_rate_transfer.set_value();
      if (repeat.get() != 3e6 || done != std::future_status::ready || rate_writes != writes) {
        std::cerr << "duplicate Classic TX rate waited on samples" << std::endl;
        ++failures;
      }
      tb->wait();
    } else if (test == "tx-drain") {
      measure_drain = true;
      {
        auto tx = gr::bladeRF::sink::make("bladerf=0,numchan=1,feature=default");
        auto rx = gr::bladeRF::source::make("bladerf=0,numchan=1,feature=default");
        if (tx->set_sample_rate(1e6) != 1e6 || rx->set_sample_rate(10e6) != 10e6 ||
            tx->set_sample_rate(1e6) != 1e6 || rx->get_sample_rate() != 1e6) {
          std::cerr << "public TX cached the shared RX rate" << std::endl;
          ++failures;
        }
        const auto writes = rate_writes;
        if (tx->set_sample_rate(1e6) != 1e6 || rate_writes != writes) {
          std::cerr << "duplicate TX rate reprogrammed micro" << std::endl;
          ++failures;
        }
        auto reload = gr::bladeRF::sink::make(
            "bladerf=0,numchan=1,feature=default,fpga=fixture.rbf,fpga-reload=True");
        if (reload->get_sample_rate() != 30720000 || reload->set_sample_rate(1e6) != 1e6 ||
            tx->get_sample_rate() != 1e6 || rate_writes != writes + 1) {
          std::cerr << "duplicate TX rate survived FPGA reload" << std::endl;
          ++failures;
        }
      }
      std::vector<gr_complex> samples(12 * 4096, gr_complex(0.25f, 0));
      {
        gr::tag_t sob{}, eob{};
        sob.key = pmt::mp("tx_sob");
        eob.key = pmt::mp("tx_eob");
        sob.value = eob.value = pmt::PMT_T;
        eob.offset = samples.size() - 1;
        auto input = gr::blocks::vector_source_c::make(samples, false, 1, {sob, eob});
        auto sink = make_bladerf_sink_c(
            "bladerf=0,numchan=1,metadata=True,feature=default,buffers=2,transfers=1,buflen=4096");
        auto tb = gr::make_top_block("continuous TX burst");
        tb->connect(input, 0, sink, 0);
        tb->run();
        if (tx_truncated) std::cerr << "muted tag-free continuation" << std::endl;
        failures += tx_truncated;
        for (const unsigned length : {4084u, 4085u, 2u}) {
          pace_bursts = length == 2;
          std::vector<gr::tag_t> sequence;
          for (unsigned i = 0; i < 32; ++i) {
            sob.offset = i * length;
            eob.offset = sob.offset + length - 1;
            sequence.push_back(sob);
            sequence.push_back(eob);
          }
          tx_delivery = {};
          tx_truncated = false;
          auto bursts = gr::blocks::vector_source_c::make(
              std::vector<gr_complex>(32 * length, gr_complex(0.25f, 0)), false, 1, sequence);
          auto graph = gr::make_top_block("repeated tagged TX");
          graph->connect(bursts, 0, sink, 0);
          graph->run();
          const bool extra = std::chrono::steady_clock::now() > tx_delivery + std::chrono::milliseconds(50);
          if (extra || tx_truncated) std::cerr << "incorrect flush at " << length << std::endl;
          failures += extra || tx_truncated;
        }
      }
      gr_vector_const_void_star in{samples.data()};
      gr_vector_void_star out;
      tx_delivery = {};
      tx_truncated = false;
      for (bool cached : {true, false}) {
        auto sink = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default");
        fail_rate_read = !cached;
        failures += !sink->start();
        for (int i = 0; i < 6; ++i) failures += sink->work(4096, in, out) != 4096;
        fail_rate_read = true;
        if (cached) {
          try {
            sink->set_sample_rate(100e6);
            ++failures;
          } catch (const std::runtime_error &) {}
        }
        failures += sink->stop() != cached;
        if (cached && tx_truncated) std::cerr << "lost TX tail after rate read failure" << std::endl;
        failures += cached && tx_truncated;
        fail_rate_read = false;
        tx_delivery = {};
        tx_truncated = false;
      }
      auto packed = make_bladerf_sink_c(
          "bladerf=0,numchan=1,feature=default,buffers=2,transfers=1,buflen=1024,sample_format=16bit_packed");
      failures += !packed->start();
      for (int i = 0; i < 8; ++i) {
        failures += packed->work(1024, in, out) != 1024;
        if (i == 6) std::this_thread::sleep_for(std::chrono::milliseconds(12));
      }
      failures += !packed->stop() || raw_pending != 0;
      if (tx_truncated) std::cerr << "muted rounded native TX buffer" << std::endl;
      failures += tx_truncated;
      tx_delivery = {};
      tx_truncated = false;
      {
        auto limited = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default,stream_timeout=10");
        failures += !limited->start();
        for (int i = 0; i < 12; ++i) failures += limited->work(4096, in, out) != 4096;
        failures += !limited->stop();
        if (tx_truncated) std::cerr << "cut playback at the USB timeout" << std::endl;
        failures += tx_truncated;
      }
      tx_delivery = {};
      tx_truncated = false;
      auto paced = make_bladerf_sink_c(
          "bladerf=0,numchan=1,feature=default,buffers=2,transfers=1,buflen=4096");
      failures += !paced->start();
      for (int i = 0; i < 4; ++i) failures += paced->work(4096, in, out) != 4096;
      failures += !paced->stop();
      if (tx_truncated) std::cerr << "lost samples beyond the host ring" << std::endl;
      failures += tx_truncated;
      tx_delivery = {};
      tx_truncated = false;
      fail_rate_read = true;
      failures += !paced->start();
      fail_rate_read = false;
      for (int i = 0; i < 24; ++i) failures += paced->work(4096, in, out) != 4096;
      std::this_thread::sleep_until(tx_delivery + std::chrono::milliseconds(10));
      failures += paced->work(4096, in, out) != 4096;
      const auto end = tx_delivery + std::chrono::milliseconds(50);
      failures += !paced->stop() || tx_truncated;
      if (std::chrono::steady_clock::now() > end) {
        std::cerr << "waited for fully played samples" << std::endl;
        ++failures;
      }
      failures += !paced->start();
      for (int i = 0; i < 8; ++i) failures += paced->work(4096, in, out) != 4096;
      transmit_status = BLADERF_ERR_TIMEOUT;
      const auto beforeTimeout = stream_calls.load();
      failures += paced->work(4096, in, out) != gr::block::WORK_DONE;
      failures += !paced->stop() || stream_calls != beforeTimeout + 1;
      if (tx_truncated) std::cerr << "timeout discarded accepted TX" << std::endl;
      failures += tx_truncated;
      transmit_status = 0;
      tx_delivery = {};
      tx_truncated = false;
      drain_rate = 524288;
      {
        auto pending = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default,buflen=4096,buffers=512,stream_timeout=3000");
        failures += !pending->start();
        for (int i = 0; i < 448; ++i) failures += pending->work(4096, in, out) != 4096;
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (!pending->stop() || tx_truncated) {
          std::cerr << "producer pause consumed stop timeout" << std::endl;
          ++failures;
        }
        tx_delivery = {};
        tx_truncated = false;
      }
      failures += !paced->start() || paced->work(4096, in, out) != 4096 ||
                  paced->work(2048, in, out) != 2048;
      transmit_status = BLADERF_ERR_TIMEOUT;
      const auto beforePartial = stream_calls.load();
      failures += paced->work(4096, in, out) != gr::block::WORK_DONE;
      failures += !paced->stop() || stream_calls != beforePartial + 1 || raw_pending != 0;
      if (tx_truncated) std::cerr << "timeout truncated accepted prefix" << std::endl;
      failures += tx_truncated;
      transmit_status = 0;
      tx_delivery = {};
      tx_truncated = false;
      drain_rate = 1000000;
      failures += !paced->start();
      for (int i = 0; i < 64; ++i) failures += paced->work(4096, in, out) != 4096;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      failures += paced->set_sample_rate(10e6) != 10e6;
      failures += paced->work(4096, in, out) != 4096;
      failures += !paced->stop();
      if (tx_truncated) std::cerr << "rate increase truncated queued TX" << std::endl;
      failures += tx_truncated;
      tx_delivery = {};
      tx_truncated = false;
      auto source = make_bladerf_source_c("bladerf=0,numchan=1,feature=default");
      failures += source->set_sample_rate(1e6) != 1e6;
      failures += !paced->start() || !source->start();
      for (int i = 0; i < 64; ++i) failures += paced->work(4096, in, out) != 4096;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      failures += source->set_sample_rate(10e6) != 10e6;
      failures += !paced->stop() || !source->stop();
      if (tx_truncated) std::cerr << "shared RX clock truncated queued TX" << std::endl;
      failures += tx_truncated;
      for (bool rx : {false, true}) {
        tx_delivery = {};
        tx_truncated = false;
        failures += paced->set_sample_rate(1e6) != 1e6;
        failures += !paced->start() || !source->start();
        for (int i = 0; i < 64; ++i) failures += paced->work(4096, in, out) != 4096;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        missing_rate = true;
        try {
          if (rx) source->set_sample_rate(10e6);
          else paced->set_sample_rate(10e6);
          std::cerr << "accepted a missing actual sample rate" << std::endl;
          ++failures;
        } catch (const std::runtime_error &) {}
        missing_rate = false;
        fail_after_rate = true;
        try {
          if (rx) source->set_sample_rate(10e6);
          else paced->set_sample_rate(10e6);
          ++failures;
        } catch (const std::runtime_error &) {}
        fail_after_rate = false;
        failures += !paced->stop() || !source->stop();
        if (tx_truncated) std::cerr << "rate read error truncated queued TX" << std::endl;
        failures += tx_truncated;
      }
    } else if (test == "tx-tag-error") {
      for (unsigned fail : {1u, 2u}) {
        gr::tag_t sob{}, eob{};
        sob.key = pmt::mp("tx_sob");
        eob.key = pmt::mp("tx_eob");
        sob.value = eob.value = pmt::PMT_T;
        eob.offset = 7;
        auto input = gr::blocks::vector_source_c::make(
            std::vector<gr_complex>(8, gr_complex(0.25f, 0.125f)), false, 1, {sob, eob});
        auto sink = make_bladerf_sink_c("bladerf=0,numchan=1,metadata=True,feature=default,sample_format=16bit");
        auto tb = gr::make_top_block("tagged TX error");
        tb->connect(input, 0, sink, 0);
        stream_calls = 0;
        fail_tx_at = fail;
        tb->run();
        std::cout << "failed TX call " << fail << ", submitted " << stream_calls << std::endl;
        failures += stream_calls != fail || enabled != 0 || error_rate_reads != 0;
      }
    } else if (test == "tx-gain") {
      runtime_version = {2, 7, 0, "fixture"};
      auto sink = gr::bladeRF::sink::make("bladerf=0,numchan=1,feature=default");
      for (int step : {0, 1, 2}) {
        if (step > 0) {
          failures += !tx_muted || sink->set_gain(-20) != -20;
          if (step == 2) gain_read_status = BLADERF_ERR_IO;
          try {
            failures += sink->set_gain(0, "dsa") != 0 || step == 2;
          } catch (const std::runtime_error &) {
            failures += step != 2;
          }
          gain_read_status = 0;
          failures += sink->get_gain("dsa") != 0;
          const auto before = gain_writes;
          failures += sink->set_gain(-20) != -20 || gain_writes != before + 1;
        }
        auto tb = gr::make_top_block("restart TX after a stage write");
        auto input = gr::blocks::vector_source_c::make(std::vector<gr_complex>(4096));
        tb->connect(input, 0, sink, 0);
        tb->run();
        if (step && unmuted_gain != -20) {
          std::cerr << "restored TX gain " << unmuted_gain << " instead of -20" << std::endl;
          ++failures;
        }
      }
      pause_gain = true;
      auto write = std::async(std::launch::async, [&] { return sink->set_gain(-18); });
      const auto ready = reading_gain.get_future().wait_for(std::chrono::seconds(2));
      auto stage = std::async(std::launch::async, [&] { return sink->set_gain(-62, "dsa"); });
      const auto early = stage.wait_for(std::chrono::milliseconds(50));
      resume_gain.set_value();
      failures += ready != std::future_status::ready || early != std::future_status::timeout;
      failures += write.get() != -18 || stage.get() != -62;
      if (sink->set_gain(-18) != -18 || sink->get_gain() != -18) {
        std::cerr << "overlapping stage write retained old gain" << std::endl;
        ++failures;
      }
    } else if (test == "gain-range") {
      const std::string args = "bladerf=0,numchan=1,feature=default";
      auto source = make_bladerf_source_c(args);
      auto sink = make_bladerf_sink_c(args);
      const auto rx = source->get_gain_range();
      const auto tx = sink->get_gain_range();
      const auto dsa = sink->get_gain_range("dsa");
      failures += rx.start() != -10 || rx.stop() != 62 || rx.step() != 1;
      failures += std::abs(tx.start() + 23.75) > 1e-5 ||
                  std::abs(tx.stop() - 66) > 1e-5 || std::abs(tx.step() - 0.25) > 1e-5;
      failures += std::abs(dsa.start() + 89.75) > 1e-5 ||
                  dsa.stop() != 0 || std::abs(dsa.step() - 0.25) > 1e-5;
      failures += sink->set_gain(tx.clip(10.5, true)) != 11;
      failures += sink->set_gain(tx.values().at(137)) != 11;
      for (const unsigned minor : {6u, 7u}) {
        runtime_version = {2, static_cast<uint16_t>(minor), 1, "fixture"};
        for (const auto mode : {BLADERF_TUNING_MODE_HOST, BLADERF_TUNING_MODE_FPGA}) {
          tuning = mode;
          failures += !sink->start() || !sink->stop();
          const int minimum = minor == 6 && mode == BLADERF_TUNING_MODE_HOST ? -23 : -24;
          failures += sink->set_gain(tx.start()) != minimum;
          failures += !sink->start();
          if (sink->set_gain(tx.start()) != -24 || applied_gain != -24) {
            std::cerr << "active TX minimum was limited" << std::endl;
            ++failures;
          }
          failures += !sink->stop() || !sink->start() || tx_muted || applied_gain != -24;
          applied_gain = 0;
          failures += sink->set_gain(10) != 10 || tx_muted || applied_gain != 10;
          failures += sink->set_gain(-10, "dsa") != -10 || !sink->stop();
          failures += sink->set_gain(-70, "dsa") != -70 || sink->get_gain("dsa") != -70;
          failures += !sink->start();
          if (applied_gain != -4) std::cerr << "unmute restored stale attenuation" << std::endl;
          failures += applied_gain != -4 || sink->get_gain("dsa") != -70;
          failures += !sink->stop() || sink->set_gain(-40, "dsa") != -40;
          failures += sink->set_gain(9) != 9 || !sink->start() || applied_gain != 9;
          failures += !sink->stop();
        }
      }
      tuning = BLADERF_TUNING_MODE_HOST;
      failures += sink->set_gain(dsa.start(), "dsa") != -90;
      sink->load_gain_calibration(BLADERF_TX, 0, "tx.tbl");
      correction_db[BLADERF_CHANNEL_TX(0)] = 2;
      const auto writes = gain_writes;
      try {
        sink->set_gain(-70, "dsa");
        ++failures;
      } catch (const std::runtime_error &) {}
      failures += gain_writes != writes;
      failures += !sink->start() || sink->set_gain(-70, "dsa") != -70 || !sink->stop();
      sink->enable_gain_calibration(BLADERF_TX, 0, false);
      failures += sink->set_gain(-70, "dsa") != -70;
      failures += !sink->start() || applied_gain != -4 || !sink->stop();
      sink->enable_gain_calibration(BLADERF_TX, 0, true);
      correction_db[BLADERF_CHANNEL_TX(0)] = 1;
      for (const auto mode : {BLADERF_TUNING_MODE_HOST, BLADERF_TUNING_MODE_FPGA}) {
        tuning = mode;
        for (const auto minor : {6, 7}) {
          runtime_version.minor = minor;
          failures += sink->set_gain(-23) != -24;
          if (minor == 6 && mode == BLADERF_TUNING_MODE_HOST) {
            failures += sink->start() || enabled;
            failures += !sink->stop() || sink->set_gain(-22) != -23;
          }
          failures += !sink->start() || tx_muted || applied_gain != sink->get_gain();
          failures += !sink->stop();
        }
      }
      tuning = BLADERF_TUNING_MODE_HOST;
      correction_db.fill(0);
      sink.reset();
      runtime_version = {2, 6, 1, "fixture"};
      auto block = gr::bladeRF::sink::make(args);
      failures += block->set_gain(-24) != -23;
      auto graph = gr::make_top_block("minimum gain after TX starts");
      graph->connect(gr::blocks::null_source::make(sizeof(gr_complex)), 0, block, 0);
      graph->start();
      if (block->set_gain(-24) != -24 || tx_muted || applied_gain != -24) {
        std::cerr << "cached stopped gain after TX start" << std::endl;
        ++failures;
      }
      graph->stop();
      graph->wait();
      failures += source->set_gain(rx.start()) != -10;
    } else if (test == "bandwidth") {
      for (const char *feature : {"default", "oversample"}) {
        for (bool tx : {false, true}) {
          const std::string args =
              std::string("bladerf=0,numchan=2,feature=") + feature;
          bladerf_source_c_sptr source;
          bladerf_sink_c_sptr sink;
          if (tx) {
            sink = make_bladerf_sink_c(args);
          } else {
            source = make_bladerf_source_c(args);
          }
          for (int status : {0, BLADERF_ERR_UNSUPPORTED, BLADERF_ERR_IO,
                             BLADERF_ERR_NODEV}) {
            bandwidth_status = status;
            for (size_t channel : {0u, 1u}) {
              for (double requested : {0.0, 6000000.0, 92000000.0}) {
                bandwidth = 56000000;
                bool threw = false;
                double actual = 0;
                try {
                  if (tx) {
                    actual = sink->set_bandwidth(requested, channel);
                  } else {
                    actual = source->set_bandwidth(requested, channel);
                  }
                } catch (const std::runtime_error &) {
                  threw = true;
                }
                const bool unsupported_oversample =
                    status == BLADERF_ERR_UNSUPPORTED &&
                    std::string(feature) == "oversample";
                failures += threw != (requested > 56000000 || (status != 0 && !unsupported_oversample));
                if (!threw) {
                  failures += actual != bandwidth;
                }
                if (status != 0) {
                  failures += bandwidth != 56000000;
                }
              }
            }
          }
          bandwidth_status = 0;
          bandwidth_read_status = BLADERF_ERR_IO;
          bool threw = false;
          try {
            if (tx) {
              sink->set_bandwidth(6000000);
            } else {
              source->set_bandwidth(6000000);
            }
          } catch (const std::runtime_error &) {
            threw = true;
          }
          failures += !threw;
          bandwidth_read_status = 0;
        }
      }
      auto source = gr::bladeRF::source::make("bladerf=0,numchan=1,feature=default");
      auto sink = gr::bladeRF::sink::make("bladerf=0,numchan=1,feature=default");
      for (bool tx : {false, true}) {
        const auto set = [&](double value) {
          if (tx) return sink->set_bandwidth(value);
          return source->set_bandwidth(value);
        };
        failures += set(6000000) != 6000000;
        bandwidth_read_status = BLADERF_ERR_IO;
        try {
          set(8000000);
          ++failures;
        } catch (const std::runtime_error &) {
          failures += bandwidth != 8000000;
        }
        bandwidth_read_status = 0;
        failures += set(6000000) != 6000000 || bandwidth != 6000000;
      }
    } else if (test == "rx-partial") {
      for (const char *format : {"16bit", "8bit"}) {
        for (int channels : {1, 2}) {
          auto source = make_bladerf_source_c(
              std::string("bladerf=0,feature=default,metadata=True,sample_format=") +
              format + ",numchan=" + std::to_string(channels));
          failures += !source->start();
          if (channels == 2) {
            receive_status = BLADERF_ERR_TIMEOUT;
            gr_vector_const_void_star inputs;
            std::vector<gr_complex> first(2048, {7, 7}), second(first);
            gr_vector_void_star outputs{first.data(), second.data()};
            receive_count = 2044;
            for (int i = 0; i < 4; ++i) {
              failures += source->work(2048, inputs, outputs) != 1022;
              for (const auto &lane : {first.data(), second.data()})
                failures += lane[1021] != gr_complex() || lane[1022] != gr_complex(7, 7);
            }
            for (int invalid : {2043, 2049}) {
              receive_count = invalid;
              failures += source->work(2048, inputs, outputs) != 0;
            }
            receive_status = 0;
          }
          for (int count : {8, 4, 0}) {
            receive_count = count;
            std::array<gr_complex, 16> first, second;
            first.fill(gr_complex(7, 7));
            second.fill(gr_complex(7, 7));
            gr_vector_const_void_star inputs;
            gr_vector_void_star outputs{first.data(), second.data()};
            const int produced = source->work(8, inputs, outputs);
            failures += produced != count / channels;
            for (int channel = 0; channel < channels; ++channel) {
              const gr_complex *output = first.data();
              if (channel != 0) {
                output = second.data();
              }
              failures += !std::all_of(output, output + count / channels,
                  [](gr_complex value) { return value == gr_complex(0, 0); });
              failures += !std::all_of(output + count / channels, output + 16,
                  [](gr_complex value) { return value == gr_complex(7, 7); });
            }
          }
          failures += !source->stop();
        }
      }
    } else if (test == "pmic") {
      for (bool tx : {false, true}) {
        {
          auto tb = gr::make_top_block("bladeRF PMIC forwarding");
          gr::hier_block2_sptr block;
          const std::string args = "bladerf=0,numchan=1,feature=default";
          if (tx) {
            block = gr::bladeRF::sink::make(args);
            tb->connect(gr::blocks::null_source::make(sizeof(gr_complex)), 0, block, 0);
          } else {
            block = gr::bladeRF::source::make(args);
            tb->connect(block, 0, gr::blocks::null_sink::make(sizeof(gr_complex)), 0);
          }
          const auto reg = pmt::mp("CONFIGURATION");
          auto request = gr::blocks::message_strobe::make(reg, 10);
          auto replies = gr::blocks::message_debug::make();
          tb->msg_connect(request, "strobe", block, "pmic_in");
          tb->msg_connect(block, "pmic_out", replies, "store");
          tb->start();
          const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
          while (!replies->num_messages() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
          tb->stop();
          tb->wait();
          failures += !replies->num_messages() || pmt::car(replies->get_message(0)) != reg;
        }
        failures += opens != closes || enabled != 0;
      }
    } else if (test == "antenna-samples") {
      const std::string args = "bladerf=0,numchan=2,feature=default,sample_format=16bit";
      auto source = make_bladerf_source_c(args);
      auto sink = make_bladerf_sink_c(args);
      capture_samples = true;
      for (bool swap : {true, false}) {
        source->set_antenna(swap ? "RX2" : "RX1", 0);
        sink->set_antenna(swap ? "TX2" : "TX1", 0);
        std::array<gr_complex, 2> rx{};
        gr_vector_const_void_star inputs;
        gr_vector_void_star outputs{&rx[0], &rx[1]};
        failures += !source->start() || source->work(2, inputs, outputs) != 1 || !source->stop();
        failures += rx[swap] != gr_complex(0.25f, 0.125f);
        failures += rx[!swap] != gr_complex(-0.5f, 0.375f);
        const gr_complex a(0.25f, 0.125f), b(-0.5f, 0.375f);
        inputs = {&a, &b};
        failures += !sink->start() || sink->work(1, inputs, outputs) != 1 || !sink->stop();
        const std::vector<int16_t> normal{512, 256, -1024, 768};
        const std::vector<int16_t> swapped{-1024, 768, 512, 256};
        failures += captured_samples != (swap ? swapped : normal);
      }
    } else if (test == "antenna-map") {
      runtime_version = {2, 7, 0, "fixture"};
      const std::string args = "bladerf=0,numchan=2,feature=default";
      auto source = gr::bladeRF::source::make(args);
      auto sink = gr::bladeRF::sink::make(args);
      for (bool tx : {false, true}) {
        gain_read_status = BLADERF_ERR_IO;
        const auto before = gain_writes;
        try {
          if (tx) sink->set_gain(20, 0);
          else source->set_gain(20, 0);
          ++failures;
        } catch (const std::runtime_error &) {
          failures += gain_writes != before + 1;
        }
        gain_read_status = 0;
        const auto actual = tx ? sink->set_gain(20, 0) : source->set_gain(20, 0);
        failures += gain_writes != before + 2 || actual != 20;
      }
      failures += sink->set_gain(-23.75, 0) != -24;
      failures += sink->set_gain(-23.75, 0) != -24;
      failures += sink->set_gain(10.75, 0) != 11;
      failures += sink->set_gain(40, 1) != 40;
      pause_gain = true;
      auto write = std::async(std::launch::async, [&] { return source->set_gain(14, 0); });
      const auto ready = reading_gain.get_future().wait_for(std::chrono::seconds(2));
      auto route = std::async(std::launch::async, [&] { return source->set_antenna("RX2", 0); });
      const auto early = route.wait_for(std::chrono::milliseconds(50));
      resume_gain.set_value();
      failures += ready != std::future_status::ready || early != std::future_status::timeout;
      failures += write.get() != 14 || route.get() != "RX2";
      if (source->set_gain(14, 0) != 14 || source->get_gain(0) != 14) {
        std::cerr << "switched RX retained old gain" << std::endl;
        ++failures;
      }
      failures += source->set_antenna("RX1", 0) != "RX1";
      failures += source->set_gain(10.75, 0) != 11;
      failures += source->set_gain(40, "full", 0) != 40;
      const auto before = gain_writes;
      if (source->set_gain(11, 0) != 11 || source->get_gain(0) != 11 ||
          gain_writes != before + 1) {
        std::cerr << "RX gain stage left a stale overall gain" << std::endl;
        ++failures;
      }
      failures += !source->set_gain_mode(true, 0);
      if (source->set_gain(11, 0) != 11 || source->get_gain_mode(0)) {
        std::cerr << "cached RX gain skipped manual mode" << std::endl;
        ++failures;
      }
      failures += source->set_gain(40, 1) != 40;
      failures += source->set_antenna("RX1", 0) != "RX1";
      failures += source->set_antenna("RX1", 1) != "RX1";
      failures += source->get_antenna(0) != "RX2";
      failures += source->set_gain(11, 0) != 11 || source->get_gain(0) != 11;
      failures += source->set_antenna("RX1", 0) != "RX1";
      failures += source->get_antenna(1) != "RX2";
      failures += sink->set_antenna("TX1", 0) != "TX1";
      failures += sink->set_antenna("TX1", 1) != "TX1";
      failures += sink->get_antenna(0) != "TX2";
      failures += sink->set_gain(11, 0) != 11 || sink->get_gain(0) != 11;
      failures += sink->set_antenna("TX1", 0) != "TX1";
      failures += sink->get_antenna(1) != "TX2";
    } else if (test == "antenna-switch" || test == "tx-antenna-switch") {
      const bool tx = test == "tx-antenna-switch";
      bladerf_source_c_sptr source;
      bladerf_sink_c_sptr sink;
      auto tb = gr::make_top_block("bladeRF live antenna switching");
      if (tx) {
        sink = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default");
        tb->connect(gr::blocks::null_source::make(sizeof(gr_complex)), 0, sink, 0);
      } else {
        source = make_bladerf_source_c("bladerf=0,numchan=1,feature=default");
        tb->connect(source, 0, gr::blocks::null_sink::make(sizeof(gr_complex)), 0);
      }
      tb->start();
      auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
      while (stream_calls == 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      if (stream_calls == 0) {
        tb->stop();
        tb->wait();
        std::cerr << "antenna-switch: scheduler did not start" << std::endl;
        return 125;
      }
      const std::string original = tx ? "TX1" : "RX1";
      const auto first = tx ? BLADERF_CHANNEL_TX(0) : BLADERF_CHANNEL_RX(0);
      const auto second = tx ? BLADERF_CHANNEL_TX(1) : BLADERF_CHANNEL_RX(1);
      const std::string target = tx ? "TX2" : "RX2";
      enum fault { enable, disable, invalid };
      for (const auto failure : {enable, disable, invalid, invalid}) {
        const auto attempt = failure == invalid ? "invalid" : target;
        fail_channel = failure == enable ? second : BLADERF_CHANNEL_INVALID;
        fail_disable_once = failure == disable;
        pause_enable = failure == enable;
        auto change = std::async(std::launch::async, [&] {
          try {
            if (tx) sink->set_antenna(attempt);
            else source->set_antenna(attempt);
          } catch (const std::runtime_error &) {
            return true;
          }
          return false;
        });
        if (pause_enable) {
          const auto ready = enabling.get_future().wait_for(std::chrono::seconds(2));
          auto read = std::async(std::launch::async, [&] {
            return tx ? sink->get_antenna() : source->get_antenna();
          });
          const auto early = read.wait_for(std::chrono::milliseconds(50));
          resume_enable.set_value();
          if (ready != std::future_status::ready || read.get() != original ||
              early != std::future_status::timeout) {
            std::cerr << "antenna read exposed a failed switch" << std::endl;
            ++failures;
          }
        }
        failures += !change.get();
        const auto selected = tx ? sink->get_antenna() : source->get_antenna();
        failures += selected != original || enabled != (1u << first);
      }
      fail_disable_once = false;
      fail_channel = BLADERF_CHANNEL_INVALID;
      for (unsigned int lane : {1u, 0u, 1u, 0u}) {
        const std::string antenna = std::string(tx ? "TX" : "RX") + std::to_string(lane + 1);
        channel_count_delay_ms = 20;
        if (tx) {
          failures += sink->set_antenna(antenna) != antenna;
        } else {
          failures += source->set_antenna(antenna) != antenna;
        }
        channel_count_delay_ms = 0;
        const unsigned int before = stream_calls;
        deadline = std::chrono::steady_clock::now() +
                   std::chrono::milliseconds(500);
        while (stream_calls == before &&
               std::chrono::steady_clock::now() < deadline) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const bool resumed = stream_calls != before;
        const auto channel = tx ? BLADERF_CHANNEL_TX(lane) : BLADERF_CHANNEL_RX(lane);
        failures += !resumed || enabled != (1u << channel);
        std::cout << "antenna-switch: " << antenna << " resumed=" << resumed
                  << " enabled=" << enabled << std::endl;
      }
      tb->stop();
      tb->wait();
      failures += enabled != 0;
    } else if (test == "scheduler" || test == "tx-scheduler" ||
               test == "rx-scheduler-stop" || test == "tx-scheduler-stop") {
      auto tb = gr::make_top_block("bladeRF failed startup");
      if (test.find("tx-") == 0) {
        auto input = gr::blocks::vector_source_c::make(
            {{0.25f, 0.125f}, {0.5f, 0.25f}, {0.125f, -0.25f}}, false);
        tb->connect(input, 0,
                    make_bladerf_sink_c("bladerf=0,numchan=1,feature=default"), 0);
      } else {
        tb->connect(make_bladerf_source_c("bladerf=0,numchan=1,feature=default"), 0,
                    gr::blocks::null_sink::make(sizeof(gr_complex)), 0);
      }
      if (test.find("stop") != std::string::npos) {
        receive_status = transmit_status = BLADERF_ERR_TIMEOUT;
        remove_on_work = true;
      } else {
        sync_status = BLADERF_ERR_IO;
      }
      tb->start();
      tb->wait();
      failures += enabled != 0;
      if (test == "tx-scheduler-stop") {
        failures += stream_calls != 1 || captured_samples != std::vector<int16_t>({512, 256});
      } else if (remove_on_work) {
        failures += stream_calls != 3;
      }
    } else if (test == "shared-format") {
      for (const unsigned minor : {6u, 7u}) {
        runtime_version = {2, static_cast<uint16_t>(minor), 1, "fixture"};
        for (const auto mode : {BLADERF_TUNING_MODE_HOST, BLADERF_TUNING_MODE_FPGA}) {
          tuning = mode;
          const std::string args = "bladerf=0,numchan=2,feature=default";
          for (bool tx_first : {false, true}) {
            std::shared_ptr<gr::sync_block> first = make_bladerf_source_c(args);
            std::shared_ptr<gr::sync_block> second = make_bladerf_sink_c(args);
            if (tx_first) first.swap(second);
            if (!first->start()) return 1;
            const auto before = enabled.load();
            const auto configs = sync_calls;
            const bool unsafe = minor < 7 && mode == BLADERF_TUNING_MODE_HOST;
            const bool started = second->start();
            failures += started == unsafe;
            if (unsafe) failures += sync_calls != configs || enabled != before;
            if (started) failures += !second->stop() || enabled != before;
            failures += !first->stop() || enabled != 0;
          }
        }
      }
      tuning = BLADERF_TUNING_MODE_HOST;
      for (bool tx : {false, true}) {
        const std::string args = "bladerf=0,numchan=1,feature=default";
        std::shared_ptr<gr::sync_block> active, standby;
        if (tx) {
          active = make_bladerf_sink_c(args);
          auto second = make_bladerf_sink_c(args);
          second->set_antenna("TX2", 0);
          standby = second;
        } else {
          active = make_bladerf_source_c(args);
          auto second = make_bladerf_source_c(args);
          second->set_antenna("RX2", 0);
          standby = second;
        }
        if (!active->start()) return 1;
        reject_disable = tx ? BLADERF_CHANNEL_TX(0) : BLADERF_CHANNEL_RX(0);
        const auto first = 1u << reject_disable;
        failures += active->stop() || enabled != first;
        failures += active->stop() || enabled != first;
        failures += standby->start() || enabled != first;
        reject_disable = BLADERF_CHANNEL_INVALID;
        failures += !active->stop() || enabled != 0;
        failures += !standby->start() || enabled != (first << 2);
        failures += !standby->stop() || enabled != 0;
        if (!active->start()) return 1;
        reject_disable = tx ? BLADERF_CHANNEL_TX(0) : BLADERF_CHANNEL_RX(0);
        try {
          if (tx) std::static_pointer_cast<bladerf_sink_c>(active)->set_antenna("TX2", 0);
          else std::static_pointer_cast<bladerf_source_c>(active)->set_antenna("RX2", 0);
          ++failures;
        } catch (const std::runtime_error &) {}
        failures += standby->start() || enabled != first;
        reject_disable = BLADERF_CHANNEL_INVALID;
        failures += !standby->start() || enabled != (first << 2);
        failures += !standby->stop() || enabled != 0;
      }
      const std::string args = "bladerf=0,numchan=1,";
      for (const unsigned minor : {6u, 7u}) {
        runtime_version = {2, static_cast<uint16_t>(minor), 1, "fixture"};
        for (bool tx_first : {true, false}) {
          for (const auto &formats : {
                   std::make_pair("feature=default,sample_format=16bit",
                                  "feature=default,sample_format=8bit"),
                   std::make_pair("feature=default,sample_format=16bit",
                                  "feature=default,sample_format=16bit,metadata=True"),
                   std::make_pair("feature=oversample", "feature=oversample,sample_format=16bit_packed")}) {
            std::shared_ptr<gr::sync_block> first;
            if (tx_first) first = make_bladerf_sink_c(args + formats.first);
            else first = make_bladerf_source_c(args + formats.first);
            failures += !first->start();
            const auto before = feature_calls;
            const auto active = enabled.load();
            bool rejected = false;
            try {
              if (tx_first) make_bladerf_source_c(args + formats.second);
              else make_bladerf_sink_c(args + formats.second);
            } catch (const std::runtime_error &error) {
              rejected = std::string(error.what()).find("format") != std::string::npos;
            }
            failures += !rejected || before != feature_calls || active != enabled;
            failures += !first->stop();
          }
        }
        for (bool tx : {false, true}) {
          std::shared_ptr<gr::sync_block> active, spare;
          if (tx) {
            active = make_bladerf_sink_c(args + "sample_format=16bit");
            spare = make_bladerf_sink_c(args + "sample_format=16bit");
          } else {
            active = make_bladerf_source_c(args + "sample_format=16bit");
            spare = make_bladerf_source_c(args + "sample_format=16bit");
          }
          failures += !active->start();
          const auto writes = mux_writes;
          try {
            if (tx) make_bladerf_sink_c(args + "sample_format=16bit");
            else make_bladerf_source_c(args + "sample_format=16bit");
            ++failures;
          } catch (const std::runtime_error &) {
            failures += mux_writes != writes;
          }
          const auto configured = sync_calls;
          const auto modules = enabled.load();
          failures += spare->start() || sync_calls != configured;
          failures += !spare->stop() || enabled != modules;
          standby = spare.get();
          if (tx) {
            std::static_pointer_cast<bladerf_sink_c>(active)->set_antenna("TX2", 0);
          } else {
            std::static_pointer_cast<bladerf_source_c>(active)->set_antenna("RX2", 0);
          }
          failures += standby != nullptr || standby_started;
          failures += !active->stop() || !spare->start() || !spare->stop();
        }
        auto prepared = make_bladerf_source_c(args + "sample_format=16bit");
        prepared_rx = prepared.get();
        auto unused = make_bladerf_source_c(args + "sample_format=16bit");
        failures += prepared_rx != nullptr || started_during_init;
        failures += !prepared->start() || !prepared->stop();
        auto stopped = make_bladerf_source_c(args + "sample_format=16bit");
        failures += !stopped->start() || !stopped->stop();
        auto source = make_bladerf_source_c(args + "sample_format=8bit");
        auto sink = make_bladerf_sink_c(args + "sample_format=8bit");
        failures += !source->start() || !sink->start();
        failures += !source->stop() || stopped->start();
        failures += !sink->stop() || !stopped->start() || !stopped->stop();
      }
    } else if (test == "shared-feature") {
      for (bool tx_first : {true, false}) {
        feature_status = BLADERF_ERR_IO;
        const auto sync_before = sync_calls;
        const auto before = feature_calls;
        try {
          if (tx_first) make_bladerf_sink_c("bladerf=0,numchan=1,feature=default");
          else make_bladerf_source_c("bladerf=0,numchan=1,feature=default");
          ++failures;
        } catch (const std::runtime_error &error) {
          failures += std::string(error.what()).find("Unable to set feature") == std::string::npos;
        }
        if (feature_calls != before + 1) {
          std::cerr << "missing feature failure injection" << std::endl;
          ++failures;
        }
        feature_status = 0;
        failures += opens != closes || sync_calls != sync_before;
        for (bool match : {false, true}) {
          const std::string tx = "bladerf=0,numchan=1,feature=default,sample_format=8bit";
          std::string rx = "bladerf=0,numchan=1,sample_format=8bit,feature=";
          rx += match ? "default" : "oversample";
          std::shared_ptr<gr::sync_block> first, second;
          if (tx_first) first = make_bladerf_sink_c(tx);
          else first = make_bladerf_source_c(rx);
          const auto before = feature_calls;
          bool rejected = false;
          try {
            if (tx_first) second = make_bladerf_source_c(rx);
            else second = make_bladerf_sink_c(tx);
          } catch (const std::runtime_error &error) {
            rejected = std::string(error.what()).find("feature") != std::string::npos;
          }
          failures += rejected == match || opens != closes + 1;
          for (int pass = 0; pass < 2; ++pass) {
            failures += !first->start();
            if (second) failures += !second->start() || !second->stop();
            failures += !first->stop();
          }
          if (feature_calls != before) {
            std::cerr << "shared feature rewritten during startup" << std::endl;
            ++failures;
          }
        }
      }
    } else if (test == "shared") {
      {
        auto source = make_bladerf_source_c("bladerf=0,numchan=1,feature=default");
        {
          auto sink = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default");
          failures += opens != 1;
          failures += !source->start() || !sink->start();
          failures += !source->stop();
          failures += enabled != (1u << BLADERF_CHANNEL_TX(0));
          failures += !sink->stop();
        }
        failures += closes != 0;
      }
    } else if (test == "feature-compatibility") {
      fpga_version.minor = 14;
      for (bool tx : {false, true}) {
        for (const char *option : {"feature=default,sample_format=8bit", "feature=oversample"}) {
          bool rejected = false;
          try {
            const std::string args = std::string("bladerf=0,numchan=1,") + option;
            if (tx) {
              auto sink = make_bladerf_sink_c(args);
            } else {
              auto source = make_bladerf_source_c(args);
            }
          } catch (const std::runtime_error &error) {
            rejected = std::string(error.what()).find("0.15.0") != std::string::npos;
          }
          failures += !rejected || opens != closes;
        }
      }
      {
        auto source = make_bladerf_source_c("bladerf=0,numchan=1,feature=default");
        failures += !source->start() || !source->stop();
      }
      fpga_version.minor = 16;
      runtime_version.minor = 4;
      const unsigned int opened = opens;
      bool rejected = false;
      try {
        auto source = make_bladerf_source_c("bladerf=0,numchan=1,feature=default");
      } catch (const std::runtime_error &error) {
        rejected = std::string(error.what()).find("libbladeRF >= 2.6.1") != std::string::npos;
      }
      failures += !rejected || opens != opened;
    } else if (test == "timeouts") {
      for (bool tx : {false, true}) {
        for (const char *option : {"stream_timeout=0", "stream_timeout=-1",
                                   "stream_timeout_ms=0", "stream_timeout_ms=-5",
                                   "stream_timeout=4294967296"}) {
          const auto before = opens;
          bool rejected = false;
          const std::string args = std::string("bladerf=0,numchan=1,feature=default,") + option;
          try {
            if (tx) {
              make_bladerf_sink_c(args);
            } else {
              make_bladerf_source_c(args);
            }
          } catch (const std::runtime_error &error) {
            rejected = std::string(error.what()).find("stream_timeout") != std::string::npos;
          }
          failures += !rejected || before != opens;
        }
        for (const char *option : {"stream_timeout=20000", "stream_timeout_ms=20000",
                                   "stream_timeout=20000,stream_timeout_ms=0"}) {
          std::shared_ptr<gr::sync_block> block;
          const std::string args = std::string("bladerf=0,numchan=1,feature=default,") + option;
          if (tx) {
            block = make_bladerf_sink_c(args);
          } else {
            block = make_bladerf_source_c(args);
          }
          failures += !block->start() || configured_timeout != 20000;
          std::array<gr_complex, 8> samples{};
          gr_vector_const_void_star inputs{samples.data()};
          gr_vector_void_star outputs{samples.data()};
          failures += block->work(8, inputs, outputs) != 8 || transfer_timeout != 20000;
          failures += !block->stop();
        }
      }
    } else if (test == "trigger-master") {
      for (const auto &config : {std::make_pair(6, true), std::make_pair(6, false),
                                 std::make_pair(7, true), std::make_pair(7, false)}) {
        runtime_version.minor = config.first;
        const bool local = config.second;
        drain_rate = 3000000;
        rx_admitted = {};
        pin_fired = {};
        rate_waiting = {};
        rx_finished = {};
        const std::string args = "bladerf=0,numchan=1,feature=default";
        auto rx = make_bladerf_source_c(args +
            ",trigger0=True,trigger_role0=slave,trigger_signal0=MINI_EXP_1");
        std::string tx_args = args;
        if (local) tx_args += ",trigger0=True,trigger_role0=master,trigger_signal0=MINI_EXP_1";
        auto tx = make_bladerf_sink_c(tx_args);
        if (!rx->start() || (!local && !tx->start())) return 1;
        gr_complex samples[8]{};
        gr_vector_void_star out{samples};
        gr_vector_const_void_star in;
        gated_rate = true;
        auto read = std::async(std::launch::async, [&] { return rx->work(8, in, out); });
        rx_admitted.get_future().wait();
        auto fast = std::async(std::launch::async, [&] {
          try {
            rx->set_sample_rate(100e6);
            return false;
          } catch (const std::runtime_error &) {}
          return check_maximum_rate(*rx) && rx->set_sample_rate(3000000) == 3000000 &&
                 rx->set_sample_rate(3000000.5) == 3000000;
        });
        const auto result = fast.wait_for(std::chrono::milliseconds(200));
        auto rate = std::async(std::launch::async, [&] {
          rate_waiting.set_value();
          return rx->set_sample_rate(2000000);
        });
        rate_waiting.get_future().wait();
        if (config.first == 7) {
          failures += rate.wait_for(std::chrono::milliseconds(200)) != std::future_status::ready ||
                      drain_rate != 2000000;
        } else {
          failures += rate.wait_for(std::chrono::milliseconds(50)) != std::future_status::timeout;
        }
        if (local) {
          failures += !tx->start();
        } else {
          std::vector<gr_complex> payload(4096);
          gr_vector_const_void_star inputs{payload.data()};
          gr_vector_void_star outputs;
          auto send = std::async(std::launch::async, [&] { return tx->work(4096, inputs, outputs); });
          const auto ready = send.wait_for(std::chrono::milliseconds(200));
          pin_fired.set_value();
          if (send.get() != 4096 || ready != std::future_status::ready) {
            std::cerr << "independent TX stalled behind triggered RX rate change" << std::endl;
            ++failures;
          }
        }
        if (read.get() != 8 || rate.get() != 2000000) {
          std::cerr << "RX rate change blocked the TX trigger needed by RX" << std::endl;
          ++failures;
        }
        if (!fast.get() || result != std::future_status::ready) {
          std::cerr << "unchanged or invalid RX rate blocked on samples" << std::endl;
          ++failures;
        }
        gated_rate = false;
        failures += !tx->stop() || !rx->stop();
      }
      runtime_version.minor = 6;
      {
        auto rx = make_bladerf_source_c("bladerf=0,numchan=1,feature=default,"
            "trigger0=True,trigger_role0=master,trigger_signal0=MINI_EXP_1");
        if (!rx->start()) return 1;
        pause_trigger_init = true;
        auto creating = std::async(std::launch::async, [] {
          return make_bladerf_sink_c("bladerf=0,numchan=1,feature=default,"
              "trigger0=True,trigger_role0=slave,trigger_signal0=MINI_EXP_1");
        });
        if (trigger_started.get_future().wait_for(std::chrono::seconds(2)) != std::future_status::ready) {
          resume_trigger.set_value();
          return 1;
        }
        auto stopping = std::async(std::launch::async, [&] { return rx->stop(); });
        const auto early = stopping.wait_for(std::chrono::milliseconds(100));
        resume_trigger.set_value();
        auto tx = creating.get();
        pause_trigger_init = false;
        if (early != std::future_status::timeout) std::cerr << "stop raced TX trigger setup" << std::endl;
        failures += early != std::future_status::timeout || !stopping.get() || !tx || driving || armed;
      }
      {
        measure_drain = true;
        drain_rate = 524288;
        auto tx = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default,buflen=4096,buffers=512,"
            "stream_timeout=3000,trigger0=True,trigger_role0=slave,trigger_signal0=MINI_EXP_1");
        auto rx = make_bladerf_source_c("bladerf=0,numchan=1,feature=default,"
            "trigger0=True,trigger_role0=master,trigger_signal0=MINI_EXP_1");
        if (!tx->start()) return 1;
        std::vector<gr_complex> samples(4096);
        gr_vector_const_void_star in{samples.data()};
        gr_vector_void_star out;
        for (int i = 0; i < 448; ++i) failures += tx->work(4096, in, out) != 4096;
        tx_delivery = std::chrono::steady_clock::now() + std::chrono::milliseconds(3500);
        if (!rx->start()) return 1;
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (!tx->stop() || tx_truncated) {
          std::cerr << "lost playback time after local trigger fired" << std::endl;
          ++failures;
        }
        failures += !rx->stop() || driving || armed || enabled;
        measure_drain = false;
        tx_delivery = {};
        tx_truncated = false;
        drain_rate = 1000000;
      }
      enum StopOrder { rxFirst, txFirst, queryFailure, disarmFailure };
      for (const auto order : {rxFirst, txFirst, queryFailure, disarmFailure}) {
        measure_drain = true;
        auto rx = make_bladerf_source_c("bladerf=0,numchan=1,feature=default,"
            "trigger0=True,trigger_role0=master,trigger_signal0=MINI_EXP_1");
        auto tx = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default,"
            "trigger0=True,trigger_role0=slave,trigger_signal0=MINI_EXP_1");
        if (!tx->start() || !rx->start() || !driving) return 1;
        std::vector<gr_complex> samples(4096);
        gr_vector_const_void_star in{samples.data()};
        gr_vector_void_star out;
        for (int i = 0; i < 6; ++i) failures += tx->work(4096, in, out) != 4096;
        if (order == txFirst) failures += !tx->stop() || !rx->stop();
        else if (order == rxFirst) {
          failures += !rx->stop();
          reject_disarm = true;
          failures += tx->stop();
          reject_disarm = false;
          failures += !tx->stop();
        }
        else {
          if (order == queryFailure) trigger_query_status = BLADERF_ERR_IO;
          reject_disarm = order == disarmFailure;
          failures += rx->stop() || !driving;
          trigger_query_status = 0;
          failures += rx->stop() || !driving;
          failures += tx->stop() == reject_disarm;
          reject_disarm = false;
          failures += !tx->stop() || !rx->stop();
        }
        if (tx_truncated) std::cerr << "released RX master before TX tail" << std::endl;
        failures += tx_truncated || driving || armed || enabled;
        measure_drain = false;
        tx_truncated = false;
        tx_delivery = {};
      }
      {
        measure_drain = true;
        auto rx = make_bladerf_source_c("bladerf=0,numchan=1,feature=default,"
            "trigger0=True,trigger_role0=slave,trigger_signal0=MINI_EXP_1");
        auto tx = make_bladerf_sink_c("bladerf=0,numchan=1,feature=default,"
            "trigger0=True,trigger_role0=master,trigger_signal0=MINI_EXP_1");
        if (!rx->start() || !tx->start() || !driving) return 1;
        std::vector<gr_complex> samples(4096);
        gr_vector_const_void_star in{samples.data()};
        gr_vector_void_star out;
        for (int i = 0; i < 6; ++i) failures += tx->work(4096, in, out) != 4096;
        failures += !tx->stop() || driving || !armed || !rx->stop();
        if (tx_truncated) std::cerr << "released master before TX tail" << std::endl;
        failures += tx_truncated;
        measure_drain = false;
        tx_truncated = false;
      }
      const std::string args = "bladerf=0,numchan=2,feature=default,"
          "trigger1=True,trigger_role1=master,trigger_signal1=MINI_EXP_1";
      for (bool tx_first : {false, true}) {
        std::shared_ptr<gr::sync_block> first = make_bladerf_source_c(args);
        std::shared_ptr<gr::sync_block> second = make_bladerf_sink_c(args);
        if (tx_first) first.swap(second);
        trigger_fire_status = BLADERF_ERR_IO;
        failures += first->start() || driving != 0;
        trigger_fire_status = 0;
        failures += !first->start() || !driving;
        const auto before = arm_calls;
        failures += second->start() || arm_calls != before;
        reject_disarm = true;
        failures += first->stop() || !driving;
        failures += second->start() || arm_calls != before;
        failures += first->stop() || !driving;
        reject_disarm = false;
        failures += !first->stop() || driving != 0;
        failures += !second->start() || !driving;
        failures += !second->stop() || driving != 0;
        failures += !first->start();
        reject_disarm = true;
        failures += first->stop();
        first.reset();
        failures += second->start();
        reject_disarm = false;
        failures += !second->start() || driving != (tx_first ? 1u : 2u);
        failures += !second->stop() || driving != 0;
        failures += !second->start();
        reject_disarm = true;
        failures += second->stop();
        second.reset();
        if (tx_first) first = make_bladerf_sink_c(args);
        else first = make_bladerf_source_c(args);
        const auto writes = arm_calls;
        failures += first->start() || arm_calls != writes;
        reject_disarm = false;
        if (tx_first) second = make_bladerf_source_c(args);
        else second = make_bladerf_sink_c(args);
        failures += !second->start() || !second->stop() || driving;
        trigger_init_status = BLADERF_ERR_IO;
        failures += first->start();
        trigger_init_status = 0;
        failures += !first->start() || !first->stop() || driving;
      }
    } else if (test == "trigger-switch" || test == "tx-trigger-switch") {
      const std::string args = "bladerf=0,numchan=1,feature=default,"
          "trigger0=True,trigger_role0=slave,trigger_signal0=MINI_EXP_1";
      const bool tx = test == "tx-trigger-switch";
      std::shared_ptr<gr::sync_block> block;
      if (tx) block = make_bladerf_sink_c(args);
      else block = make_bladerf_source_c(args);
      if (!block->start() || !armed) return 1;
      std::array<gr_complex, 8> samples{};
      gr_vector_const_void_star inputs{samples.data()};
      gr_vector_void_star outputs{samples.data()};
      wait_for_trigger = true;
      int frames = 0;
      std::thread worker([&] { frames = block->work(8, inputs, outputs); });
      while (!stream_calls) std::this_thread::yield();
      if (tx) {
        failures += std::static_pointer_cast<bladerf_sink_c>(block)->set_antenna("TX2", 0) != "TX2";
      } else {
        failures += std::static_pointer_cast<bladerf_source_c>(block)->set_antenna("RX2", 0) != "RX2";
      }
      worker.join();
      failures += frames != 8 || arm_calls != 2 || disarm_calls != 1 || !armed;
      wait_for_trigger = false;
      failures += block->work(8, inputs, outputs) != 8 || !block->stop();
      if (tx) {
        std::vector<gr_complex> payload(4096, gr_complex(0.25f, 0));
        inputs[0] = payload.data();
        for (int status : {0, BLADERF_ERR_IO}) {
          trigger_query_status = status;
          failures += !block->start() || block->work(4096, inputs, outputs) != 4096;
          failures += !block->stop() || armed || enabled || slave_released;
        }
        trigger_query_status = 0;
        failures += !block->start() || block->work(4096, inputs, outputs) != 4096;
        reject_tx_disable = true;
        failures += block->stop() || !armed || slave_released;
        reject_tx_disable = false;
        failures += !block->stop() || armed || enabled || slave_released;
        slave_fired = true;
        measure_drain = true;
        failures += !block->start();
        for (int i = 0; i < 4; ++i) failures += block->work(4096, inputs, outputs) != 4096;
        trigger_query_status = BLADERF_ERR_IO;
        failures += !block->stop() || armed || enabled || tx_truncated;
        if (tx_truncated) std::cerr << "lost confirmed TX on trigger query failure" << std::endl;
        trigger_query_status = 0;
        block.reset();
        slave_fired = false;
        block = make_bladerf_sink_c(args + ",buffers=2,transfers=1,buflen=4096");
        failures += !block->start();
        for (int i = 0; i < 4; ++i) failures += block->work(4096, inputs, outputs) != 4096;
        slave_fired = true;
        tx_delivery = std::chrono::steady_clock::now() + std::chrono::microseconds(4 * 4096);
        failures += !block->stop() || armed || enabled;
        if (tx_truncated) std::cerr << "muted device queue after trigger" << std::endl;
        failures += tx_truncated;
        block.reset();
        slave_fired = false;
        tx_delivery = {};
        auto switching = make_bladerf_sink_c(args);
        if (!switching->start()) return 1;
        pause_rate_transfer = true;
        auto sending = std::async(std::launch::async, [&] {
          return switching->work(4096, inputs, outputs);
        });
        transfer_admitted.get_future().wait();
        signal_query = true;
        auto change = std::async(std::launch::async, [&] {
          return switching->set_antenna("TX2", 0);
        });
        queried.get_future().wait();
        slave_fired = true;
        resume_rate_transfer.set_value();
        failures += sending.get() != 4096;
        failures += change.get() != "TX2" || !switching->stop() || armed || enabled;
        if (tx_truncated) std::cerr << "truncated TX fired during antenna switch" << std::endl;
        failures += tx_truncated || slave_released;
        switching.reset();
        pause_rate_transfer = false;
        block = make_bladerf_sink_c(args);
        failures += !block->start() || block->work(4096, inputs, outputs) != 4096;
        slave_fired = false;
        tx_delivery = {};
        await_stop = true;
        failures += !block->stop() || armed || enabled || slave_released;
        if (!await_stop) std::cerr << "drained TX after the external gate closed" << std::endl;
        failures += !await_stop;
        await_stop = false;
        block.reset();
        measure_drain = false;
        wait_for_trigger = true;
        for (const auto *metadata : {"", ",metadata=continuous"}) {
          tx1_samples = tx2_samples = stream_calls = 0;
          auto tb = gr::make_top_block("switch while slave TX is gated");
          auto sink = make_bladerf_sink_c(args + metadata);
          payload.resize(16384);
          auto input = gr::blocks::vector_source_c::make(payload);
          tb->connect(input, 0, sink, 0);
          tb->start();
          while (!stream_calls) std::this_thread::yield();
          failures += sink->set_antenna("TX2", 0) != "TX2";
          tb->wait();
          std::cout << metadata << " gated TX1 " << tx1_samples << " TX2 " << tx2_samples << std::endl;
          failures += !tx1_samples || !tx2_samples || tx1_samples + tx2_samples != payload.size();
          failures += slave_released || enabled || armed;
        }
      }
    } else if (test == "trigger-layout") {
      for (bool tx : {false, true}) {
        for (const char *role : {"master", "slave"}) {
          for (const char *signal : {"J51_1", "J71_4", "MINI_EXP_1"}) {
            const std::string args =
                std::string("bladerf=0,numchan=2,feature=default,trigger0=True,trigger1=True,trigger_role0=") +
                role + ",trigger_role1=" + role + ",trigger_signal0=" + signal +
                ",trigger_signal1=" + signal;
            const unsigned int initialized = trigger_init_calls;
            const unsigned int started = arm_calls;
            const unsigned int fired = fire_calls;
            std::shared_ptr<gr::sync_block> block;
            if (tx) {
              block = make_bladerf_sink_c(args);
            } else {
              block = make_bladerf_source_c(args);
            }
            failures += trigger_init_calls != initialized + 1;
            failures += !block->start() || arm_calls != started + 1;
            unsigned int expected_fires = fired;
            if (std::string(role) == "master") {
              ++expected_fires;
            }
            failures += fire_calls != expected_fires;
            failures += !block->stop() || armed != 0 || enabled != 0;
          }
        }
        bool rejected = false;
        const std::string args = "bladerf=0,numchan=2,feature=default,"
            "trigger0=True,trigger1=True,trigger_role0=master,trigger_role1=slave,"
            "trigger_signal0=MINI_EXP_1,trigger_signal1=MINI_EXP_1";
        try {
          if (tx) {
            auto sink = make_bladerf_sink_c(args);
          } else {
            auto source = make_bladerf_source_c(args);
          }
        } catch (const std::runtime_error &error) {
          rejected = std::string(error.what()).find("share") != std::string::npos;
        }
        failures += !rejected;
      }
    } else if (test == "trigger-init") {
      for (int status : {BLADERF_ERR_IO, BLADERF_ERR_NODEV}) {
        trigger_init_status = status;
        for (bool tx : {false, true}) {
          bool threw = false;
          const std::string args = "bladerf=0,numchan=1,feature=default,"
              "trigger0=True,trigger_role0=master,trigger_signal0=MINI_EXP_1";
          try {
            if (tx) {
              auto sink = make_bladerf_sink_c(args);
            } else {
              auto source = make_bladerf_source_c(args);
            }
          } catch (const std::runtime_error &) {
            threw = true;
          }
          failures += !threw || opens != closes || armed != 0;
        }
      }
    } else if (test == "rx-trigger" || test == "tx-trigger") {
      const bool tx = test == "tx-trigger";
      const std::string args = "bladerf=0,numchan=2,feature=default,"
          "trigger0=True,trigger_role0=master,trigger_signal0=MINI_EXP_1,"
          "trigger1=True,trigger_role1=master,trigger_signal1=MINI_EXP_1";
      std::shared_ptr<gr::sync_block> block;
      if (tx) {
        block = make_bladerf_sink_c(args);
      } else {
        block = make_bladerf_source_c(args);
      }
      trigger_fail_channel = BLADERF_CHANNEL_RX(0);
      if (tx) {
        trigger_fail_channel = BLADERF_CHANNEL_TX(0);
      }
      const auto prepared = sync_calls;
      trigger_arm_status = BLADERF_ERR_IO;
      failures += block->start() || armed != 0 || enabled != 0 || allocations != 0;
      failures += sync_calls != prepared;
      trigger_arm_status = 0;
      failures += !block->stop();
      trigger_fire_status = BLADERF_ERR_IO;
      failures += block->start() || armed != 0 || enabled != 0 || allocations != 0;
      trigger_fire_status = 0;
      failures += !block->stop() || !block->start();
      const unsigned int started_arms = arm_calls;
      const unsigned int started_fires = fire_calls;
      failures += !block->start() || arm_calls != started_arms ||
                  fire_calls != started_fires;
      trigger_disarm_status = BLADERF_ERR_IO;
      failures += block->stop() || armed != 0 || enabled != 0 || allocations != 0;
      trigger_disarm_status = 0;
      failures += !block->start() || arm_calls != started_arms + 1;
      trigger_disarm_status = BLADERF_ERR_NODEV;
      const unsigned int stopped_calls = disable_calls;
      const unsigned int stopped_triggers = disarm_calls;
      failures += !block->stop() || armed != 0 || enabled != 0 || allocations != 0;
      failures += disable_calls != stopped_calls || disarm_calls != stopped_triggers + 1;
      trigger_disarm_status = 0;
      failures += !block->stop() || !block->start() || !block->stop();
      failures += armed != 0 || enabled != 0 || allocations != 0;
    } else {
      const bool tx = test.find("tx-") == 0;
      const std::string args = "bladerf=0,numchan=2,feature=default";
      std::shared_ptr<gr::sync_block> block;
      if (tx) {
        block = make_bladerf_sink_c(args);
      } else {
        block = make_bladerf_source_c(args);
      }
      std::array<gr_complex, 16> input, output;
      input.fill(gr_complex(0.25f, 0));
      output.fill(gr_complex(7, 7));
      gr_vector_const_void_star inputs{input.data(), input.data()};
      gr_vector_void_star outputs{output.data(), output.data()};
      if (test.find("start") != std::string::npos) {
        sync_status = BLADERF_ERR_IO;
        failures += block->start();
        failures += block->work(8, inputs, outputs) != gr::block::WORK_DONE;
        sync_status = 0;
        fail_channel = BLADERF_CHANNEL_RX(1);
        if (tx) {
          fail_channel = BLADERF_CHANNEL_TX(1);
        }
        failures += block->start() || enabled != 0;
        failures += block->work(8, inputs, outputs) != gr::block::WORK_DONE;
        fail_channel = BLADERF_CHANNEL_INVALID;
        const auto prepared = sync_calls;
        fail_allocations = true;
        std::atomic<unsigned int> started(0);
        const auto retry = [&] {
          for (int attempt = 0; attempt < 64; ++attempt) {
            if (block->start()) ++started;
          }
        };
        std::thread concurrent(retry);
        retry();
        concurrent.join();
        fail_allocations = false;
        failures += started != 0 || enabled != 0 || sync_calls != prepared;
        for (unsigned int allocation : {1u, 2u}) {
          allocation_failure = allocation;
          failures += block->start() || enabled != 0 || sync_calls != prepared;
          failures += block->work(8, inputs, outputs) != gr::block::WORK_DONE;
        }
      }
      failures += !block->start();
      if (test.find("work") != std::string::npos) {
        receive_status = transmit_status = BLADERF_ERR_NODEV;
        failures += block->work(8, inputs, outputs) != gr::block::WORK_DONE;
        failures += !block->stop() || !block->start();
        receive_status = transmit_status = BLADERF_ERR_TIMEOUT;
        if (!tx) {
          failures += block->work(8, inputs, outputs) != 0;
          failures += block->work(8, inputs, outputs) != 0;
        }
        failures += block->work(8, inputs, outputs) != gr::block::WORK_DONE;
        failures +=
            !std::all_of(output.begin(), output.end(), [](gr_complex value) {
              return value == gr_complex(7, 7);
            });
      }
      if (test.find("stop") != std::string::npos) {
        disable_status = BLADERF_ERR_NODEV;
        if (test.find("stop-error") != std::string::npos) {
          disable_status = BLADERF_ERR_IO;
        }
      }
      const bool stopped = block->stop();
      failures += stopped != (disable_status != BLADERF_ERR_IO);
      if (disable_status == BLADERF_ERR_NODEV) {
        failures += disable_calls != 1;
      }
      const unsigned int stopped_calls = disable_calls;
      failures += block->stop() != stopped;
      if (stopped) failures += disable_calls != stopped_calls;
      else failures += disable_calls == stopped_calls;
      disable_status = receive_status = transmit_status = 0;
      failures += !block->start();
      failures += !block->stop() || enabled != 0;
    }
  } catch (const std::exception &error) {
    std::cerr << test << ": unexpected exception: " << error.what()
              << std::endl;
    ++failures;
  }
  failures += opens != closes || allocations != 0;
  std::cout << test << ": " << failures << " failures; opens=" << opens
            << " closes=" << closes << std::endl;
  return failures != 0;
}
