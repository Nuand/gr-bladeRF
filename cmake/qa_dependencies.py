#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright 2026 Nuand LLC.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class qa_dependencies(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="gr-bladerf-dependencies-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        (self.root / "CMakeLists.txt").write_text(
            'cmake_minimum_required(VERSION 3.8)\n'
            'project(qa_dependencies CXX)\n'
            'find_package(PkgConfig REQUIRED)\n'
            f'list(PREPEND CMAKE_MODULE_PATH "{SOURCE_PATH / "cmake/Modules"}")\n'
            'find_package(LibbladeRF REQUIRED)\n')

    def configure(self, headers, library):
        return subprocess.run([
            "cmake", "-S", str(self.root), "-B", str(self.root / "build"),
            "-DLIBBLADERF_INCLUDE_DIRS=" + str(headers),
            "-DLIBBLADERF_LIBRARIES=" + str(library),
        ], capture_output=True, text=True, timeout=30)

    def test_old_headers(self):
        headers = self.root / "legacy"
        headers.mkdir()
        (headers / "libbladeRF.h").write_text('#define LIBBLADERF_API_VERSION (0x02040100)\n')
        result = self.configure(headers, LIBRARY_PATH)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("libbladeRF >= 2.6.1", result.stdout + result.stderr)

    def test_mismatched_library(self):
        library = self.root / "legacy.so"
        subprocess.run([
            "c++", "-shared", "-fPIC", "-x", "c++", "-o", str(library), "-",
        ], input='extern "C" void bladerf_close(void *) {}\n',
            capture_output=True, text=True, check=True, timeout=30)
        result = self.configure(INCLUDE_PATH, library)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("libbladeRF >= 2.6.1", result.stdout + result.stderr)

    def test_matching_dependency(self):
        result = self.configure(INCLUDE_PATH, LIBRARY_PATH)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    @unittest.skipUnless(sys.platform.startswith("linux"), "ELF library install")
    def test_previous_abi_survives_upgrade(self):
        install = ["cmake", "-DCMAKE_INSTALL_PREFIX=/trial", "-P",
                   str(Path.cwd() / "lib" / "cmake_install.cmake")]
        env = dict(os.environ, DESTDIR=str(self.root))
        subprocess.run(install, env=env, check=True)
        current, = (self.root / "trial").rglob("libgnuradio-bladeRF.so")
        previous = current.with_name(current.name + ".1.0.0git")
        binary = previous.with_name(previous.name + ".old")
        binary.write_bytes(b"previous ABI")
        previous.symlink_to(binary.name)
        subprocess.run(install, env=env, check=True)
        self.assertTrue(current.is_file())
        self.assertTrue(previous.is_file(), "upgrade broke the previous SONAME")

    @unittest.skipUnless(sys.platform.startswith("linux"), "staged ELF install")
    def test_installed_consumer(self):
        subprocess.run(["cmake", "--install", ".", "--prefix", "/trial"],
                       env=dict(os.environ, DESTDIR=str(self.root)), check=True)
        config, = (self.root / "trial").rglob("bladeRFConfig.cmake")
        (self.root / "CMakeLists.txt").write_text(
            'cmake_minimum_required(VERSION 3.8)\n'
            'project(consumer CXX)\n'
            'find_package(bladeRF CONFIG REQUIRED NO_DEFAULT_PATH)\n'
            'add_executable(consumer main.cc)\n'
            'target_link_libraries(consumer PRIVATE gnuradio::gnuradio-bladeRF)\n')
        (self.root / "main.cc").write_text(
            '#include <bladeRF/source.h>\n'
            'auto factory = &gr::bladeRF::source::make;\n'
            'int main() { return !factory; }\n')
        dirs = ["-D" + item for item in Path("CMakeCache.txt").read_text().splitlines()
                if item.startswith(("Volk_DIR:", "Gnuradio_DIR:"))]
        subprocess.run(["cmake", "-S", ".", "-B", "build", "-DbladeRF_DIR=" + str(config.parent),
                        *dirs], cwd=self.root, check=True)
        subprocess.run(["cmake", "--build", "build"], cwd=self.root, check=True)

    def test_python_without_testing(self):
        cache = Path("CMakeCache.txt").read_text().splitlines()
        if "ENABLE_PYTHON:BOOL=OFF" in cache:
            self.skipTest("Python bindings disabled")
        dirs = ["-D" + item for item in cache
                if item.startswith(("Volk_DIR:", "Gnuradio_DIR:", "pybind11_DIR:"))]
        result = subprocess.run([
            "cmake", "-S", str(SOURCE_PATH), "-B", str(self.root / "minimal"),
            "-DBUILD_TESTING=OFF", "-DENABLE_PYTHON=ON", "-DENABLE_DOXYGEN=OFF",
            "-DPYTHON_EXECUTABLE=" + sys.executable,
            "-DLIBBLADERF_INCLUDE_DIRS=" + str(INCLUDE_PATH),
            "-DLIBBLADERF_LIBRARIES=" + str(LIBRARY_PATH), *dirs,
        ], capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        tests = subprocess.check_output(["ctest", "-N"], cwd=self.root / "minimal",
                                        text=True, timeout=10)
        self.assertIn("Total Tests: 0", tests)

    def test_reconfigured_headers(self):
        result = self.configure(INCLUDE_PATH, LIBRARY_PATH)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        headers = self.root / "legacy"
        headers.mkdir()
        (headers / "libbladeRF.h").write_text('#define LIBBLADERF_API_VERSION (0x02040100)\n')
        result = self.configure(headers, LIBRARY_PATH)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    SOURCE_PATH = Path(sys.argv.pop(1)).resolve()
    INCLUDE_PATH = Path(sys.argv.pop(1)).resolve()
    LIBRARY_PATH = Path(sys.argv.pop(1)).resolve()
    unittest.main()
