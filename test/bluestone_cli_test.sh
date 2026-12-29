#!/bin/sh
# Verify the native Blue Stone Forge (BEAL compiler bsfrg) command-line interface.
set -eu

bluestone=$1
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

dir=$(mktemp -d "${TMPDIR:-/tmp}/bfe-bluestone.XXXXXX")
trap 'rm -rf "$dir"' EXIT

"$bluestone" --help >"$dir/help.out"
grep -q 'Blue Stone Forge' "$dir/help.out"
grep -q -- '--elf' "$dir/help.out"
grep -q -- '--assemble' "$dir/help.out"
grep -q -- '--project' "$dir/help.out"
grep -q -- '--target' "$dir/help.out"
grep -q -- '--package' "$dir/help.out"
grep -q -- '--inspect-payload' "$dir/help.out"
grep -q -- '--sha256' "$dir/help.out"

"$bluestone" --version >"$dir/version.out"
grep -q 'Blue Stone Forge' "$dir/version.out"

if "$bluestone" >"$dir/noargs.out" 2>&1; then
    echo "bluestone accepted no arguments" >&2
    exit 1
else
    status=$?
fi
test "$status" -eq 5
grep -q 'USAGE' "$dir/noargs.out"

cat >"$dir/args.beal" <<'EOF'
(print (arg-count))
(print (nth 1 (args)))
(print (nth 2 (args)))
EOF

"$bluestone" "$dir/args.beal" >"$dir/summary.out"
grep -q '^OK$' "$dir/summary.out"

"$bluestone" --asm "$dir/args.beal" "$dir/args.s" >"$dir/asm.out"
grep -q '^ASM$' "$dir/asm.out"
test -s "$dir/args.s"

"$bluestone" --assemble "$dir/args.s" "$dir/args-assembled" >"$dir/assemble.out"
grep -q '^ELF$' "$dir/assemble.out"
test -s "$dir/args-assembled"
chmod +x "$dir/args-assembled"

"$bluestone" --elf "$dir/args.beal" "$dir/args-direct" >"$dir/elf.out"
grep -q '^ELF$' "$dir/elf.out"
test -s "$dir/args-direct"
chmod +x "$dir/args-direct"
cmp "$dir/args-assembled" "$dir/args-direct"

printf '3\n"alpha"\n"beta"\n' >"$dir/expected"
"$dir/args-assembled" alpha beta >"$dir/assembled-run.out"
cmp "$dir/expected" "$dir/assembled-run.out"
"$dir/args-direct" alpha beta >"$dir/direct-run.out"
cmp "$dir/expected" "$dir/direct-run.out"

# Manifest-aware project compilation preserves project-file root resolution
# and loads manifest files in listed order.
mkdir -p "$dir/world"
cat >"$dir/world/manifest.beal" <<'EOF'
(project
  (id "bluestone-cli-world")
  (title "Blue Stone CLI World")
  (version "0.1.0")
  (entry "main.beal")
  (files ("lib.beal" "main.beal"))
  (save (schema 1)))
EOF
cat >"$dir/world/lib.beal" <<'EOF'
(define (double x) (* x 2))
EOF
cat >"$dir/world/main.beal" <<'EOF'
(load-file (project-file "lib.beal"))
(print (double 21))
(print (string? (file-read (project-file "data.txt"))))
EOF
printf 'world data' >"$dir/world/data.txt"

"$bluestone" --project "$dir/world" >"$dir/project-summary.out"
grep -q '^OK$' "$dir/project-summary.out"

"$bluestone" --asm --project "$dir/world" "$dir/project.s" >"$dir/project-asm.out"
grep -q '^ASM$' "$dir/project-asm.out"
test -s "$dir/project.s"

"$bluestone" --elf --project "$dir/world" "$dir/project" >"$dir/project-elf.out"
grep -q '^ELF$' "$dir/project-elf.out"
test -s "$dir/project"
chmod +x "$dir/project"
"$dir/project" >"$dir/project-run.out"
printf '42\n#t\n' >"$dir/project.expected"
cmp "$dir/project.expected" "$dir/project-run.out"

if "$bluestone" --elf --project "$dir/no-such-world" "$dir/nope" >"$dir/nope.out" 2>&1; then
    echo "missing manifest project unexpectedly compiled" >&2
    exit 1
else
    status=$?
    test "$status" -eq 2
fi

cat >"$dir/dispatch.beal" <<'EOF'
(define x 10)
(define (bump) (set! x (+ x 1)) x)
(define-persistent saved 5)
(print (>= (dispatch-count) 3))
(print (dispatch-name (dispatch-find "x")))
(print (dispatch-flags (dispatch-find "x")))
(print (dispatch-flags (dispatch-find "saved")))
(print (dispatch-ref (dispatch-find "x")))
(print (dispatch-set! (dispatch-find "x") 42))
(print x)
(print (number? (dispatch-find "bump")))
(print (dispatch-find "missing"))
EOF
"$bluestone" --asm "$dir/dispatch.beal" "$dir/dispatch.s" >"$dir/dispatch-asm.out"
grep -q '^bsfrg_dispatch_entries:$' "$dir/dispatch.s"
grep -q '^bsfrg_dispatch_name_0:$' "$dir/dispatch.s"
grep -q '^\.quad bsfrg_dispatch_name_0$' "$dir/dispatch.s"
"$bluestone" --elf "$dir/dispatch.beal" "$dir/dispatch" >"$dir/dispatch-elf.out"
chmod +x "$dir/dispatch"
"$dir/dispatch" >"$dir/dispatch-run.out"
cat >"$dir/dispatch.expected" <<'EOF'
#t
"x"
0
1
10
42
42
#t
nil
EOF
cmp "$dir/dispatch.expected" "$dir/dispatch-run.out"

# Target selection: x86-64 is ready and byte-identical to the default target;
# planned targets fail cleanly with TARGETERR.
"$bluestone" --elf --target x86_64-linux "$dir/args.beal" "$dir/args-target" >"$dir/target-elf.out"
grep -q '^ELF$' "$dir/target-elf.out"
chmod +x "$dir/args-target"
cmp "$dir/args-direct" "$dir/args-target"

"$bluestone" --elf --target riscv64-linux "$dir/args.beal" "$dir/args-rv" >"$dir/target-rv.out"
grep -q '^ELF$' "$dir/target-rv.out"
test -s "$dir/args-rv"
rv_machine=$(od -An -tx1 -j18 -N2 "$dir/args-rv" | tr -d ' \n')
test "$rv_machine" = "f300"
rv_flags=$(od -An -tx1 -j48 -N4 "$dir/args-rv" | tr -d ' \n')
test "$rv_flags" = "04000000"

if "$bluestone" --elf --target x86_64-macos "$dir/args.beal" "$dir/args-win" >"$dir/target-win.out" 2>&1; then
    echo "bluestone compiled a planned target silently" >&2
    exit 1
else
    status=$?
    test "$status" -eq 13
fi
grep -q '^TARGETERR$' "$dir/target-win.out"


cat >"$dir/arm.beal" <<'EOF'
(print (+ 1 2))
EOF
"$bluestone" --elf --target aarch64-linux "$dir/arm.beal" "$dir/arm-bin" >"$dir/target-arm.out"
grep -q '^ELF$' "$dir/target-arm.out"
test -s "$dir/arm-bin"
arm_machine=$(od -An -tx1 -j18 -N2 "$dir/arm-bin" | tr -d ' \n')
test "$arm_machine" = "b700"
"$bluestone" --elf --target x86_64-windows-win64 "$dir/arm.beal" "$dir/win.exe" >"$dir/target-pe.out"
grep -q '^PE$' "$dir/target-pe.out"
test -s "$dir/win.exe"
win_machine=$(od -An -tx1 -j68 -N2 "$dir/win.exe" | tr -d ' \n')
test "$win_machine" = "6486"

"$bluestone" --elf --target aarch64-windows-win64 "$dir/arm.beal" "$dir/winarm.exe" >"$dir/target-pearm.out"
grep -q '^PE$' "$dir/target-pearm.out"
test -s "$dir/winarm.exe"
winarm_machine=$(od -An -tx1 -j68 -N2 "$dir/winarm.exe" | tr -d ' \n')
test "$winarm_machine" = "64aa"

# Mark-sweep GC handles long flat pair structures without overflowing its
# mark worklist.
cat >"$dir/gc-stack.beal" <<'EOF'
(define (fill-long n acc)
  (if (= n 0)
      acc
      (fill-long (- n 1) (cons (list n n) acc))))
(define items (fill-long 300000 nil))
(print (length items))
(print (gc-collect))
(print (length items))
EOF
"$bluestone" --elf "$dir/gc-stack.beal" "$dir/gc-stack" >"$dir/gc-stack-elf.out"
grep -q '^ELF$' "$dir/gc-stack-elf.out"
chmod +x "$dir/gc-stack"
"$dir/gc-stack" >"$dir/gc-stack-run.out"
if [ "$(sed -n '1p' "$dir/gc-stack-run.out")" != "300000" ] ||
   [ "$(sed -n '3p' "$dir/gc-stack-run.out")" != "300000" ]; then
    echo "GC mark-stack long-list stress test failed" >&2
    exit 1
fi

# SHA-256 command and payload envelope commands.
printf 'abc' >"$dir/abc.txt"
"$bluestone" --sha256 "$dir/abc.txt" >"$dir/sha.out"
grep -q '^ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad$' "$dir/sha.out"

"$bluestone" --wrap-payload x86_64-linux "$dir/args-direct" "$dir/args.bfep" >"$dir/wrap.out"
grep -q '^PAYLOAD$' "$dir/wrap.out"
test -s "$dir/args.bfep"
"$bluestone" --inspect-payload "$dir/args.bfep" >"$dir/inspect.out"
grep -q '^PAYLOAD-OK$' "$dir/inspect.out"
grep -q '^target=x86_64-linux-sysv$' "$dir/inspect.out"
grep -q '^host-sha256=none$' "$dir/inspect.out"
grep -q '^payload-length=' "$dir/inspect.out"
grep -q '^payload-sha256=[0-9a-f]\{64\}$' "$dir/inspect.out"

# Packaging copies the grey-box host artifact, writes payload.bfep and a
# structured manifest with version/target/checksum metadata.  Use an ELF host
# fixture so the copy also exercises binary (NUL-containing) file I/O.
cp "$dir/args-direct" "$dir/host.bin"
"$bluestone" --package x86_64-linux "$dir/host.bin" "0.1.0-test" \
    "$dir/args-direct" "$dir/bundle" >"$dir/package.out"
grep -q '^PACKAGED$' "$dir/package.out"
grep -q '^target=x86_64-linux-sysv$' "$dir/package.out"
test -f "$dir/bundle/payload.bfep"
test -f "$dir/bundle/platform-host"
test -x "$dir/bundle/platform-host"
test -f "$dir/bundle/manifest.beal"
cmp "$dir/host.bin" "$dir/bundle/platform-host"
"$bluestone" --inspect-payload "$dir/bundle/payload.bfep" >"$dir/bundle-inspect.out"
grep -q '^PAYLOAD-OK$' "$dir/bundle-inspect.out"
grep -q '^host-id=blue-fountain-platform-host$' "$dir/bundle-inspect.out"
grep -q '^host-sha256=[0-9a-f]\{64\}$' "$dir/bundle-inspect.out"
grep -q '^payload-sha256=[0-9a-f]\{64\}$' "$dir/bundle-inspect.out"
test "$(head -c 4 "$dir/bundle/payload.bfep")" = "BFEP"
grep -q 'target "x86_64-linux-sysv"' "$dir/bundle/manifest.beal"
grep -q '(blue-fountain-bundle' "$dir/bundle/manifest.beal"
grep -q 'payload-file "payload.bfep"' "$dir/bundle/manifest.beal"
grep -q 'host-file "platform-host"' "$dir/bundle/manifest.beal"
grep -q 'host-version "0.1.0-test"' "$dir/bundle/manifest.beal"
grep -q 'host-id "blue-fountain-platform-host"' "$dir/bundle/manifest.beal"
expected_payload_sha=$("$bluestone" --sha256 "$dir/args-direct")
grep -q "payload-sha256 \"$expected_payload_sha\"" "$dir/bundle/manifest.beal"
expected_host_sha=$("$bluestone" --sha256 "$dir/host.bin")
grep -q "host-sha256 \"$expected_host_sha\"" "$dir/bundle/manifest.beal"

# Backend-aware compile bundles copy the matching prebuilt platform host next
# to the compiled payload instead of embedding platform/renderer code.
bluestone_dir=$(CDPATH= cd -- "$(dirname -- "$bluestone")" && pwd)
if [ -x "$bluestone_dir/platform-host" ]; then
    cat >"$dir/bundle-program.beal" <<'EOF'
(print "BUNDLE-COMPILE-OK")
EOF
    "$bluestone" --elf --backend headless \
        "$dir/bundle-program.beal" "$dir/compiled-bundle" >"$dir/compile-bundle.out"
    grep -q '^BUNDLED$' "$dir/compile-bundle.out"
    grep -q '^backend=HEADLESS$' "$dir/compile-bundle.out"
    grep -q '^target=x86_64-linux-sysv$' "$dir/compile-bundle.out"
    test -f "$dir/compiled-bundle/payload.bfep"
    test -f "$dir/compiled-bundle/platform-host"
    test -x "$dir/compiled-bundle/platform-host"
    test -f "$dir/compiled-bundle/manifest.beal"
    test ! -f "$dir/compiled-bundle/.payload.tmp"
    cmp "$bluestone_dir/platform-host" "$dir/compiled-bundle/platform-host"
    "$bluestone" --inspect-payload "$dir/compiled-bundle/payload.bfep" \
        >"$dir/compiled-inspect.out"
    grep -q '^PAYLOAD-OK$' "$dir/compiled-inspect.out"
    grep -q '^target=x86_64-linux-sysv$' "$dir/compiled-inspect.out"
    grep -q '^host-sha256=[0-9a-f]\{64\}$' "$dir/compiled-inspect.out"
    (cd "$dir/compiled-bundle" && ./platform-host >"$dir/compiled-run.out")
    grep -q '^"BUNDLE-COMPILE-OK"$' "$dir/compiled-run.out"

    # A project bundle with explicit host path, host version and backend.
    "$bluestone" --elf --backend headless --host "$bluestone_dir/platform-host" \
        --host-version "0.2.0-test" --project "$dir/world" \
        "$dir/project-bundle" >"$dir/project-bundle.out"
    grep -q '^BUNDLED$' "$dir/project-bundle.out"
    grep -q '^host-version=0.2.0-test$' "$dir/project-bundle.out"
    grep -q 'host-version "0.2.0-test"' "$dir/project-bundle/manifest.beal"
    (cd "$dir/project-bundle" && ./platform-host >"$dir/project-bundle-run.out")
    tail -n 2 "$dir/project-bundle-run.out" >"$dir/project-bundle-run.tail"
    cmp "$dir/project.expected" "$dir/project-bundle-run.tail"

    # Auto-discovery skips sibling hosts whose metadata names another backend.
    if [ -x build/linux-x11/bin/platform-host ]; then
        "$bluestone" --elf --backend x11 \
            "$dir/bundle-program.beal" "$dir/auto-x11-bundle" \
            >"$dir/auto-x11.out"
        grep -q '^BUNDLED$' "$dir/auto-x11.out"
        grep -q '^backend=X11$' "$dir/auto-x11.out"
        cmp build/linux-x11/bin/platform-host \
            "$dir/auto-x11-bundle/platform-host"
    fi
    if [ -x build/windows-wine/bin/platform-host.exe ]; then
        "$bluestone" --elf --backend win32 \
            "$dir/bundle-program.beal" "$dir/auto-win-bundle" \
            >"$dir/auto-win.out"
        grep -q '^BUNDLED$' "$dir/auto-win.out"
        grep -q '^backend=WIN32$' "$dir/auto-win.out"
        grep -q '^target=x86_64-windows-win64$' "$dir/auto-win.out"
        cmp build/windows-wine/bin/platform-host.exe \
            "$dir/auto-win-bundle/platform-host"
    fi

    # Backend/target metadata mismatches are rejected cleanly.
    if "$bluestone" --elf --backend x11 --host "$bluestone_dir/platform-host" \
            "$dir/bundle-program.beal" "$dir/bad-bundle" \
            >"$dir/bad-backend.out" 2>&1; then
        echo "bluestone accepted mismatched platform host backend" >&2
        exit 1
    else
        status=$?
        test "$status" -eq 16
    fi
    grep -q '^HOSTERR$' "$dir/bad-backend.out"
    if "$bluestone" --elf --backend win32 --target x86_64-linux \
            --host "$bluestone_dir/platform-host" \
            "$dir/bundle-program.beal" "$dir/bad-target" \
            >"$dir/bad-target.out" 2>&1; then
        echo "bluestone accepted incompatible backend/target" >&2
        exit 1
    else
        status=$?
        test "$status" -eq 15
    fi
    grep -q '^BACKENDERR$' "$dir/bad-target.out"
fi

# BEAL bootstrap macros and prelude compile into standalone native programs.
cat >"$dir/macros.beal" <<'EOF'
(print (when #t 42))
(print (case 2 ((1) "one") ((2 3) "two-or-three") (else "other")))
(let ((total 0))
  (dotimes (i 5) (set! total (+ total i)))
  (print total))
(print (foldl (lambda (acc x) (+ acc x)) 0 (list 1 2 3 4)))
(print (let-destructure (((a b) (list 10 20))) (+ a b)))
EOF
"$bluestone" --elf "$dir/macros.beal" "$dir/macros" >"$dir/macros.compile.out"
grep -q '^ELF$' "$dir/macros.compile.out"
chmod +x "$dir/macros"
"$dir/macros" >"$dir/macros.run"
cat >"$dir/macros.expected" <<'OUT'
42
"two-or-three"
10
10
30
OUT
cmp "$dir/macros.expected" "$dir/macros.run"

echo "Blue Stone Forge CLI tests passed"
