import os

from conan import ConanFile
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.files import copy, load


class CSVReaderConan(ConanFile):
    name = "csvreader"
    description = "Fast, type-safe CSV reader and columnar DataFrame for C++23."
    license = "Apache-2.0"
    author = "Ayush Acharjya"
    url = "https://github.com/Ayush272002/CSVReader"
    homepage = "https://csvreader.ayushacharjya.com/"
    topics = ("csv", "dataframe", "parser", "header-only", "cpp23")
    package_type = "header-library"
    settings = "os", "compiler", "build_type", "arch"
    options = {"with_benchmarks": [True, False]}
    default_options = {"with_benchmarks": False}
    no_copy_source = True
    exports_sources = (
        "VERSION",
        "LICENSE",
        "CMakeLists.txt",
        "cmake/*",
        "include/*",
    )

    def set_version(self):
        self.version = load(self, os.path.join(self.recipe_folder, "VERSION")).strip()

    def build_requirements(self):
        self.test_requires("gtest/1.17.0")
        if self.options.with_benchmarks:
            self.test_requires("benchmark/1.10.0")
            self.test_requires("rapidcsv/8.84")
            self.test_requires("vincentlaucsb-csv-parser/5.3.0")
            self.test_requires("fast-cpp-csv-parser/cci.20240102")
            self.test_requires("dataframe/4.2.0")

    def validate(self):
        check_min_cppstd(self, 23)

    def layout(self):
        cmake_layout(self)

    def generate(self):
        CMakeDeps(self).generate()
        toolchain = CMakeToolchain(self)
        toolchain.user_presets_path = False
        toolchain.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure(variables={
            "CSVREADER_BUILD_TESTS": "OFF",
            "CSVREADER_BUILD_EXAMPLES": "OFF",
            "CSVREADER_HEADER_CHECK": "OFF",
        })

    def package(self):
        CMake(self).install()

    def package_id(self):
        self.info.clear()

    def package_info(self):
        self.cpp_info.bindirs = []
        self.cpp_info.libdirs = []
        self.cpp_info.set_property("cmake_file_name", "csvreader")
        self.cpp_info.set_property("cmake_target_name", "csvreader::csvreader")
