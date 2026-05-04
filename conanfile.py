from conan import ConanFile

class CSVReaderConan(ConanFile):
    name = "csvreader"
    version = "0.1"

    settings = "os", "compiler", "build_type", "arch"

    requires = [
        "gtest/1.17.0"
    ]

    generators = (
        "CMakeDeps",
        "CMakeToolchain",
    )