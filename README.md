# gr-bladeRF

GNU Radio source and sink blocks for bladeRF devices.

## bladeRF wiki

* [bladeRF wiki](https://github.com/Nuand/bladeRF/wiki)

## Installation

Requires GNU Radio 3.9 or newer, libbladeRF 2.6.1 or newer, and pybind11
development packages. Oversampled 16-bit RX requires libbladeRF 2.7 or newer.
gr-bladeRF provides its own source, sink, and range types. The default
test build needs the GNU Radio blocks development files. For a minimal
runtime build without tests, pass `-DBUILD_TESTING=OFF` to CMake.

Build from the root of the checked-out branch

    mkdir build
    cd build
    cmake ..
    make -j4
    ctest --output-on-failure --no-tests=error
    sudo make install
    sudo ldconfig

Range queries return `gr::bladeRF::meta_range_t` in C++ and `bladeRF.meta_range_t`
in Python. C++ applications using the former `osmosdr` range types must update
their types and rebuild. Rebuild C++ clients to link against the 1.0.1
ABI. Installing into the same prefix preserves binaries of earlier ABIs.
Existing bladeRF GRC block IDs and flowgraphs are unchanged.

## Stream settings

Run one RX block and one TX block per device. For two channels in one
direction, use a single two-channel block. On bladeRF micro, select the
same sample format and enable or disable metadata in both directions. In direct block
arguments, oversampling defaults to 8-bit samples when `sample_format` is
omitted. GNU Radio Companion supplies an explicit format, so select 8-bit
samples for oversampled TX. With libbladeRF 2.7, unpacked 16-bit samples
are also supported for oversampled RX only.

Oversampling requires bladeRF micro. 8-bit samples require bladeRF micro
with FPGA 0.15.0 or newer. With libbladeRF 2.7 and an
older micro FPGA, explicitly select 16-bit RX. Use 16-bit samples
without oversampling on bladeRF 1.0.

Packed samples require bladeRF micro with FPGA 0.16.0 or newer. With
libbladeRF 2.6, use even sample counts for single-channel packed streams.
The block requests pairs from the scheduler. Version 2.7 accepts
individual calls with an odd sample count.

For a CW source or other untagged input, set the sink's **Metadata** to
**Continuous** (`metadata=continuous`). It sends all samples as one immediate
burst, ignores stream tags, and ends the burst on normal stop. To gate TX
with `tx_sob` and `tx_eob` tags on input 0, use **Tagged bursts**
(`metadata=True`). Existing graphs keep their tagged behavior. Both modes
use the metadata sample format and pair with RX `metadata=True` on the same
radio. **Disabled** (`metadata=False`) sends raw samples.

TX with 8-bit metadata requires libbladeRF 2.7 or newer. The USB timeout
applies to individual transfers. On stop, the sink estimates the playback
time of queued samples and waits up to the longer of three seconds or
the USB timeout. Raw TX submits only full native buffers. Pad a finite
transmission to the next buffer boundary before stopping. For example,
with an 8,192-sample buffer on a single packed channel, sample 8,193
stays queued until another 8,191 samples arrive.

On bladeRF micro with host tuning, duplex operation with two RX channels
requires libbladeRF 2.7. Earlier host drivers can disable both RX channels
when TX stops. Use a single RX channel or FPGA tuning on those versions.
If you switch from two RX channels to one on a retained libbladeRF 2.6.1
handle, start RX before TX to replace the saved RX channel layout.
For host-tuned TX on multiple radios in one process, use libbladeRF 2.7
or a build containing `4ba8ab9b6`. Earlier builds, including early 2.6.1,
can share the TX mute state between devices.

RX and TX share a hardware trigger pin. Only one direction may drive it
as master. A second trigger master is rejected when the stream starts.
If disarming failed before close, release the previous master before
starting a master in the other direction. When a local RX master stops,
the block disarms an already triggered TX slave on the same pin so
queued samples can finish playing.

On a micro with libbladeRF 2.7, a rate change can complete while a
triggered RX slave is waiting for its first samples. Wait for the rate
setter to finish before firing. For development builds, use the driver
changes in `3eeb6f65a` and `04db63298`. With older drivers, set the
rate before starting RX to avoid waiting for samples or a timeout.

The hardware reports TX gain in 0.25 dB steps on bladeRF micro. The
libbladeRF gain API accepts whole dB, so requests round to the nearest
integer. The minimum DSA setting of -89.75 dB uses the -90 dB selector.
Before libbladeRF 2.7, host tuning on bladeRF micro can leave TX muted
when the overall gain is set below -23 dB while stopped. The block
limits that setting to -23 dB unless it confirms FPGA tuning. For full
attenuation on a legacy host driver, repeat the request after TX starts.
FPGA tuning and libbladeRF 2.7 support the full range while stopped.
While TX is stopped, setting the `dsa` stage updates the saved overall
gain so the next start restores the requested attenuation. The same
host tuning limit applies. Disable gain calibration before writing
`dsa` while stopped. With calibration enabled, set overall gain or
write the physical stage while running.

## Gain calibration on bladeRF micro

In the source or sink, open the **Channel** tab and set **Gain Calibration**
to `True`. Select a **Gain Calibration File** (`.tbl` or `.csv`). For automatic
lookup, leave the file blank and place `<serial>_rx_gain_cal.tbl` or
`<serial>_tx_gain_cal.tbl` in `~/.config/Nuand/bladeRF/`. libbladeRF converts
a selected CSV to a sibling `.tbl` file. With a single stream, Channel 0
applies to the selected connector, including RX2 or TX2.

Use libbladeRF 2.7 or newer for RX2, TX2 or dual-channel calibration.
The block rejects those loads on 2.6.1 because older drivers select
the first chain even for the second connector. For development builds
of 2.7, use one containing both `47ce94cad` (chain selection) and
`86b58ca98` (refresh both gains on a shared LO retune). The version
number alone cannot identify intermediate builds with both fixes.

The default `False` skips loading. To compare calibrated and uncalibrated
gain while streaming, enter a Boolean QT GUI Check Box variable in **Gain
Calibration**. The graph loads the table at startup even if the box starts
unchecked. A missing or invalid table stops startup. Stop and regenerate
the graph to change files.

In Python or C++, select the antenna, call `load_gain_calibration(file, chan)`
while stopped, then set the gain. Loading enables correction and resets
the gain target to 0 dB. Use `enable_gain_calibration(enabled, chan)` for
live changes. libbladeRF applies corrections during tuning and gain changes.
Calibration cannot recover clipped samples.
If a channel fails to shut down, retry Stop before loading another
table on that device or toggling calibration on the affected channel.

With host tuning on libbladeRF 2.6.1, the sink checks gain readback before
starting a TX channel that has loaded a calibration table. If the corrected
gain is below −23 dB or unavailable, startup fails. For example, a +1 dB
correction takes a −23 dB target to −24 dB. Check the target and correction
or use libbladeRF 2.7 for the full range.

## Sharing a 38.4 MHz clock in GNU Radio Companion

Connect CLKOUT on the provider to CLKIN on the other bladeRF micro. Check
the physical radio assignments after reconnecting USB devices.

For a fixed shared clock, select **Onboard** and enable **Output clock** on
the provider. Select **External** and disable **Output clock** on the follower.
Both radios initialize onboard. The provider enables CLKOUT and waits 100 ms
during construction. The follower switches to CLKIN when its first stream
starts and returns onboard when its last stream stops. The delay and register
readback cannot detect a missing clock cable. Keep CLKOUT connected and
running until the follower stops.

For a runtime switch, start both radios onboard with clock outputs disabled.

Add a horizontal QT GUI Chooser named `shared_clock` with integer radio
buttons for Independent (0, default) and Shared (1). In a Python Snippet
set to Main - After Init, use the block IDs for the provider and follower
in that order. This example uses the receiver as the provider.

    self.clock_control = bladeRF.SharedClock(self, self.bladeRF_source_0, self.bladeRF_sink_0)
    self.clock_control.bind()

In a Main - After Stop snippet, call `self.clock_control.restore()`.
Each change stops and restarts the whole flowgraph. The helper checks
the `stream_running` property on both blocks after restart. A failed
switch attempts to restore the previous mode. Failed recovery leaves
the graph stopped. Clock register readback cannot verify a connected
cable or phase alignment.

## GNU Radio Companion examples

Open an example from the repository root.

    gnuradio-companion apps/fm_receiver.grc
    gnuradio-companion apps/bladerf_cross_loopback.grc

### Two-radio cross-loopback

With Python enabled, installation also places the graph under
`share/gnuradio/examples/bladeRF/` in the install prefix.

**Play starts both transmitters.** Use two bladeRF micro radios with hosted
FPGA images. Check the Device fields before starting. The sink transmits
on instance 0 and the source receives on instance 1. USB instance numbers
can change after reconnecting. Connect TX1 to RX1 and TX2 to RX2 through
suitable RF attenuators. Both radios use their onboard clocks.

The graph starts at 915 MHz and 20 MS/s per channel, with 0.10 amplitude,
−23 dB TX gain and 0 dB RX gain. Look for RX1 near 917 MHz and RX2 near
913 MHz. Move the TX1 offset slider and check that only the RX1 tone moves.
Offsets are percentages of the smaller of sample rate and bandwidth. A
sample rate change also sets the bandwidth to the new rate.

The spectrum and constellation show both channels. If gr-fosphor is
installed, enable the two optional Qt fosphor sinks for separate waterfalls.

## Run on Raspberry
   
   [How to install gr-bladeRF on Raspberry Pi 4
](raspberry/)



