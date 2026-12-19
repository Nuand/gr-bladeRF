# Copyright 2013 Free Software Foundation, Inc.
#
# This file is part of gr-bladeRF
#
# gr-bladeRF is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3, or
# (at your option) any later version.
#
# gr-bladeRF is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with gr-bladeRF; see the file COPYING.  If not, write to
# the Free Software Foundation, Inc., 51 Franklin Street,
# Boston, MA 02110-1301, USA.

########################################################################
# This file included, use CMake directory variables
########################################################################

target_include_directories(gnuradio-bladeRF PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${LIBBLADERF_INCLUDE_DIRS}
    ${Volk_INCLUDE_DIRS}
)

APPEND_LIB_LIST(
    ${LIBBLADERF_LIBRARIES}
    ${Volk_LIBRARIES}
)

list(APPEND gr_bladerf_srcs
    ${CMAKE_CURRENT_SOURCE_DIR}/bladerf_source_c.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/bladerf_sink_c.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/bladerf_common.cc
)
set(gr_bladerf_srcs ${gr_bladerf_srcs} PARENT_SCOPE)

if(BUILD_TESTING AND UNIX AND NOT APPLE)
    find_package(Gnuradio "3.9" REQUIRED COMPONENTS blocks)
    add_executable(qa_bladerf_lifecycle qa_bladerf_lifecycle.cc
        bladerf_source_c.cc bladerf_sink_c.cc bladerf_common.cc)
    target_include_directories(qa_bladerf_lifecycle PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/.. ${LIBBLADERF_INCLUDE_DIRS}
        ${Volk_INCLUDE_DIRS})
    target_link_libraries(qa_bladerf_lifecycle gnuradio-bladeRF
        gnuradio::gnuradio-blocks ${LIBBLADERF_LIBRARIES} ${Volk_LIBRARIES})
    foreach(test options fpga-reload formats scheduler tx-scheduler shared shared-feature shared-format rx-start tx-start
            rx-stop tx-stop rx-stop-error tx-stop-error rx-work tx-work rx-partial
            rx-scheduler-stop tx-scheduler-stop bandwidth gain-range gain-calibration tx-gain samples tx-metadata tx-continuous
            trigger-init trigger-master trigger-switch tx-trigger-switch rx-trigger tx-trigger tx-tag-lanes tx-tag-error tx-drain tx-rate classic-rate tx-clipping tx-spectrum antenna-map antenna-samples trigger-layout
            feature-compatibility timeouts pmic antenna-switch tx-antenna-switch clock-init clock-switch)
        add_test(NAME bladerf.${test} COMMAND qa_bladerf_lifecycle ${test})
        set_tests_properties(bladerf.${test} PROPERTIES TIMEOUT 10)
    endforeach()
    set_tests_properties(bladerf.fpga-reload PROPERTIES ENVIRONMENT "HOME=/test home")
    set_tests_properties(bladerf.tx-drain bladerf.tx-tag-lanes PROPERTIES
        FAIL_REGULAR_EXPRESSION "transmit_with_tags: DEBUG: (TXing|Got [SE]OB)")
endif()
