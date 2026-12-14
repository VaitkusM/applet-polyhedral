// Scheme: the interpreter that runs the construction.
//
// The polyhedral design method is written in Scheme (data/scheme/molihua.scm)
// and stays in Scheme, so that a variant of it can be tried while the program
// runs: change the text, evaluate it again, look at the result.  This class
// wraps the s7 interpreter for that purpose:
//
//   poly::Scheme scheme;
//   scheme.define("fullness", 0.7);
//   scheme.load(text, "molihua.scm");            // defines the procedures
//   scheme.eval("(load-model-string model)");     // runs them
//   poly::Scheme::Value ribbons = scheme.variable("ribbons");
//
// Nothing of s7 appears in this header.  The interpreter is given the parts of
// R7RS that s7 lacks or does differently and the construction relies on (see
// scheme_prelude.hh), it cannot reach outside of the process (no shell, no
// loading of compiled code), and a time limit stops most code that does not
// end.
#pragma once

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace poly {

/// Thrown when Scheme code fails — a syntax error, a call of `error`, a
/// value of the wrong type, the time limit — and when a value read from the
/// interpreter is not of the expected kind.  what() is the interpreter's
/// message, with the place in the source where it has one.
struct SchemeError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

class Scheme {
public:
  /// A Scheme object, for reading results.  It is a view: it stays valid as
  /// long as the object is reachable from a Scheme variable, and otherwise
  /// (the value of an expression) until the interpreter next evaluates code.
  /// Every accessor checks the type and throws SchemeError if it does not
  /// fit, so that data produced by an edited script cannot crash the host.
  class Value {
  public:
    bool isNull() const;     ///< the empty list
    bool isPair() const;
    bool isFalse() const;    ///< #f
    bool isNumber() const;   ///< a real number (integer, ratio or float)
    bool isInteger() const;
    bool isSymbol() const;
    bool isString() const;
    bool isVector() const;
    bool isProcedure() const;

    Value car() const;
    Value cdr() const;
    /// Length of a proper list; throws for anything else.
    std::size_t length() const;
    /// Element `i` of a proper list (O(i)).
    Value at(std::size_t i) const;

    std::size_t vectorLength() const;
    Value vectorAt(std::size_t i) const;

    /// A real number as a double (exact ratios are converted).
    double number() const;
    /// A non-negative integer.
    std::size_t index() const;
    bool boolean() const;           ///< #f is false, everything else true
    std::string symbol() const;     ///< the name of a symbol
    std::string string() const;     ///< the characters of a string
    /// The object as `write` prints it.
    std::string repr() const;

  private:
    friend class Scheme;
    Value(void* interpreter, void* object) : sc_(interpreter), p_(object) {}
    void* sc_;
    void* p_;
  };

  Scheme();
  ~Scheme();
  Scheme(const Scheme&) = delete;
  Scheme& operator=(const Scheme&) = delete;

  /// Evaluate a text of any number of forms, as if it were a file called
  /// `name` (the name appears in error messages).  Returns the value of the
  /// last form.  Throws SchemeError; definitions made before the failing
  /// form remain.
  Value load(std::string_view code, std::string_view name = "input");
  /// load() for a short piece of code written in C++.
  Value eval(std::string_view code) { return load(code, "host"); }

  /// The value of a global variable; throws SchemeError if it is not defined.
  Value variable(std::string_view name) const;
  bool defined(std::string_view name) const;

  /// Define (or redefine) a global variable.
  void define(std::string_view name, bool value);
  void define(std::string_view name, double value);
  void define(std::string_view name, long value);
  void define(std::string_view name, std::string_view text);   ///< a string
  void defineSymbol(std::string_view name, std::string_view symbol);
  void defineFalse(std::string_view name) { define(name, false); }

  /// What the code has written to the current output port (display, write,
  /// newline) since the last call; the text is removed.
  std::string takeOutput();

  /// Evaluation is abandoned with a SchemeError after this many seconds
  /// (default 30; 0 = no limit), so that code that does not end need not
  /// freeze the program for good.  This is a safety net with a hole: the
  /// interpreter looks at the clock where it starts a body of several forms
  /// (a procedure, a `do` or `when` with more than one expression in it), so
  /// a loop whose body is a single expression is not stopped.
  void setTimeLimit(double seconds);
  double timeLimit() const;

  /// Version of the interpreter, e.g. "s7 11.9, 14-Dec-2026".
  static std::string version();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace poly
