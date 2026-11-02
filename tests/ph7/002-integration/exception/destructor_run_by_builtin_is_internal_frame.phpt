--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructor an internal function runs is that function's call in the trace
--FILE--
<?php
// a destructor an internal function runs -- releasing the value its
// by-reference answer replaces -- is that function's call in the trace
class Tracer {
    function __destruct() {
        throw new Exception("from destructor");
    }
}
function show(Throwable $e) {
    foreach ($e->getTrace() as $i => $f) {
        echo "#$i ", isset($f['line']) ? "line {$f['line']}" : "[internal]", " ", $f['function'], "\n";
    }
}

$m = new Tracer;
try {
    preg_match('/x/', 'x', $m);
} catch (Exception $e) {
    show($e);
}

$q = [new Tracer];
try {
    parse_str("a=1", $q);
} catch (Exception $e) {
    show($e);
}

// a release the statement itself makes keeps the statement's line
$t = new Tracer;
try {
    $t = null;
} catch (Exception $e) {
    show($e);
}
--EXPECT--
#0 [internal] __destruct
#1 line 17 preg_match
#0 [internal] __destruct
#1 line 24 parse_str
#0 line 32 __destruct
