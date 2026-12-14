// Shared by the tests: the files of the repository.
#pragma once

#include <poly/design.hh>

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace test {

// The contents of a file below data/ (POLY_DATA_DIR) or polycore/tests/
// (POLY_TESTS_DIR); throws if it cannot be read.
inline std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

inline std::string script() { return readFile(std::string(POLY_DATA_DIR) + "/scheme/molihua.scm"); }
inline std::string model(const std::string& name) {
  return readFile(std::string(POLY_DATA_DIR) + "/models/" + name + ".obj");
}

}  // namespace test
