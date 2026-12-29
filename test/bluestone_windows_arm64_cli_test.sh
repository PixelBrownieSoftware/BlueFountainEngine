#!/bin/sh
# Verify native ARM64 Windows PE32+ code generation using a minimal AArch64
# Linux PE loader under QEMU (no ARM64 Windows/Wine runtime required).
# Usage: bluestone_windows_arm64_cli_test.sh <bluestone> <aarch64-gcc> <qemu-aarch64> <sysroot>
set -eu

bluestone=$1
aarch64_gcc=$2
qemu=$3
sysroot=$4
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

if [ ! -x "$qemu" ]; then
    echo "qemu-aarch64 not executable: $qemu" >&2
    exit 2
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-bluestone-winarm64.XXXXXX")
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/run"
"$aarch64_gcc" -O2 "$script_dir/winarm64_pe_loader.c" -o "$dir/loader"
run_guest() {
    exe=$1
    shift
    (cd "$dir/run" && timeout 90 "$qemu" -L "$sysroot" "$dir/loader" "$exe" "$@")
}

cat >"$dir/program.beal" <<'BEAL'
(define (add x y) (+ x y))
(print (add 20 22))
(define (loop n acc)
  (if (= n 0) acc (loop (- n 1) (+ acc n))))
(print (loop 1000 0))
(define (make-counter start)
  (let ((n start))
    (lambda () (set! n (+ n 1)) n)))
(define c (make-counter 10))
(print (c))
(print (c))
(print (list 1 2))
(print (string-append "a" "b"))
(print (equal? (list 1 2) (list 1 2)))
(print (equal? 1.5 1.5))
(print (<= 1.5 2.5))
(print (arg-count))
(print (nth 1 (args)))
(print (file-write "win-probe.txt" "abc"))
(print (file-exists? "win-probe.txt"))
(print (file-read "win-probe.txt"))
(print (file-directory? "."))
(print (> (length (dir-list ".")) 0))
(print (file-delete "win-probe.txt"))
(print (file-exists? "win-probe.txt"))
BEAL

"$bluestone" --elf --target aarch64-windows-win64 "$dir/program.beal" "$dir/program.exe" >"$dir/compile.out"
grep -q '^PE$' "$dir/compile.out"
test -s "$dir/program.exe"
test "$(od -An -tx1 -j0 -N2 "$dir/program.exe" | tr -d ' \n')" = "4d5a"
test "$(od -An -tx1 -j68 -N2 "$dir/program.exe" | tr -d ' \n')" = "64aa"
test "$(od -An -tx1 -j88 -N2 "$dir/program.exe" | tr -d ' \n')" = "0b02"

run_guest "$dir/program.exe" alpha beta >"$dir/run.out" 2>"$dir/run.err"
cat >"$dir/expected" <<'OUT'
42
500500
11
12
(1 2)
"ab"
#t
#t
#t
3
"alpha"
#t
#t
"abc"
#t
#t
#t
#f
OUT
cmp "$dir/expected" "$dir/run.out"

# Projects also compile through the same target dispatch.
mkdir -p "$dir/world"
cat >"$dir/world/manifest.beal" <<'MANIFEST'
(project
  (id "bluestone-win-world")
  (title "Blue Stone Windows World")
  (version "0.1.0")
  (entry "main.beal")
  (files ("main.beal"))
  (save (schema 1)))
MANIFEST
cat >"$dir/world/main.beal" <<'BEAL'
(print (+ 7 8))
BEAL
"$bluestone" --elf --target aarch64-windows-win64 --project "$dir/world" "$dir/world.exe" >"$dir/project.out"
grep -q '^PE$' "$dir/project.out"
chmod +x "$dir/world.exe" 2>/dev/null || true
run_guest "$dir/world.exe" >"$dir/project.run" 2>"$dir/project.err"
printf '15\n' >"$dir/project.expected"
cmp "$dir/project.expected" "$dir/project.run"

# Large stack frames exercise >2048-byte fp-relative slot addressing.
cat >"$dir/bigframe.beal" <<'BEAL'
(define (big x)
BEAL
i=0
while [ "$i" -lt 400 ]; do
    printf '  (let ((a%d (+ x %d)))\n' "$i" "$i" >>"$dir/bigframe.beal"
    i=$((i + 1))
done
i=399
while [ "$i" -gt 0 ]; do
    printf '    (+ a%d\n' "$i" >>"$dir/bigframe.beal"
    i=$((i - 1))
done
printf '      a0' >>"$dir/bigframe.beal"
i=0
while [ "$i" -lt 800 ]; do
    printf ')' >>"$dir/bigframe.beal"
    i=$((i + 1))
done
printf '\n(print (big 2))\n' >>"$dir/bigframe.beal"
"$bluestone" --elf --target aarch64-windows-win64 "$dir/bigframe.beal" "$dir/bigframe.exe" >"$dir/bigframe.compile.out"
grep -q '^PE$' "$dir/bigframe.compile.out"
run_guest "$dir/bigframe.exe" >"$dir/bigframe.run" 2>"$dir/bigframe.err"
printf '80600\n' >"$dir/bigframe.expected"
cmp "$dir/bigframe.expected" "$dir/bigframe.run"

# Reclaiming mark-sweep GC under the Windows runtime.
cat >"$dir/gc.beal" <<'BEAL'
(define failures 0)
(define (check condition code)
  (if condition #t (begin (print code) (set! failures (+ failures 1)) #f)))
(define (churn n)
  (if (= n 0) #t (begin (list n n) (churn (- n 1)))))
(define keep (list 1 2 "three" (list 4 5)))
(define keep-entity (entity-set (entity-create "gc") "hp" 10))
(define keep-symbol (string->symbol "win64-gc-symbol"))
(define keep-float (string->number "3.5"))
(define (make-counter start)
  (let ((n start)) (lambda () (set! n (+ n 1)) n)))
(define counter (make-counter 40))
(define (arg-root x)
  (churn 200)
  (gc-collect)
  (equal? x '(1 2 3)))
(check (= (gc-count) 0) 10)
(check (= (heap-live) 0) 11)
(churn 1000)
(gc-collect)
(check (= (gc-count) 1) 12)
(check (= (gc-collect) (heap-live)) 13)
(check (> (heap-live) 0) 15)
(check (equal? keep '(1 2 "three" (4 5))) 17)
(check (= (entity-get keep-entity "hp") 10) 18)
(check (equal? keep-symbol (string->symbol "win64-gc-symbol")) 20)
(check (= keep-float 3.5) 21)
(check (= (counter) 41) 30)
(gc-collect)
(check (= (counter) 42) 31)
(check (arg-root (list 1 2 3)) 40)
(define (gc-fill-long n acc)
  (if (= n 0)
      acc
      (gc-fill-long (- n 1) (cons (list n n) acc))))
(define gc-long-items (gc-fill-long 300000 nil))
(gc-collect)
(check (= (length gc-long-items) 300000) 80)
(check (= (car (car gc-long-items)) 1) 81)
(if (= failures 0) (print "WINARM64-GC-OK") (exit 1))
BEAL
"$bluestone" --elf --target aarch64-windows-win64 "$dir/gc.beal" "$dir/gc.exe" >"$dir/gc.compile.out"
grep -q '^PE$' "$dir/gc.compile.out"
run_guest "$dir/gc.exe" >"$dir/gc.run" 2>"$dir/gc.err"
printf '"WINARM64-GC-OK"\n' >"$dir/gc.expected"
cmp "$dir/gc.expected" "$dir/gc.run"

echo "Blue Stone Forge ARM64 Windows CLI tests passed"
