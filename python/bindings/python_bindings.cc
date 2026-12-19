/*
 * Copyright 2020 Free Software Foundation, Inc.
 *
 * This file is part of GNU Radio
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/stl_bind.h>
#include <bladeRF/ranges.h>
#include <cmath>

PYBIND11_MAKE_OPAQUE(std::vector<gr::bladeRF::range_t>);

#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION
#include <numpy/arrayobject.h>

namespace py = pybind11;

// Headers for binding functions
/**************************************/
// The following comment block is used for
// gr_modtool to insert function prototypes
// Please do not delete
/**************************************/
// BINDING_FUNCTION_PROTOTYPES(
    void bind_source(py::module& m);
    void bind_sink(py::module& m);
// ) END BINDING_FUNCTION_PROTOTYPES


// We need this hack because import_array() returns NULL
// for newer Python versions.
// This function is also necessary because it ensures access to the C API
// and removes a warning.
void* init_numpy()
{
    import_array();
    return NULL;
}

PYBIND11_MODULE(bladeRF_python, m)
{
    // Initialize the numpy C API
    // (otherwise we will see segmentation faults)
    init_numpy();
    m.attr("__version__") = GR_BLADERF_VERSION;

    // Allow access to base block methods
    py::module::import("gnuradio.gr");

    using gr::bladeRF::range_t;
    using gr::bladeRF::meta_range_t;

    py::class_<range_t>(m, "range_t")
        .def(py::init<double>(), py::arg("value") = 0)
        .def(py::init<double, double, double>(),
             py::arg("start"), py::arg("stop"), py::arg("step") = 0)
        .def("start", &range_t::start)
        .def("stop", &range_t::stop)
        .def("step", &range_t::step)
        .def("to_pp_string", &range_t::to_pp_string)
        .def("__str__", &range_t::to_pp_string);

    py::bind_vector<std::vector<range_t>>(m, "_range_vector");
    py::class_<meta_range_t, std::vector<range_t>>(m, "meta_range_t")
        .def(py::init<>())
        .def(py::init<double, double, double>(),
             py::arg("start"), py::arg("stop"), py::arg("step") = 0)
        .def("start", &meta_range_t::start)
        .def("stop", &meta_range_t::stop)
        .def("step", &meta_range_t::step)
        .def("clip", &meta_range_t::clip,
             py::arg("value"), py::arg("clip_step") = false)
        .def("values", [](const meta_range_t &ranges, size_t max_values) {
            const char *error = "Range exceeds max_values. Inspect start, stop and step instead.";
            double count = 0;
            for (const auto &r : ranges) {
                if (r.start() == r.stop()) count += 1;
                else if (!r.step()) count += 2;
                else count += 1 + std::floor((r.stop() - r.start()) / r.step());
                if (!(count <= max_values)) throw py::value_error(error);
            }
            auto values = ranges.values();
            if (values.size() > max_values) throw py::value_error(error);
            return values;
        }, py::arg("max_values") = 1000000)
        .def("to_pp_string", &meta_range_t::to_pp_string)
        .def("__str__", &meta_range_t::to_pp_string);

    m.attr("freq_range_t") = m.attr("meta_range_t");
    m.attr("gain_range_t") = m.attr("meta_range_t");

    /**************************************/
    // The following comment block is used for
    // gr_modtool to insert binding function calls
    // Please do not delete
    /**************************************/
    // BINDING_FUNCTION_CALLS(
    bind_source(m);
    bind_sink(m);
    // ) END BINDING_FUNCTION_CALLS
}
