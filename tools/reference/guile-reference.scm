;;; guile-reference.scm -- the reference results of polycore's tests.
;;;
;;; Runs the ORIGINAL molihua.scm (not the copy in data/scheme) under Guile,
;;; the interpreter it was developed with, for every case of cases.txt, and
;;; prints one line per model and case with checksums of what it computed.
;;; polycore/tests/test_reference.cc computes the same checksums from the
;;; applet's own results (the adapted script, run by s7) and compares.
;;;
;;; Usage (see README.md in this directory):
;;;   guile --no-auto-compile guile-reference.scm <upstream molihua.scm> <models dir> \
;;;         <cases.txt> <model name>
;;;
;;; A line is
;;;   model|case|vertices|offset vertices|ribbon points|non-finite|offset sum|ribbon sum|scale|topology
;;; or  model|case|ERROR  if the construction signals an error.  The sums are
;;; weighted sums of all finite coordinates with pseudo-random weights (so
;;; that any coordinate that changes changes the sum); `scale` is the same sum
;;; of absolute values, to compare against; `topology` is a hash of all index
;;; lists (offset polygons, chamfers, auxiliary polyhedron), loop by loop.

(import (scheme base))
(use-modules (ice-9 rdelim) (ice-9 textual-ports))

(define arguments (command-line))
(define script-file (list-ref arguments 1))
(define models-dir (list-ref arguments 2))
(define cases-file (list-ref arguments 3))
(define model-name (list-ref arguments 4))

;;; The parameters the host defines (viewer/options.cc sets them as floats).
(define fullness #f)
(define edge-based-offsets? #f)
(define shrink-inwards? #f)
(define shrink-outwards? #f)
(define tangent-scale #f)
(define midvector-scale #f)
(define direction-blend-type #f)
(define cubic-cross-degree? #f)
(define only-one-patch #f)

(define (set-defaults!)
  (set! fullness 0.7)
  (set! edge-based-offsets? #f)
  (set! shrink-inwards? #t)
  (set! shrink-outwards? #t)
  (set! tangent-scale (exact->inexact 4/3))
  (set! midvector-scale 1.0)
  (set! direction-blend-type 'magic)
  (set! cubic-cross-degree? #t)
  (set! only-one-patch #f))

(define (words line)
  (let loop ((chars (string->list line)) (word '()) (result '()))
    (define (flush) (if (null? word) result (cons (list->string (reverse word)) result)))
    (cond ((null? chars) (reverse (flush)))
          ((char=? (car chars) #\space) (loop (cdr chars) '() (flush)))
          (else (loop (cdr chars) (cons (car chars) word) result)))))

(define (set-parameter! assignment)
  (let* ((i (string-index assignment #\=))
         (name (string->symbol (substring assignment 0 i)))
         (value (with-input-from-string (substring assignment (+ i 1)) read)))
    (eval `(set! ,name ',value) (current-module))))

;;; --- Checksums (the same in polycore/tests/checksum.hh) ---

(define weight-state 12345)
(define (next-weight!)
  (set! weight-state (modulo (+ (* 1103515245 weight-state) 12345) 2147483648))
  (+ 0.5 (/ (exact->inexact weight-state) 2147483648.0)))

(define sum 0.0)
(define scale 0.0)
(define non-finite 0)
(define (add-number! x)
  (let ((x (exact->inexact x))
        (w (next-weight!)))
    (if (or (nan? x) (inf? x))
        (set! non-finite (+ non-finite 1))
        (begin (set! sum (+ sum (* w x)))
               (set! scale (+ scale (* w (abs x))))))))
(define (add-point! p) (for-each add-number! p))

(define hash 7)
(define (add-index! i)
  (set! hash (modulo (+ (* hash 31) i 1) 1000000007)))
;;; A loop: indices, a concave corner being a pair of two.  `swap?` lists the
;;; pair the other way round, as the viewer reads the chamfers.
(define (add-loop! loop swap?)
  (for-each (lambda (item)
              (cond ((pair? item)
                     (add-index! (if swap? (cdr item) (car item)))
                     (add-index! (if swap? (car item) (cdr item))))
                    (else (add-index! item))))
            loop)
  (add-index! 1000003))
(define (add-face! loops)
  (for-each (lambda (loop) (add-loop! loop #f)) loops)
  (add-index! 1000004))

(define (report case-name)
  (set! weight-state 12345) (set! sum 0.0) (set! scale 0.0) (set! non-finite 0) (set! hash 7)
  (vector-for-each add-point! offset-vertices)
  (let ((offset-sum sum) (ribbon-points 0))
    (set! sum 0.0)
    (vector-for-each
     (lambda (loops)
       (for-each (lambda (loop)
                   (for-each (lambda (ribbon)
                               (set! ribbon-points
                                 (+ ribbon-points (length (car ribbon)) (length (cdr ribbon))))
                               (for-each add-point! (car ribbon))
                               (for-each add-point! (cdr ribbon)))
                             loop))
                 loops))
     ribbons)
    (vector-for-each add-face! offset-faces)
    (do ((i 0 (+ i 1))) ((= i (vector-length vertices)))
      (add-loop! (chamfer i) #t))
    (vector-for-each add-face! (cdr (auxiliary-polyhedron)))
    (for-each (lambda (x) (display x) (display "|"))
              (list model-name case-name (vector-length vertices) (vector-length offset-vertices)
                    ribbon-points non-finite offset-sum sum scale))
    (display hash) (newline)))

(define some-models '())

(define (run-case case-name assignments)
  (set-defaults!)
  (for-each set-parameter! assignments)
  (catch #t
    (lambda ()
      (load script-file)
      ;; The one repair the applet's copy of the script makes (see its
      ;; header): the cubic blend accepts, and ignores, a third argument.
      (let ((original direction-blend))
        (set! direction-blend (lambda (r1 r2 . rest) (original r1 r2))))
      (load-model (string-append models-dir "/" model-name ".obj"))
      (report case-name))
    (lambda args
      (display model-name) (display "|") (display case-name) (display "|ERROR") (newline))))

(call-with-input-file cases-file
  (lambda (port)
    (let loop ((line (read-line port)))
      (unless (eof-object? line)
        (let ((w (words line)))
          (cond ((or (null? w) (char=? (string-ref (car w) 0) #\#)))
                ((string=? (car w) "some:") (set! some-models (cdr w)))
                ((or (string=? (cadr w) "all") (member model-name some-models))
                 (run-case (car w) (cddr w)))))
        (loop (read-line port))))))
