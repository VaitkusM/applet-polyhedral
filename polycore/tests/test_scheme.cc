// The interpreter wrapper: evaluation, errors, values, the prelude.
#include <poly/scheme.hh>

#include <doctest.h>

#include <cmath>
#include <string>

using poly::Scheme;
using poly::SchemeError;

TEST_CASE("code is evaluated and values are read") {
  Scheme scheme;
  CHECK(scheme.eval("(+ 1 2)").index() == 3);
  CHECK(scheme.eval("(/ 1 4)").number() == 0.25);
  CHECK(scheme.eval("(define x '(1 2.5 (3 . 4))) x").length() == 3);
  const Scheme::Value x = scheme.variable("x");
  CHECK(x.at(1).number() == 2.5);
  CHECK(x.at(2).isPair());
  CHECK(x.at(2).cdr().index() == 4);
  CHECK(scheme.eval("(vector 1 2 3)").vectorLength() == 3);
  CHECK(scheme.eval("'magic").symbol() == "magic");
  CHECK(scheme.eval("\"text\"").string() == "text");
  CHECK(scheme.eval("'(1 (2 . 3))").repr() == "(1 (2 . 3))");
  CHECK(scheme.eval("#f").isFalse());
  CHECK(scheme.eval("'()").isNull());
}

TEST_CASE("variables are defined from C++") {
  Scheme scheme;
  scheme.define("fullness", 0.7);
  scheme.define("flag?", true);
  scheme.define("count", 12L);
  scheme.define("text", std::string_view("a\nb"));
  scheme.defineSymbol("kind", "cubic-simple");
  CHECK(scheme.eval("(* 2 fullness)").number() == 1.4);
  CHECK(scheme.eval("(if flag? count 0)").index() == 12);
  CHECK(scheme.eval("(string-length text)").index() == 3);
  CHECK(scheme.eval("(eq? kind 'cubic-simple)").boolean());
  CHECK(scheme.defined("fullness"));
  CHECK_FALSE(scheme.defined("no-such-thing"));
  CHECK_THROWS_AS(scheme.variable("no-such-thing"), SchemeError);
}

TEST_CASE("errors are reported, and the interpreter goes on") {
  Scheme scheme;
  CHECK_THROWS_AS(scheme.eval("(car 1)"), SchemeError);
  CHECK_THROWS_AS(scheme.eval("(undefined-procedure 1)"), SchemeError);
  CHECK_THROWS_AS(scheme.eval("(+ 1"), SchemeError);          // unbalanced
  CHECK_THROWS_AS(scheme.eval("(error \"my message\" 42)"), SchemeError);
  try {
    scheme.load("(define (f) (error \"my message\" 42))\n(f)", "test.scm");
    FAIL("no exception");
  } catch (const SchemeError& error) {
    const std::string what = error.what();
    CHECK(what.find("test.scm") != std::string::npos);
    CHECK(what.find("my message") != std::string::npos);
  }
  // Definitions before the failing form remain.
  CHECK_THROWS_AS(scheme.eval("(define kept 5) (car '())"), SchemeError);
  CHECK(scheme.eval("kept").index() == 5);
  // Output is still ours after an error inside a redirection.
  CHECK_THROWS_AS(scheme.eval("(with-output-to-string (lambda () (display \"lost\") (car 1)))"), SchemeError);
  scheme.takeOutput();
  scheme.eval("(display \"seen\")");
  CHECK(scheme.takeOutput() == "seen");
}

TEST_CASE("values of the wrong kind throw instead of crashing") {
  Scheme scheme;
  const Scheme::Value number = scheme.eval("5");
  CHECK_THROWS_AS(number.car(), SchemeError);
  CHECK_THROWS_AS(number.length(), SchemeError);
  CHECK_THROWS_AS(number.vectorLength(), SchemeError);
  CHECK_THROWS_AS(number.symbol(), SchemeError);
  CHECK_THROWS_AS(scheme.eval("'a").number(), SchemeError);
  CHECK_THROWS_AS(scheme.eval("-1").index(), SchemeError);
  CHECK_THROWS_AS(scheme.eval("1.5").index(), SchemeError);
  CHECK_THROWS_AS(scheme.eval("'(1 2 . 3)").length(), SchemeError);
  CHECK_THROWS_AS(scheme.eval("(let ((l (list 1 2 3))) (set-cdr! (cddr l) l) l)").length(), SchemeError);
  CHECK_THROWS_AS(scheme.eval("'(1 2)").at(2), SchemeError);
  CHECK_THROWS_AS(scheme.eval("(vector 1)").vectorAt(1), SchemeError);
}

TEST_CASE("output is collected") {
  Scheme scheme;
  scheme.eval("(display \"a\") (newline) (write 'b) (display 1.5)");
  CHECK(scheme.takeOutput() == "a\nb1.5");
  CHECK(scheme.takeOutput().empty());
  CHECK(scheme.eval("(with-output-to-string (lambda () (display \"inner\")))").string() == "inner");
  CHECK(scheme.takeOutput().empty());
}

TEST_CASE("code that does not end is stopped") {
  Scheme scheme;
  scheme.setTimeLimit(0.2);
  // (Bodies of several forms: see Scheme::setTimeLimit for what is not caught.)
  CHECK_THROWS_AS(scheme.eval("(define (g n) (display \"\") (g n)) (g 1)"), SchemeError);
  CHECK_THROWS_AS(scheme.eval("(do ((i 0 (+ i 1))) (#f) (display \"\") (newline))"), SchemeError);
  CHECK_THROWS_AS(scheme.eval("(let loop ((i 0)) (when (> i -1) (set! i 1) (loop i)))"), SchemeError);
  try {
    scheme.eval("(define (g n) (display \"\") (g n)) (g 1)");
  } catch (const SchemeError& error) {
    CHECK(std::string(error.what()).find("time limit") != std::string::npos);
  }
  scheme.takeOutput();
  // ... and the interpreter works afterwards.
  CHECK(scheme.eval("(+ 1 1)").index() == 2);
}

// Where s7's arithmetic is changed (scheme_prelude.hh, and equal? in scheme.cc).
TEST_CASE("numbers behave as in R7RS and Guile") {
  Scheme scheme;
  SUBCASE("division by an inexact zero follows IEEE") {
    CHECK(std::isnan(scheme.eval("(/ 0.0 0.0)").number()));
    CHECK(scheme.eval("(/ 1.0 0.0)").number() == HUGE_VAL);
    CHECK(scheme.eval("(/ -1 0.0)").number() == -HUGE_VAL);
    CHECK(scheme.eval("(/ 0.0)").number() == HUGE_VAL);
    CHECK(std::isnan(scheme.eval("(/ 0 0.0)").number()));
    CHECK(scheme.eval("(/ 6.0 3 0.0)").number() == HUGE_VAL);
  }
  SUBCASE("division by an exact zero is an error") {
    CHECK_THROWS_AS(scheme.eval("(/ 1 0)"), SchemeError);
    CHECK_THROWS_AS(scheme.eval("(/ 1.0 0)"), SchemeError);
  }
  SUBCASE("ordinary division is unchanged") {
    CHECK(scheme.eval("(/ 6 4)").repr() == "3/2");
    CHECK(scheme.eval("(/ 4/3)").repr() == "3/4");
    CHECK(scheme.eval("(/ 3 1.5)").repr() == "2.0");
    CHECK(scheme.eval("(/ 12 2 3)").repr() == "2");
    CHECK(scheme.eval("(apply / '(1 2))").repr() == "1/2");
  }
  SUBCASE("min and max are inexact if an argument is") {
    CHECK(scheme.eval("(min 0 0.0)").repr() == "0.0");
    CHECK(scheme.eval("(min 1 2.0)").repr() == "1.0");
    CHECK(scheme.eval("(max 3 2.0)").repr() == "3.0");
    CHECK(scheme.eval("(min 1 2)").repr() == "1");
    CHECK(scheme.eval("(max 1/2 1/3)").repr() == "1/2");
    CHECK(scheme.eval("(apply min '(3 1.5 2))").repr() == "1.5");
  }
  SUBCASE("equal? compares floats as eqv?: NaN is NaN, 0.0 is not -0.0") {
    CHECK(scheme.eval("(equal? (/ 0.0 0.0) (/ 0.0 0.0))").boolean());
    CHECK(scheme.eval("(equal? (list 1.0 (/ 0.0 0.0)) (list 1.0 (/ 0.0 0.0)))").boolean());
    CHECK(scheme.eval("(equal? 0.0 -0.0)").isFalse());
    CHECK(scheme.eval("(equal? '(1.5 2 (3 . 4)) '(1.5 2 (3 . 4)))").boolean());
    CHECK(scheme.eval("(equal? '(1.5 2 (3 . 4)) '(1.5 2 (3 . 5)))").isFalse());
    CHECK(scheme.eval("(equal? '(1 2) '(1 2 3))").isFalse());
    CHECK(scheme.eval("(equal? 1 1.0)").isFalse());
    CHECK(scheme.eval("(equal? 1/2 0.5)").isFalse());
    CHECK(scheme.eval("(equal? \"ab\" \"ab\")").boolean());
    CHECK(scheme.eval("(equal? 'a 'a)").boolean());
    CHECK(scheme.eval("(equal? (vector 1 2.0) (vector 1 2.0))").boolean());
    CHECK(scheme.eval("(equal? (vector 1 2.0) (vector 1 2.5))").isFalse());
    CHECK(scheme.eval("(equal? '() '())").boolean());
    CHECK(scheme.eval("(equal? (make-list 50000 1.5) (make-list 50000 1.5))").boolean());
    CHECK(scheme.eval("(let ((a (list 1 2)) (b (list 1 2))) (set-cdr! (cdr a) a) (set-cdr! (cdr b) b) (equal? a b))").isFalse());
    CHECK(scheme.eval("(member 2 '(1 2 3))").boolean());
  }
  SUBCASE("exact rationals and what the construction uses of them") {
    CHECK(scheme.eval("(* 3 4/3)").repr() == "4");
    CHECK(scheme.eval("(sqrt 4)").repr() == "2");
    CHECK(scheme.eval("(sqrt 1/4)").repr() == "1/2");
    CHECK(scheme.eval("(equal? 1 1.0)").isFalse());
    CHECK(scheme.eval("(eqv? 100000 100000)").boolean());
    CHECK(scheme.eval("(string->number \"1\")").repr() == "1");
    CHECK(scheme.eval("(string->number \"1.0\")").repr() == "1.0");
    CHECK(scheme.eval("(string->number \"abc\")").isFalse());
  }
}

TEST_CASE("the R7RS names of the prelude exist") {
  Scheme scheme;
  CHECK(scheme.eval("(import (scheme base)) (vector-map + #(1 2) #(10 20))").repr() == "#(11 22)");
  CHECK(scheme.eval("(let ((sum 0)) (vector-for-each (lambda (x) (set! sum (+ sum x))) #(1 2 3)) sum)").index() == 6);
  CHECK(scheme.eval("(exact (floor 2.5))").repr() == "2");
  CHECK(scheme.eval("(inexact 1/4)").repr() == "0.25");
  CHECK(scheme.eval("(string-ci=? \"V \" \"v \")").boolean());
  CHECK(scheme.eval("(read-line (open-input-string \"one\\ntwo\"))").string() == "one");
  CHECK(scheme.eval("(call/cc (lambda (return) (return 7)))").index() == 7);
  CHECK(scheme.eval("(length (make-list 100000 0))").index() == 100000);
}
