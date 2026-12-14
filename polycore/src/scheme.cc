// The s7 interpreter behind poly::Scheme.
#include "poly/scheme.hh"

#include "scheme_prelude.hh"

#include <s7.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace poly {

namespace {

using Clock = std::chrono::steady_clock;

s7_scheme* sc(void* interpreter) { return static_cast<s7_scheme*>(interpreter); }
s7_pointer obj(void* object) { return static_cast<s7_pointer>(object); }

// What an object is, for the message of a type error.  Long values are cut:
// the message is shown in one line of the interface.
std::string describe(s7_scheme* s, s7_pointer p) {
  char* text = s7_object_to_c_string(s, p);
  std::string result = text ? text : "?";
  std::free(text);
  if (result.size() > 60) result = result.substr(0, 57) + "...";
  return result;
}

[[noreturn]] void wrongType(s7_scheme* s, s7_pointer p, const char* expected) {
  throw SchemeError(std::string("expected ") + expected + ", got " + describe(s, p));
}

// (%ieee-divide a b): a / b in double arithmetic, whatever b is.  The prelude
// builds its `/` on it.
s7_pointer ieeeDivide(s7_scheme* s, s7_pointer args) {
  const s7_pointer a = s7_car(args), b = s7_cadr(args);
  if (!s7_is_real(a)) return s7_wrong_type_arg_error(s, "%ieee-divide", 1, a, "a real number");
  if (!s7_is_real(b)) return s7_wrong_type_arg_error(s, "%ieee-divide", 2, b, "a real number");
  return s7_make_real(s, s7_number_to_real(s, a) / s7_number_to_real(s, b));
}

// equal? with floats compared as R7RS has it for eqv?, and as Guile does:
// two floats are the same if no arithmetic can tell them apart — so a NaN
// equals a NaN, and 0.0 does not equal -0.0.  (s7 compares them with ==.)
// The construction compares points with equal?, also when a degenerate
// configuration has filled them with NaN.
bool sameObject(s7_scheme* s, s7_pointer a, s7_pointer b, int depth = 0) {
  // Circular structures must not keep this from ending: `depth` bounds the
  // nesting (lists in lists), and a second pointer that walks the list at
  // half the speed meets the first one if the list closes on itself.
  s7_pointer slow = a;
  for (std::size_t steps = 0;; ++steps) {
    if (a == b) return true;
    if (s7_is_pair(a)) {
      if (!s7_is_pair(b) || depth > 1000) return false;
      if (!sameObject(s, s7_car(a), s7_car(b), depth + 1)) return false;
      a = s7_cdr(a);
      b = s7_cdr(b);
      if (steps % 2 == 1) {
        slow = s7_cdr(slow);
        if (slow == a && s7_is_pair(a)) return false;  // circular, and not the same object
      }
      continue;
    }
    const bool floatA = s7_is_real(a) && !s7_is_rational(a), floatB = s7_is_real(b) && !s7_is_rational(b);
    if (floatA || floatB) {
      if (!floatA || !floatB) return false;
      const double x = s7_real(a), y = s7_real(b);
      if (std::isnan(x) || std::isnan(y)) return std::isnan(x) && std::isnan(y);
      return x == y && std::signbit(x) == std::signbit(y);
    }
    if (s7_is_vector(a) && s7_is_vector(b) && !s7_is_float_vector(a) && !s7_is_int_vector(a) &&
        !s7_is_float_vector(b) && !s7_is_int_vector(b)) {
      const s7_int n = s7_vector_length(a);
      if (n != s7_vector_length(b)) return false;
      for (s7_int i = 0; i < n; ++i)
        if (!sameObject(s, s7_vector_ref(s, a, i), s7_vector_ref(s, b, i), depth + 1)) return false;
      return true;
    }
    return s7_is_equal(s, a, b);
  }
}

s7_pointer schemeEqual(s7_scheme* s, s7_pointer args) {
  return s7_make_boolean(s, sameObject(s, s7_car(args), s7_cadr(args)));
}

}  // namespace

// --- Scheme::Value ------------------------------------------------------------------

bool Scheme::Value::isNull() const { return s7_is_null(sc(sc_), obj(p_)); }
bool Scheme::Value::isPair() const { return s7_is_pair(obj(p_)); }
bool Scheme::Value::isFalse() const { return obj(p_) == s7_f(sc(sc_)); }
bool Scheme::Value::isNumber() const { return s7_is_real(obj(p_)); }
bool Scheme::Value::isInteger() const { return s7_is_integer(obj(p_)); }
bool Scheme::Value::isSymbol() const { return s7_is_symbol(obj(p_)); }
bool Scheme::Value::isString() const { return s7_is_string(obj(p_)); }
bool Scheme::Value::isVector() const { return s7_is_vector(obj(p_)); }
bool Scheme::Value::isProcedure() const { return s7_is_procedure(obj(p_)); }

Scheme::Value Scheme::Value::car() const {
  if (!isPair()) wrongType(sc(sc_), obj(p_), "a pair");
  return {sc_, s7_car(obj(p_))};
}

Scheme::Value Scheme::Value::cdr() const {
  if (!isPair()) wrongType(sc(sc_), obj(p_), "a pair");
  return {sc_, s7_cdr(obj(p_))};
}

std::size_t Scheme::Value::length() const {
  // Tortoise and hare, so that a circular list ends in an error too.
  std::size_t n = 0;
  s7_pointer slow = obj(p_), fast = obj(p_);
  while (s7_is_pair(fast)) {
    fast = s7_cdr(fast);
    if (++n % 2 == 0) {
      slow = s7_cdr(slow);
      if (slow == fast && s7_is_pair(fast)) wrongType(sc(sc_), obj(p_), "a proper list");
    }
  }
  if (!s7_is_null(sc(sc_), fast)) wrongType(sc(sc_), obj(p_), "a proper list");
  return n;
}

Scheme::Value Scheme::Value::at(std::size_t i) const {
  s7_pointer p = obj(p_);
  for (; i > 0 && s7_is_pair(p); --i) p = s7_cdr(p);
  if (!s7_is_pair(p)) wrongType(sc(sc_), obj(p_), "a longer list");
  return {sc_, s7_car(p)};
}

std::size_t Scheme::Value::vectorLength() const {
  if (!isVector()) wrongType(sc(sc_), obj(p_), "a vector");
  return std::size_t(s7_vector_length(obj(p_)));
}

Scheme::Value Scheme::Value::vectorAt(std::size_t i) const {
  if (i >= vectorLength()) throw SchemeError("vector index out of range");
  return {sc_, s7_vector_ref(sc(sc_), obj(p_), s7_int(i))};
}

double Scheme::Value::number() const {
  if (!isNumber()) wrongType(sc(sc_), obj(p_), "a real number");
  return s7_number_to_real(sc(sc_), obj(p_));
}

std::size_t Scheme::Value::index() const {
  if (!isInteger() || s7_integer(obj(p_)) < 0) wrongType(sc(sc_), obj(p_), "a non-negative integer");
  return std::size_t(s7_integer(obj(p_)));
}

bool Scheme::Value::boolean() const { return !isFalse(); }

std::string Scheme::Value::symbol() const {
  if (!isSymbol()) wrongType(sc(sc_), obj(p_), "a symbol");
  return s7_symbol_name(obj(p_));
}

std::string Scheme::Value::string() const {
  if (!isString()) wrongType(sc(sc_), obj(p_), "a string");
  return std::string(s7_string(obj(p_)), std::size_t(s7_string_length(obj(p_))));
}

std::string Scheme::Value::repr() const {
  char* text = s7_object_to_c_string(sc(sc_), obj(p_));
  std::string result = text ? text : "";
  std::free(text);
  return result;
}

// --- Scheme -------------------------------------------------------------------------

struct Scheme::Impl {
  s7_scheme* sc = nullptr;
  s7_pointer output = nullptr;      // the string port that collects what the code prints
  s7_int outputLocation = -1;       // its GC protection
  s7_int resultLocation = -1;       // GC protection of the last value returned by load()

  double timeLimit = 30.0;          // seconds; 0 = none
  Clock::time_point started;
  unsigned ticks = 0;
  bool timedOut = false;

  // The interpreter whose code is running; the begin hook is a plain function
  // and finds its state here.  (One evaluation at a time: no threads.)
  static Impl* running;

  // Called by s7 at every `begin` (every body of several forms, every loop
  // iteration): look at the clock now and then, and stop when time is up.
  static void watchdog(s7_scheme*, bool* stop) {
    Impl* self = running;
    if (!self || self->timeLimit <= 0 || (++self->ticks & 0x3ff) != 0) return;
    const std::chrono::duration<double> elapsed = Clock::now() - self->started;
    if (elapsed.count() > self->timeLimit) {
      self->timedOut = true;
      *stop = true;
    }
  }

  void openOutput() {
    output = s7_open_output_string(sc);
    outputLocation = s7_gc_protect(sc, output);
    s7_set_current_output_port(sc, output);
  }

  s7_pointer load(std::string_view code, std::string_view name);
};

Scheme::Impl* Scheme::Impl::running = nullptr;

s7_pointer Scheme::Impl::load(std::string_view code, std::string_view name) {
  // s7 reports an error by printing to the current error port and returning
  // to the top level; a string port in its place tells us that it happened.
  const s7_pointer errors = s7_open_output_string(sc);
  const s7_int errorsLocation = s7_gc_protect(sc, errors);
  const s7_pointer previousErrors = s7_set_current_error_port(sc, errors);

  started = Clock::now();
  ticks = 0;
  timedOut = false;
  Impl* const outer = running;
  running = this;
  s7_set_begin_hook(sc, &watchdog);
  const std::string text(code);  // (a NUL-terminated copy)
  const s7_pointer result = s7_load_c_string(sc, text.c_str(), s7_int(text.size()));
  s7_set_begin_hook(sc, nullptr);
  running = outer;

  const char* printed = s7_get_output_string(sc, errors);
  std::string message = printed ? printed : "";
  s7_set_current_error_port(sc, previousErrors);
  s7_close_output_port(sc, errors);
  s7_gc_unprotect_at(sc, errorsLocation);
  // An error inside (with-output-to-string ...) and the like leaves the
  // current output port redirected: put ours back.
  s7_set_current_output_port(sc, output);

  if (timedOut) {
    char buffer[96];
    std::snprintf(buffer, sizeof buffer, "stopped: still running after %g s (the time limit)", timeLimit);
    throw SchemeError(std::string(name) + ": " + buffer);
  }
  if (!message.empty()) {
    // s7's report starts with a newline and ends with one, and its first
    // lines are written as comments: ";car argument, 1, is ...".
    while (!message.empty() && (message.front() == '\n' || message.front() == ' ')) message.erase(0, 1);
    while (!message.empty() && (message.back() == '\n' || message.back() == ' ')) message.pop_back();
    std::string text;
    for (std::size_t at = 0; at < message.size();) {
      if (message[at] == ';') ++at;
      const std::size_t end = std::min(message.find('\n', at), message.size() - 1);
      text.append(message, at, end - at + 1);
      at = end + 1;
    }
    throw SchemeError(std::string(name) + ": " + text);
  }
  if (resultLocation >= 0) s7_gc_unprotect_at(sc, resultLocation);
  resultLocation = s7_gc_protect(sc, result);
  return result;
}

Scheme::Scheme() : impl_(std::make_unique<Impl>()) {
  impl_->sc = s7_init();
  if (!impl_->sc) throw SchemeError("the Scheme interpreter could not be started");
  impl_->openOutput();
  s7_define_function(impl_->sc, "%ieee-divide", ieeeDivide, 2, 0, false,
                     "(%ieee-divide a b) is a / b in IEEE double arithmetic");
  s7_define_function(impl_->sc, "equal?", schemeEqual, 2, 0, false,
                     "(equal? a b): structural equality; floats as eqv? of R7RS (NaN equals NaN, 0.0 is not -0.0)");
  impl_->load(detail::kSchemePrelude, "prelude");
}

Scheme::~Scheme() {
  if (impl_ && impl_->sc) s7_free(impl_->sc);
}

Scheme::Value Scheme::load(std::string_view code, std::string_view name) {
  return {impl_->sc, impl_->load(code, name)};
}

Scheme::Value Scheme::variable(std::string_view name) const {
  const s7_pointer value = s7_name_to_value(impl_->sc, std::string(name).c_str());
  if (value == s7_undefined(impl_->sc)) throw SchemeError("the variable " + std::string(name) + " is not defined");
  return {impl_->sc, value};
}

bool Scheme::defined(std::string_view name) const {
  return s7_name_to_value(impl_->sc, std::string(name).c_str()) != s7_undefined(impl_->sc);
}

void Scheme::define(std::string_view name, bool value) {
  s7_define_variable(impl_->sc, std::string(name).c_str(), s7_make_boolean(impl_->sc, value));
}

void Scheme::define(std::string_view name, double value) {
  s7_define_variable(impl_->sc, std::string(name).c_str(), s7_make_real(impl_->sc, value));
}

void Scheme::define(std::string_view name, long value) {
  s7_define_variable(impl_->sc, std::string(name).c_str(), s7_make_integer(impl_->sc, value));
}

void Scheme::define(std::string_view name, std::string_view text) {
  s7_define_variable(impl_->sc, std::string(name).c_str(),
                     s7_make_string_with_length(impl_->sc, text.data(), s7_int(text.size())));
}

void Scheme::defineSymbol(std::string_view name, std::string_view symbol) {
  s7_define_variable(impl_->sc, std::string(name).c_str(), s7_make_symbol(impl_->sc, std::string(symbol).c_str()));
}

std::string Scheme::takeOutput() {
  const char* text = s7_get_output_string(impl_->sc, impl_->output);
  std::string result = text ? text : "";
  if (!result.empty()) {
    // A string port cannot be emptied: replace it.
    s7_close_output_port(impl_->sc, impl_->output);
    s7_gc_unprotect_at(impl_->sc, impl_->outputLocation);
    impl_->openOutput();
  }
  return result;
}

void Scheme::setTimeLimit(double seconds) { impl_->timeLimit = seconds > 0 ? seconds : 0.0; }
double Scheme::timeLimit() const { return impl_->timeLimit; }

std::string Scheme::version() { return std::string("s7 ") + S7_VERSION + ", " + S7_DATE; }

}  // namespace poly
