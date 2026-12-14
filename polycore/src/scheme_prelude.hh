// The Scheme code every interpreter starts with: what molihua.scm (and code
// written in its style) needs of R7RS that s7 lacks, and three places where s7
// is brought in line with R7RS and with Guile, the interpreter the
// construction was developed with.  (A fourth, equal?, is replaced from C++:
// see scheme.cc.)
//
// s7 ships an R7RS layer of its own (r7rs.scm), but that file compiles C glue
// with the system's C compiler when it is loaded, which no browser can do.
// The plain definitions below are taken from it (s7 is under the 0-clause BSD
// licence); the three numeric ones are ours.
#pragma once

namespace poly::detail {

inline constexpr const char* kSchemePrelude = R"scheme(
;;; --- Numbers ------------------------------------------------------------------

;;; Division by an inexact zero gives an infinity or a NaN, as IEEE arithmetic,
;;; R7RS and Guile have it; s7 raises an error.  The construction relies on it:
;;; a degenerate configuration then spoils the ribbons it concerns (they come
;;; out as NaN and the host skips their patches) instead of the whole model.
;;; Division by an exact zero remains an error, as everywhere.
(define /
  (let ((s7-divide /))
    (define (divide a b)
      (if (and (real? b) (not (rational? b)) (= b 0.0) (real? a))
          (%ieee-divide a b)
          (s7-divide a b)))
    (lambda (x . ys)
      (cond ((null? ys) (divide 1 x))
            ((null? (cdr ys)) (divide x (car ys)))
            (else (let loop ((acc x) (ys ys))
                    (if (null? ys)
                        acc
                        (loop (divide acc (car ys)) (cdr ys)))))))))

;;; min and max of exact and inexact numbers are inexact (R7RS 6.2.6); s7
;;; returns the smallest (largest) argument as it is.  The difference matters
;;; where a result is later compared with equal?: (equal? 1 1.0) is #f.
(define min
  (let ((s7-min min))
    (lambda args
      (let ((m (apply s7-min args)))
        (if (and (rational? m)
                 (let any-inexact? ((a args))
                   (and (pair? a)
                        (or (not (rational? (car a)))
                            (any-inexact? (cdr a))))))
            (exact->inexact m)
            m)))))

(define max
  (let ((s7-max max))
    (lambda args
      (let ((m (apply s7-max args)))
        (if (and (rational? m)
                 (let any-inexact? ((a args))
                   (and (pair? a)
                        (or (not (rational? (car a)))
                            (any-inexact? (cdr a))))))
            (exact->inexact m)
            m)))))

(define inexact exact->inexact)
(define exact inexact->exact)
(define exact-integer? integer?)
(define (square x) (* x x))
(define (finite? n) (and (number? n) (not (nan? n)) (not (infinite? n))))
(define truncate-quotient quotient)
(define truncate-remainder remainder)
(define floor-remainder modulo)
(define (floor-quotient x y) (floor (/ x y)))

;;; --- Sequences ------------------------------------------------------------------

(define (vector-map p . args) (apply vector (apply map p args)))
(define (string-map p . args) (apply string (apply map p args)))
(define vector-for-each for-each)
(define string-for-each for-each)
(define list-copy copy)
(define (eof-object) #<eof>)

;;; --- Errors ---------------------------------------------------------------------

(define (r7rs-error msg . objs)
  (apply error 'r7rs-error msg objs))
(define (with-exception-handler handler thunk)
  (catch #t thunk
    (lambda args
      (handler (cons (car args) (cadr args))))))
(define (raise obj) (error 'raise obj))
(define (raise-continuable err) (error 'raise err))
(define (error-object? obj) (pair? obj))
(define (error-object-message obj)
  (if (and (pair? obj) (pair? (cdr obj)) (string? (cadr obj))) (cadr obj) ""))
(define (error-object-irritants obj)
  (if (and (pair? obj) (pair? (cdr obj))) (cddr obj) '()))

;;; --- Libraries ------------------------------------------------------------------

;;; Everything is in one environment: (import (scheme base)) and the like are
;;; accepted and do nothing.
(define-macro (import . libraries) #f)

;;; Long lists and vectors are printed in full (s7 abbreviates after a few
;;; elements by default, which would truncate what the writers produce).
(set! (*s7* 'print-length) 1000000000)
)scheme";

}  // namespace poly::detail
